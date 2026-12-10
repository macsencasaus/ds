// String builder.
//
// Configuration:
//   STRING_BUILDER_IMPLEMENTATION
//
// void        StringBuilderInit(string_builder *SB)
// void        StringBuilderAppendChar(string_builder *SB, arena *A, char C)
// void        StringBuilderAppendNull(string_builder *SB, arena *A)
// void        StringBuilderAppendCStr(string_builder *SB, arena *A, const char *Str)
// void        StringBuilderAppendView(string_builder *SB, arena *A, string_view View)
// void        StringBuilderAppendF(string_builder *SB, arena *A, const char *Fmt, ...)
// void        StringBuilderAppendFV(string_builder *SB, arena *A, const char *Fmt, va_list Args)
// void        StringBuilderPop(string_builder *SB)
// void        StringBuilderPopN(string_builder *SB, u32 Count)
// string_view StringBuilderToView(string_builder *SB, arena *A)
// u8         *StringBuilderToCStr(string_builder *SB, arena *A)

#ifndef STRING_BUILDER_H
#define STRING_BUILDER_H

#include <stdarg.h>

#include "arena.h"
#include "array.h"
#include "segmented_array.h"
#include "types.h"

ArrayDefine(string_view, u8);
SegmentedArrayDefine(string_builder, u8);

void StringBuilderInit(string_builder *SB);
void StringBuilderAppendChar(string_builder *SB, arena *A, char C);
void StringBuilderAppendNull(string_builder *SB, arena *A);
void StringBuilderAppendCStr(string_builder *SB, arena *A, const char *Str);
void StringBuilderAppendView(string_builder *SB, arena *A, string_view View);
void StringBuilderAppendF(string_builder *SB, arena *A, const char *Fmt, ...)
    __attribute__((format(printf, 3, 4)));
void StringBuilderAppendFV(string_builder *SB, arena *A, const char *Fmt, va_list Args)
    __attribute__((format(printf, 3, 0)));

void StringBuilderPop(string_builder *SB);
void StringBuilderPopN(string_builder *SB, u32 Count);

string_view StringBuilderToView(string_builder *SB, arena *A);
u8 *StringBuilderToCStr(string_builder *SB, arena *A);

#endif  // STRING_BUILDER_H

#if defined(STRING_BUILDER_IMPLEMENTATION) && !defined(STRING_BUILDER_IMPLEMENTATION_DONE)
#define STRING_BUILDER_IMPLEMENTATION_DONE

#include <assert.h>
#include <stdio.h>
#include <string.h>

void StringBuilderInit(string_builder *SB) { SegmentedArrayInit(SB); }

void StringBuilderAppendChar(string_builder *SB, arena *A, char C) {
    SegmentedArrayPush(SB, A, (u8)C);
}

void StringBuilderAppendNull(string_builder *SB, arena *A) {
    SegmentedArrayPush(SB, A, 0);
}

void StringBuilderAppendCStr(string_builder *SB, arena *A, const char *Str) {
    SegmentedArrayPushN(SB, A, (const u8 *)Str, (u32)strlen(Str));
}

void StringBuilderAppendView(string_builder *SB, arena *A, string_view View) {
    SegmentedArrayPushArray(SB, A, &View);
}

void StringBuilderAppendF(string_builder *SB, arena *A, const char *Fmt, ...) {
    va_list Args;
    va_start(Args, Fmt);
    StringBuilderAppendFV(SB, A, Fmt, Args);
    va_end(Args);
}

void StringBuilderAppendFV(string_builder *SB, arena *A, const char *Fmt, va_list Args) {
    va_list Retry;
    va_copy(Retry, Args);

    string_builder_node *Tail = SB->Tail;
    u32 Room = Tail ? Tail->Capacity - Tail->Size : 0;
    char *Dst = Room ? (char *)Tail->Items + Tail->Size : NULL;

    int Result = vsnprintf(Dst, Room, Fmt, Args);
    assert(Result >= 0 && "vsnprintf failed");
    u32 Len = (u32)Result;

    if (Len < Room) {
        Tail->Size += Len;
        SB->Size += Len;
        va_end(Retry);
        return;
    }

    SegmentedArray__Grow(SB, A, Len + 1);
    string_builder_node *Next = SB->Tail;
    vsnprintf((char *)Next->Items, Len + 1, Fmt, Retry);
    va_end(Retry);

    if (Room) {
        Tail->Items[Tail->Size + Room - 1] = Next->Items[Room - 1];
        Tail->Size += Room;
        memmove(Next->Items, Next->Items + Room, Len - Room);
    }
    Next->Size = Len - Room;
    if (!Next->Size && Tail) SB->Tail = Tail;
    SB->Size += Len;
}

void StringBuilderPop(string_builder *SB) {
    SegmentedArrayPop(SB);
}

void StringBuilderPopN(string_builder *SB, u32 Count) {
    SegmentedArrayPopN(SB, Count);
}

string_view StringBuilderToView(string_builder *SB, arena *A) {
    string_view View;
    SegmentedArrayFlatten(SB, A, &View);
    return View;
}

u8 *StringBuilderToCStr(string_builder *SB, arena *A) {
    u8 *Str = ArenaAllocArray(A, u8, SB->Size + 1);
    u32 Pos = 0;
    for (string_builder_node *N = SB->Head; N; N = N->Next) {
        memcpy(Str + Pos, N->Items, N->Size);
        Pos += N->Size;
    }
    Str[Pos] = 0;
    return Str;
}

#endif  // STRING_BUILDER_IMPLEMENTATION
