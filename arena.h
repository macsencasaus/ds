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

#if defined(ARENA_TESTS) && !defined(ARENA_TESTS_DONE)
#define ARENA_TESTS_DONE

#include <signal.h>
#include <sys/wait.h>

static int ArenaTestIsZero(void *Ptr, usize Size) {
    u8 *Bytes = (u8 *)Ptr;
    for (usize I = 0; I < Size; ++I) {
        if (Bytes[I]) return 0;
    }
    return 1;
}

static usize ArenaTestBlockCount(arena *A) {
    usize Count = 0;
    for (arena *B = A->Current; B; B = B->Prev) ++Count;
    return Count;
}

// ---- Init -------------------------------------------------------------------

UTEST(arena, init_defaults) {
    arena *A = ArenaInit();
    ASSERT_TRUE(A != NULL);
    EXPECT_TRUE(A->Current == A);
    EXPECT_TRUE(A->Prev == NULL);
    EXPECT_EQ(A->Flags, 0u);
    EXPECT_EQ(A->BasePos, 0u);
    EXPECT_EQ(A->Res, (usize)ARENA_DEFAULT_RESERVE_SIZE);
    EXPECT_EQ(A->Cmt, (usize)ARENA_DEFAULT_COMMIT_SIZE);
    EXPECT_EQ(ArenaPos(A), (usize)ARENA_HEADER_SIZE);
    EXPECT_EQ((uptr)A % ArenaPageSize(), 0u);
    ArenaRelease(A);
}

UTEST(arena, init_rounds_sizes_to_page) {
    usize Page = ArenaPageSize();
    arena *A = ArenaInit(.ReserveSize = Page * 3 + 1, .CommitSize = Page + 1);
    EXPECT_EQ(A->Res, Page * 4);
    EXPECT_EQ(A->Cmt, Page * 2);
    EXPECT_EQ(A->ReserveSize, Page * 4);
    EXPECT_EQ(A->CommitSize, Page * 2);
    ArenaRelease(A);
}

UTEST(arena, init_clamps_commit_to_reserve) {
    usize Page = ArenaPageSize();
    arena *A = ArenaInit(.ReserveSize = Page * 2, .CommitSize = Page * 8);
    EXPECT_EQ(A->Res, Page * 2);
    EXPECT_EQ(A->Cmt, Page * 2);
    ArenaRelease(A);
}

UTEST(arena, init_stores_flags) {
    arena *A = ArenaInit(.Flags = ArenaFlag_NoChain);
    EXPECT_EQ(A->Flags, (arena_flags)ArenaFlag_NoChain);
    ArenaRelease(A);
}

// ---- Allocation -------------------------------------------------------------

UTEST(arena, alloc_single_is_zeroed_and_aligned) {
    arena *A = ArenaInit();
    int *P = ArenaAlloc(A, int);
    ASSERT_TRUE(P != NULL);
    EXPECT_EQ(*P, 0);
    EXPECT_EQ((uptr)P % _Alignof(int), 0u);
    *P = 42;
    EXPECT_EQ(*P, 42);
    ArenaRelease(A);
}

UTEST(arena, alloc_does_not_overlap_header) {
    arena *A = ArenaInit();
    u8 *P = (u8 *)ArenaAllocBytes(A, 1);
    EXPECT_GE((uptr)P, (uptr)A + ARENA_HEADER_SIZE);
    ArenaRelease(A);
}

UTEST(arena, alloc_bytes_is_contiguous) {
    arena *A = ArenaInit();
    usize Start = ArenaPos(A);
    u8 *P1 = (u8 *)ArenaAllocBytes(A, 3);
    u8 *P2 = (u8 *)ArenaAllocBytes(A, 5);
    u8 *P3 = (u8 *)ArenaAllocBytes(A, 7);
    EXPECT_TRUE(P2 == P1 + 3);
    EXPECT_TRUE(P3 == P2 + 5);
    EXPECT_EQ(ArenaPos(A), Start + 15);
    ArenaRelease(A);
}

