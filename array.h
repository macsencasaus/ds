// Array: a pointer and a length.
//
// ArrayDefine(Name, T)
// void     ArrayInit(array *Arr, arena *A, u32 Count)
// element *ArrayAt(array *Arr, u32 Index)
// void     ArraySlice(array *Arr, u32 Begin, u32 End, array *Out)
//          ArrayForEach(array *Arr, It)                        It: element *

#ifndef ARRAY_H
#define ARRAY_H

#include <assert.h>
#include <stddef.h>

#include "arena.h"
#include "types.h"

static inline u32 Array__CheckIndex(u32 Index, u32 Size) {
    assert(Index < Size && "Index out of bounds");
    return Index;
}

#define ArrayDefine(Name, T) \
    typedef struct {         \
        T *Items;            \
        u32 Size;            \
    } Name

#define ArrayInit(Arr, A, Count)                                            \
    do {                                                                    \
        __typeof__(Arr) Array_Arr = (Arr);                                  \
        u32 Array_Count = (Count);                                          \
        Array_Arr->Items =                                                  \
            ArenaAllocArray((A), __typeof__(*Array_Arr->Items), Array_Count); \
        Array_Arr->Size = Array_Count;                                      \
    } while (0)

#define ArrayAt(Arr, Index) \
    (&(Arr)->Items[Array__CheckIndex((Index), (Arr)->Size)])

#define ArraySlice(Arr, Begin, End, Out)                                    \
    do {                                                                    \
        __typeof__(Arr) Array_Arr = (Arr);                                  \
        u32 Array_Begin = (Begin);                                          \
        u32 Array_End = (End);                                              \
        assert(Array_Begin <= Array_End && Array_End <= Array_Arr->Size &&  \
               "Slice out of bounds");                                      \
        __typeof__(Out) Array_Out = (Out);                                  \
        Array_Out->Items = Array_Arr->Items + Array_Begin;                  \
        Array_Out->Size = Array_End - Array_Begin;                          \
    } while (0)

#define ArrayForEach(Arr, It)                                        \
    for (__typeof__((Arr)->Items) It = (Arr)->Items;                 \
         It < (Arr)->Items + (Arr)->Size; ++It)

#endif  // ARRAY_H

#if defined(ARRAY_TESTS) && !defined(ARRAY_TESTS_DONE)
#define ARRAY_TESTS_DONE

ArrayDefine(int_array, i32);

UTEST(array, init) {
    arena *A = ArenaInit();
    int_array Arr;
    u32 Size = 100;
    ArrayInit(&Arr, A, Size);
    ASSERT_NE(Arr.Items, NULL);
    ASSERT_EQ(Arr.Size, Size);
    for (u32 I = 0; I < Size; ++I) {
        ASSERT_EQ(ArrayAt(&Arr, I), Arr.Items + I);
        ASSERT_EQ(*ArrayAt(&Arr, I), 0u);
    }
    ArenaRelease(A);
}

UTEST(array, at) {
    arena *A = ArenaInit();
    int_array Arr;
    i32 Size = 100;
    ArrayInit(&Arr, A, Size);
    ForI(Size) *ArrayAt(&Arr, I) = I;
    ForI(Size) ASSERT_EQ(*ArrayAt(&Arr, I), I);
    ArenaRelease(A);
}

UTEST(array, slice) {
    arena *A = ArenaInit();
    int_array Arr;
    u32 Size = 100;
    ArrayInit(&Arr, A, Size);
    ForI(Size) *ArrayAt(&Arr, I) = I;
    int_array Left, Right;
    u32 Split = Size / 2;
    ArraySlice(&Arr, 0, Split, &Left);
    ArraySlice(&Arr, Split, Arr.Size, &Right);
    ASSERT_EQ(ArrayAt(&Left, 0), ArrayAt(&Arr, 0));
    ASSERT_EQ(ArrayAt(&Right, 0), ArrayAt(&Arr, Split));
    i32 I = 0;
    ArrayForEach(&Left, Elem) ASSERT_EQ(*Elem, I++);
    ArrayForEach(&Right, Elem) ASSERT_EQ(*Elem, I++);
    ArenaRelease(A);
}

UTEST(array, foreach) {
    arena *A = ArenaInit();
    int_array Arr;
    u32 Size = 100;
    ArrayInit(&Arr, A, Size);
    i32 I = 0; ArrayForEach(&Arr, Elem) *Elem = I++;
    I = 0;     ArrayForEach(&Arr, Elem) ASSERT_EQ(*Elem, I++);
    ArenaRelease(A);
}

#endif
