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