UTEST(arena, alloc_zero_bytes) {
    arena *A = ArenaInit();
    usize Start = ArenaPos(A);
    void *P = ArenaAllocBytes(A, 0);
    EXPECT_TRUE(P != NULL);
    EXPECT_EQ(ArenaPos(A), Start);
    ArenaRelease(A);
}

UTEST(arena, alloc_mixed_types_aligned) {
    arena *A = ArenaInit();
    for (int I = 0; I < 100; ++I) {
        u8 *C = ArenaAlloc(A, u8);
        u16 *S = ArenaAlloc(A, u16);
        u32 *W = ArenaAlloc(A, u32);
        u64 *D = ArenaAlloc(A, u64);
        long double *L = ArenaAlloc(A, long double);
        ASSERT_EQ((uptr)C % _Alignof(u8), 0u);
        ASSERT_EQ((uptr)S % _Alignof(u16), 0u);
        ASSERT_EQ((uptr)W % _Alignof(u32), 0u);
        ASSERT_EQ((uptr)D % _Alignof(u64), 0u);
        ASSERT_EQ((uptr)L % _Alignof(long double), 0u);
    }
    ArenaRelease(A);
}

UTEST(arena, alloc_explicit_alignment) {
    arena *A = ArenaInit();
    for (usize Alignment = 1; Alignment <= 4096; Alignment <<= 1) {
        ArenaAllocBytes(A, 1);  // knock the position off alignment
        void *P = ArenaAllocBytesWithAlignment(A, 17, Alignment);
        ASSERT_EQ((uptr)P % Alignment, 0u);
        ASSERT_TRUE(ArenaTestIsZero(P, 17));
    }
    ArenaRelease(A);
}

UTEST(arena, alloc_array) {
    arena *A = ArenaInit();
    usize Count = 1000;
    u64 *Arr = ArenaAllocArray(A, u64, Count);
    ASSERT_TRUE(Arr != NULL);
    EXPECT_EQ((uptr)Arr % _Alignof(u64), 0u);
    EXPECT_TRUE(ArenaTestIsZero(Arr, sizeof(u64) * Count));
    for (usize I = 0; I < Count; ++I) Arr[I] = I * 3;
    for (usize I = 0; I < Count; ++I) ASSERT_EQ(Arr[I], (u64)(I * 3));

    // A following allocation must not overlap the array.
    u64 *After = ArenaAlloc(A, u64);
    EXPECT_GE((uptr)After, (uptr)(Arr + Count));
    ArenaRelease(A);
}

UTEST(arena, alloc_struct) {
    typedef struct {
        u8 A;
        u64 B;
        u16 C;
    } thing;
    arena *A = ArenaInit();
    ArenaAllocBytes(A, 1);
    thing *T = ArenaAlloc(A, thing);
    EXPECT_EQ((uptr)T % _Alignof(thing), 0u);
    EXPECT_TRUE(ArenaTestIsZero(T, sizeof(thing)));
    ArenaRelease(A);
}

UTEST(arena, push_to_alignment) {
    arena *A = ArenaInit();
    ArenaAllocBytes(A, 1);
    void *P = ArenaPushToAlignment(A, 64);
    EXPECT_EQ((uptr)P % 64, 0u);
    EXPECT_EQ(((uptr)A->Current + A->Current->Pos) % 64, 0u);

    // Already aligned: no movement.
    usize Pos = ArenaPos(A);
    ArenaPushToAlignment(A, 64);
    EXPECT_EQ(ArenaPos(A), Pos);

    // Next byte allocation lands exactly at the aligned address.
    void *Q = ArenaAllocBytes(A, 1);
    EXPECT_TRUE(Q == P);
    ArenaRelease(A);
}

// ---- Commit growth ----------------------------------------------------------

