// Arena allocator based on the implementation in raddebugger.
//
// Configuration:
//   ARENA_IMPLEMENTATION
//   ARENA_DEFAULT_RESERVE_SIZE                      usize
//   ARENA_DEFAULT_COMMIT_SIZE                       usize
//
// arena      *ArenaInit(...)                       .Flags: arena_flags, .ReserveSize: usize, .CommitSize: usize
// void       *ArenaAllocBytes(arena *A, usize Size)
// void       *ArenaAllocBytesWithAlignment(arena *A, usize Size, usize Alignment)
// void       *ArenaPushToAlignment(arena *A, usize Alignment)
// Type       *ArenaAlloc(arena *A, Type)
// Type       *ArenaAllocArray(arena *A, Type, usize Count)
// usize       ArenaPos(arena *A)
// void        ArenaPopTo(arena *A, usize Pos)
// void        ArenaPop(arena *A, usize Size)
// void        ArenaClear(arena *A)
// void        ArenaRelease(arena *A)
// arena_temp  ArenaTempBegin(arena *A)
// void        ArenaTempEnd(arena_temp Temp)

#ifndef ARENA_H
#define ARENA_H

#include "types.h"

#ifndef ARENA_DEFAULT_RESERVE_SIZE
#define ARENA_DEFAULT_RESERVE_SIZE (64ULL << 20)  // 64 MB
#endif

#ifndef ARENA_DEFAULT_COMMIT_SIZE
#define ARENA_DEFAULT_COMMIT_SIZE (64ULL << 10)  // 64 KB
#endif

#define ARENA_HEADER_SIZE 128

typedef u32 arena_flags;
enum {
    ArenaFlag_NoChain = 1 << 0,
};

typedef struct {
    arena_flags Flags;
    usize ReserveSize;
    usize CommitSize;
} arena_params;

typedef struct arena arena;
struct arena {
    arena *Prev;
    arena *Current;
    arena_flags Flags;
    usize ReserveSize;
    usize CommitSize;
    usize BasePos;
    usize Pos;
    usize Cmt;
    usize Res;
};

_Static_assert(sizeof(arena) <= ARENA_HEADER_SIZE, "arena header too large");

arena *ArenaInit_(arena_params *Params);
#define ArenaInit(...) ArenaInit_(&(arena_params){__VA_ARGS__})

void *ArenaAllocBytes(arena *A, usize Size);
void *ArenaAllocBytesWithAlignment(arena *A, usize Size, usize Alignment);
void *ArenaPushToAlignment(arena *A, usize Alignment);

#define ArenaAlloc(A, Type) (Type *)ArenaAllocBytesWithAlignment(A, sizeof(Type), _Alignof(Type))
#define ArenaAllocArray(A, Type, Count) (Type *)ArenaAllocBytesWithAlignment(A, sizeof(Type) * (Count), _Alignof(Type))

usize ArenaPos(arena *A);
void ArenaPopTo(arena *A, usize Pos);
void ArenaPop(arena *A, usize Size);

void ArenaClear(arena *A);
void ArenaRelease(arena *A);

typedef struct {
    arena *Arena;
    usize Pos;
} arena_temp;

arena_temp ArenaTempBegin(arena *A);
void ArenaTempEnd(arena_temp Temp);

#endif  // ARENA_H

#if defined(ARENA_IMPLEMENTATION) && !defined(ARENA_IMPLEMENTATION_DONE)
#define ARENA_IMPLEMENTATION_DONE

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

static void ArenaCheckAlignment(usize Alignment) {
    assert((Alignment > 0) &&
           (((Alignment & (Alignment - 1)) == 0)) &&
           "Alignment must be positive and a power of two");
}

static usize ArenaAlignUp(usize X, usize Alignment) {
    return (X + Alignment - 1) & ~(Alignment - 1);
}

static usize ArenaRoundUp(usize X, usize Multiple) {
    return (X + Multiple - 1) / Multiple * Multiple;
}

static usize ArenaPageSize(void) {
    static usize PageSize;
    if (!PageSize) PageSize = (usize)sysconf(_SC_PAGESIZE);
    return PageSize;
}

static void ArenaCommit(void *Ptr, usize Size) {
    if (mprotect(Ptr, Size, PROT_READ | PROT_WRITE) == -1) {
        perror("mprotect");
        abort();
    }
}

static void ArenaReleaseBlock(arena *Block) {
    if (munmap(Block, Block->Res) == -1) {
        perror("munmap");
        abort();
    }
}