UTEST(arena, commit_grows_on_demand) {
    usize Page = ArenaPageSize();
    arena *A = ArenaInit(.ReserveSize = Page * 64, .CommitSize = Page);
    EXPECT_EQ(A->Cmt, Page);

    usize Size = Page * 10;
    u8 *P = (u8 *)ArenaAllocBytes(A, Size);
    EXPECT_TRUE(A->Current == A);  // fits in reserve: no chaining
    EXPECT_GE(A->Cmt, ArenaPos(A));
    EXPECT_EQ(A->Cmt % A->CommitSize, 0u);
    EXPECT_LE(A->Cmt, A->Res);
    EXPECT_TRUE(ArenaTestIsZero(P, Size));
    memset(P, 0xAB, Size);  // would fault if not committed
    EXPECT_EQ(P[Size - 1], 0xAB);
    ArenaRelease(A);
}

UTEST(arena, commit_never_exceeds_reserve) {
    usize Page = ArenaPageSize();
    arena *A = ArenaInit(.ReserveSize = Page * 3, .CommitSize = Page * 2);
    u8 *P = (u8 *)ArenaAllocBytes(A, Page * 3 - ARENA_HEADER_SIZE);
    EXPECT_TRUE(A->Current == A);
    EXPECT_EQ(A->Cmt, A->Res);
    memset(P, 1, Page * 3 - ARENA_HEADER_SIZE);
    ArenaRelease(A);
}

UTEST(arena, fill_reserve_exactly_without_chaining) {
    usize Page = ArenaPageSize();
    arena *A = ArenaInit(.ReserveSize = Page, .CommitSize = Page);
    ArenaAllocBytes(A, Page - ARENA_HEADER_SIZE);
    EXPECT_TRUE(A->Current == A);
    EXPECT_EQ(ArenaPos(A), Page);
    ArenaAllocBytes(A, 1);
    EXPECT_TRUE(A->Current != A);
    ArenaRelease(A);
}

// ---- Pop / Clear / Temp -----------------------------------------------------

UTEST(arena, pop_restores_position) {
    arena *A = ArenaInit();
    usize Start = ArenaPos(A);
    ArenaAllocBytes(A, 100);
    EXPECT_EQ(ArenaPos(A), Start + 100);
    ArenaPop(A, 40);
    EXPECT_EQ(ArenaPos(A), Start + 60);
    ArenaPop(A, 60);
    EXPECT_EQ(ArenaPos(A), Start);
    ArenaRelease(A);
}

UTEST(arena, pop_to_restores_position) {
    arena *A = ArenaInit();
    ArenaAllocBytes(A, 10);
    usize Mark = ArenaPos(A);
    u8 *P = (u8 *)ArenaAllocBytes(A, 50);
    ArenaPopTo(A, Mark);
    EXPECT_EQ(ArenaPos(A), Mark);
    u8 *Q = (u8 *)ArenaAllocBytes(A, 50);
    EXPECT_TRUE(P == Q);
    ArenaRelease(A);
}

UTEST(arena, pop_to_current_position_is_noop) {
    arena *A = ArenaInit();
    ArenaAllocBytes(A, 33);
    usize Pos = ArenaPos(A);
    ArenaPopTo(A, Pos);
    EXPECT_EQ(ArenaPos(A), Pos);
    ArenaRelease(A);
}

UTEST(arena, pop_does_not_go_below_header) {
    arena *A = ArenaInit();
    ArenaAllocBytes(A, 10);
    ArenaPopTo(A, 0);
    EXPECT_EQ(ArenaPos(A), (usize)ARENA_HEADER_SIZE);
    ArenaPopTo(A, ARENA_HEADER_SIZE / 2);
    EXPECT_EQ(ArenaPos(A), (usize)ARENA_HEADER_SIZE);
    ArenaRelease(A);
}

UTEST(arena, realloc_after_pop_is_zeroed) {
    arena *A = ArenaInit();
    usize Mark = ArenaPos(A);
    u8 *P = (u8 *)ArenaAllocBytes(A, 256);
    memset(P, 0xFF, 256);
    ArenaPopTo(A, Mark);
    u8 *Q = (u8 *)ArenaAllocBytes(A, 256);
    EXPECT_TRUE(P == Q);
    EXPECT_TRUE(ArenaTestIsZero(Q, 256));
    ArenaRelease(A);
}

UTEST(arena, realloc_after_pop_is_zeroed_across_commit_boundary) {
    usize Page = ArenaPageSize();
    arena *A = ArenaInit(.ReserveSize = Page * 16, .CommitSize = Page);
    usize Mark = ArenaPos(A);
    usize Size = Page * 4;
    u8 *P = (u8 *)ArenaAllocBytes(A, Size);
    memset(P, 0xFF, Size);
    ArenaPopTo(A, Mark);
    u8 *Q = (u8 *)ArenaAllocBytes(A, Size * 2);
    EXPECT_TRUE(P == Q);
    EXPECT_TRUE(ArenaTestIsZero(Q, Size * 2));
    ArenaRelease(A);
}

UTEST(arena, clear) {
    arena *A = ArenaInit();
    u8 *P = (u8 *)ArenaAllocBytes(A, 1000);
    memset(P, 7, 1000);
    ArenaClear(A);
    EXPECT_EQ(ArenaPos(A), (usize)ARENA_HEADER_SIZE);
    u8 *Q = (u8 *)ArenaAllocBytes(A, 1000);
    EXPECT_TRUE(P == Q);
    EXPECT_TRUE(ArenaTestIsZero(Q, 1000));
    ArenaRelease(A);
}

UTEST(arena, temp_restores_position) {
    arena *A = ArenaInit();
    ArenaAllocBytes(A, 16);
    usize Before = ArenaPos(A);
    arena_temp T = ArenaTempBegin(A);
    EXPECT_TRUE(T.Arena == A);
    EXPECT_EQ(T.Pos, Before);
    ArenaAllocBytes(A, 500);
    ArenaTempEnd(T);
    EXPECT_EQ(ArenaPos(A), Before);
    ArenaRelease(A);
}

UTEST(arena, temp_nested) {
    arena *A = ArenaInit();
    usize P0 = ArenaPos(A);
    arena_temp Outer = ArenaTempBegin(A);
    ArenaAllocBytes(A, 100);
    usize P1 = ArenaPos(A);
    arena_temp Inner = ArenaTempBegin(A);
    ArenaAllocBytes(A, 200);
    ArenaTempEnd(Inner);
    EXPECT_EQ(ArenaPos(A), P1);
    ArenaAllocBytes(A, 50);
    ArenaTempEnd(Outer);
    EXPECT_EQ(ArenaPos(A), P0);
    ArenaRelease(A);
}

// ---- Chaining ---------------------------------------------------------------

UTEST(arena, chain_on_overflow) {
    usize Page = ArenaPageSize();
    arena *A = ArenaInit(.ReserveSize = Page, .CommitSize = Page);
    usize Chunk = 256;
    usize Total = Page * 8;
    usize PrevPos = ArenaPos(A);
    for (usize I = 0; I < Total / Chunk; ++I) {
        u8 *P = (u8 *)ArenaAllocBytes(A, Chunk);
        ASSERT_TRUE(ArenaTestIsZero(P, Chunk));
        memset(P, (int)I, Chunk);
        ASSERT_GE((uptr)P, (uptr)A->Current + ARENA_HEADER_SIZE);
        ASSERT_LE((uptr)P + Chunk, (uptr)A->Current + A->Current->Res);
        ASSERT_GT(ArenaPos(A), PrevPos);
        PrevPos = ArenaPos(A);
    }
    EXPECT_TRUE(A->Current != A);
    EXPECT_GT(ArenaTestBlockCount(A), 1u);

    // The chain must terminate at the original arena.
    arena *B = A->Current;
    while (B->Prev) B = B->Prev;
    EXPECT_TRUE(B == A);
    ArenaRelease(A);
}