arena *ArenaInit_(arena_params *Params) {
    usize ReserveSize = Params->ReserveSize ? Params->ReserveSize : ARENA_DEFAULT_RESERVE_SIZE;
    usize CommitSize = Params->CommitSize ? Params->CommitSize : ARENA_DEFAULT_COMMIT_SIZE;

    ReserveSize = ArenaAlignUp(ReserveSize, ArenaPageSize());
    CommitSize = ArenaAlignUp(CommitSize, ArenaPageSize());
    if (CommitSize > ReserveSize) CommitSize = ReserveSize;

    void *Base = mmap(NULL, ReserveSize, PROT_NONE,
                      MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (Base == MAP_FAILED) {
        perror("mmap");
        abort();
    }
    ArenaCommit(Base, CommitSize);

    arena *A = (arena *)Base;
    A->Prev = NULL;
    A->Current = A;
    A->Flags = Params->Flags;
    A->ReserveSize = ReserveSize;
    A->CommitSize = CommitSize;
    A->BasePos = 0;
    A->Pos = ARENA_HEADER_SIZE;
    A->Cmt = CommitSize;
    A->Res = ReserveSize;
    return A;
}

void *ArenaAllocBytesWithAlignment(arena *A, usize Size, usize Alignment) {
    ArenaCheckAlignment(Alignment);

    arena *Current = A->Current;
    usize PosPre = ArenaAlignUp((uptr)Current + Current->Pos, Alignment) - (uptr)Current;
    usize PosPst = PosPre + Size;

    usize SizeToZero = 0;
    if (PosPre < Current->Cmt) {
        SizeToZero = (PosPst < Current->Cmt ? PosPst : Current->Cmt) - PosPre;
    }

    if (Current->Res < PosPst) {
        if (A->Flags & ArenaFlag_NoChain) {
            fprintf(stderr, "arena: allocation of %zu bytes exceeds reserve of %zu bytes\n",
                    Size, Current->Res);
            abort();
        }

        usize ReserveSize = A->ReserveSize;
        usize CommitSize = A->CommitSize;
        if (Size + ARENA_HEADER_SIZE + Alignment - 1 > ReserveSize) {
            ReserveSize = Size + ARENA_HEADER_SIZE + Alignment - 1;
            CommitSize = ReserveSize;
        }

        arena *Block = ArenaInit(.Flags = A->Flags,
                                 .ReserveSize = ReserveSize,
                                 .CommitSize = CommitSize);
        Block->BasePos = Current->BasePos + Current->Res;
        Block->Prev = Current;
        A->Current = Block;

        Current = Block;
        PosPre = ArenaAlignUp((uptr)Current + Current->Pos, Alignment) - (uptr)Current;
        PosPst = PosPre + Size;
        SizeToZero = 0;
    }

    if (Current->Cmt < PosPst) {
        usize CmtPst = ArenaRoundUp(PosPst, Current->CommitSize);
        if (CmtPst > Current->Res) CmtPst = Current->Res;
        ArenaCommit((char *)Current + Current->Cmt, CmtPst - Current->Cmt);
        Current->Cmt = CmtPst;
    }

    void *Result = (char *)Current + PosPre;
    Current->Pos = PosPst;
    memset(Result, 0, SizeToZero);
    return Result;
}

void *ArenaAllocBytes(arena *A, usize Size) {
    return ArenaAllocBytesWithAlignment(A, Size, 1);
}

void *ArenaPushToAlignment(arena *A, usize Alignment) {
    return ArenaAllocBytesWithAlignment(A, 0, Alignment);
}

usize ArenaPos(arena *A) {
    return A->Current->BasePos + A->Current->Pos;
}

void ArenaPopTo(arena *A, usize Pos) {
    assert(Pos <= ArenaPos(A) &&
           "Position to pop to is greater than arena position");

    usize BigPos = Pos < ARENA_HEADER_SIZE ? ARENA_HEADER_SIZE : Pos;

    arena *Current = A->Current;
    while (Current->BasePos >= BigPos) {
        arena *Prev = Current->Prev;
        ArenaReleaseBlock(Current);
        Current = Prev;
    }
    A->Current = Current;

    usize NewPos = BigPos - Current->BasePos;
    if (NewPos < ARENA_HEADER_SIZE) NewPos = ARENA_HEADER_SIZE;
    Current->Pos = NewPos;
}

void ArenaPop(arena *A, usize Size) {
    usize Pos = ArenaPos(A);
    assert(Size <= Pos && "Size to pop by is bigger than position");
    ArenaPopTo(A, Pos - Size);
}

void ArenaClear(arena *A) { ArenaPopTo(A, 0); }

arena_temp ArenaTempBegin(arena *A) {
    arena_temp Temp = {A, ArenaPos(A)};
    return Temp;
}

void ArenaTempEnd(arena_temp Temp) { ArenaPopTo(Temp.Arena, Temp.Pos); }

void ArenaRelease(arena *A) {
    arena *Current = A->Current;
    while (Current) {
        arena *Prev = Current->Prev;
        ArenaReleaseBlock(Current);
        Current = Prev;
    }
}

#endif  // ARENA_IMPLEMENTATION