UTEST(arena, chain_block_base_positions) {
    usize Page = ArenaPageSize();
    arena *A = ArenaInit(.ReserveSize = Page, .CommitSize = Page);
    for (int I = 0; I < 10; ++I) ArenaAllocBytes(A, Page / 2);
    for (arena *B = A->Current; B->Prev; B = B->Prev) {
        ASSERT_EQ(B->BasePos, B->Prev->BasePos + B->Prev->Res);
    }
    EXPECT_EQ(ArenaPos(A), A->Current->BasePos + A->Current->Pos);
    ArenaRelease(A);
}

UTEST(arena, chain_blocks_inherit_flags_and_sizes) {
    usize Page = ArenaPageSize();
    arena *A = ArenaInit(.ReserveSize = Page * 2, .CommitSize = Page);
    ArenaAllocBytes(A, Page * 3);
    ASSERT_TRUE(A->Current != A);
    ArenaAllocBytes(A, 1);
    for (arena *B = A->Current; B; B = B->Prev) {
        EXPECT_EQ(B->Flags, A->Flags);
    }
    ArenaRelease(A);
}

UTEST(arena, chain_allocation_larger_than_reserve) {
    usize Page = ArenaPageSize();
    arena *A = ArenaInit(.ReserveSize = Page, .CommitSize = Page);
    usize Size = Page * 10;
    u8 *P = (u8 *)ArenaAllocBytes(A, Size);
    EXPECT_TRUE(A->Current != A);
    EXPECT_GE(A->Current->Res, Size + ARENA_HEADER_SIZE);
    EXPECT_TRUE(ArenaTestIsZero(P, Size));
    memset(P, 0xCD, Size);  // whole range must be committed

    // The next small allocation still works.
    u8 *Q = (u8 *)ArenaAllocBytes(A, 16);
    EXPECT_TRUE(ArenaTestIsZero(Q, 16));
    ArenaRelease(A);
}

UTEST(arena, chain_large_alignment_in_new_block) {
    usize Page = ArenaPageSize();
    arena *A = ArenaInit(.ReserveSize = Page, .CommitSize = Page);
    ArenaAllocBytes(A, Page - ARENA_HEADER_SIZE);
    usize Alignment = Page;
    void *P = ArenaAllocBytesWithAlignment(A, Page, Alignment);
    EXPECT_TRUE(A->Current != A);
    EXPECT_EQ((uptr)P % Alignment, 0u);
    memset(P, 1, Page);
    ArenaRelease(A);
}

UTEST(arena, pop_across_blocks_frees_chain) {
    usize Page = ArenaPageSize();
    arena *A = ArenaInit(.ReserveSize = Page, .CommitSize = Page);
    ArenaAllocBytes(A, 64);
    usize Mark = ArenaPos(A);
    for (int I = 0; I < 20; ++I) ArenaAllocBytes(A, Page / 2);
    EXPECT_GT(ArenaTestBlockCount(A), 1u);
    ArenaPopTo(A, Mark);
    EXPECT_TRUE(A->Current == A);
    EXPECT_EQ(ArenaPos(A), Mark);
    EXPECT_EQ(ArenaTestBlockCount(A), 1u);
    ArenaRelease(A);
}

UTEST(arena, pop_into_middle_block) {
    usize Page = ArenaPageSize();
    arena *A = ArenaInit(.ReserveSize = Page, .CommitSize = Page);
    for (int I = 0; I < 3; ++I) ArenaAllocBytes(A, Page / 2);
    ASSERT_GT(ArenaTestBlockCount(A), 1u);
    arena *Middle = A->Current;
    ArenaAllocBytes(A, 8);
    usize Mark = ArenaPos(A);
    for (int I = 0; I < 10; ++I) ArenaAllocBytes(A, Page / 2);
    ASSERT_TRUE(A->Current != Middle);
    ArenaPopTo(A, Mark);
    EXPECT_TRUE(A->Current == Middle);
    EXPECT_EQ(ArenaPos(A), Mark);
    ArenaRelease(A);
}

UTEST(arena, clear_across_blocks) {
    usize Page = ArenaPageSize();
    arena *A = ArenaInit(.ReserveSize = Page, .CommitSize = Page);
    for (int I = 0; I < 20; ++I) ArenaAllocBytes(A, Page / 2);
    ArenaClear(A);
    EXPECT_TRUE(A->Current == A);
    EXPECT_EQ(ArenaPos(A), (usize)ARENA_HEADER_SIZE);
    // Arena remains usable after clearing.
    int *P = ArenaAlloc(A, int);
    EXPECT_EQ(*P, 0);
    ArenaRelease(A);
}

UTEST(arena, temp_across_blocks) {
    usize Page = ArenaPageSize();
    arena *A = ArenaInit(.ReserveSize = Page, .CommitSize = Page);
    ArenaAllocBytes(A, 100);
    arena_temp T = ArenaTempBegin(A);
    for (int I = 0; I < 10; ++I) ArenaAllocBytes(A, Page / 2);
    ASSERT_TRUE(A->Current != A);
    ArenaTempEnd(T);
    EXPECT_TRUE(A->Current == A);
    EXPECT_EQ(ArenaPos(A), T.Pos);
    ArenaRelease(A);
}

UTEST(arena, data_survives_chaining) {
    usize Page = ArenaPageSize();
    arena *A = ArenaInit(.ReserveSize = Page, .CommitSize = Page);
    enum { Count = 64 };
    u32 *Ptrs[Count];
    for (u32 I = 0; I < Count; ++I) {
        Ptrs[I] = ArenaAllocArray(A, u32, 100);
        for (u32 J = 0; J < 100; ++J) Ptrs[I][J] = I * 1000 + J;
    }
    ASSERT_GT(ArenaTestBlockCount(A), 1u);
    for (u32 I = 0; I < Count; ++I) {
        for (u32 J = 0; J < 100; ++J) ASSERT_EQ(Ptrs[I][J], I * 1000 + J);
    }
    ArenaRelease(A);
}

// ---- Failure modes ----------------------------------------------------------

static int ArenaTestAborts(void (*Fn)(void)) {
    fflush(NULL);
    pid_t Pid = fork();
    if (Pid == 0) {
        freopen("/dev/null", "w", stderr);
        Fn();
        _exit(0);
    }
    int Status = 0;
    waitpid(Pid, &Status, 0);
    return WIFSIGNALED(Status) && WTERMSIG(Status) == SIGABRT;
}

static void ArenaTestNoChainOverflow(void) {
    usize Page = ArenaPageSize();
    arena *A = ArenaInit(.Flags = ArenaFlag_NoChain, .ReserveSize = Page, .CommitSize = Page);
    ArenaAllocBytes(A, Page);
}

UTEST(arena, no_chain_aborts_on_overflow) {
    EXPECT_TRUE(ArenaTestAborts(ArenaTestNoChainOverflow));
}

UTEST(arena, no_chain_fills_reserve) {
    usize Page = ArenaPageSize();
    arena *A = ArenaInit(.Flags = ArenaFlag_NoChain, .ReserveSize = Page * 2, .CommitSize = Page);
    u8 *P = (u8 *)ArenaAllocBytes(A, Page * 2 - ARENA_HEADER_SIZE);
    memset(P, 1, Page * 2 - ARENA_HEADER_SIZE);
    EXPECT_TRUE(A->Current == A);
    ArenaRelease(A);
}

#endif  // ARENA_TESTS
