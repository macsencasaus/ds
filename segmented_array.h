// Segmented array: a linked list of contiguous segments.
//
// Configuration:
//   SEGMENT_INIT_CAPACITY                           u32
//
// SegmentedArrayDefine(Name, T)
// void SegmentedArrayInit(segmented_array *SA)
// void SegmentedArrayPush(segmented_array *SA, arena *A, element Value)
// void SegmentedArrayPushN(segmented_array *SA, arena *A, const element *Ptr, u32 Count)
// void SegmentedArrayPushArray(segmented_array *SA, arena *A, array *Arr)
// void SegmentedArrayAt(segmented_array *SA, u32 Index, element *Out)
// void SegmentedArrayDeleteSwap(segmented_array *SA, u32 Index)
// void SegmentedArrayPop(segmented_array *SA)
// void SegmentedArrayPopN(segmented_array *SA, u32 Count)
//      SegmentedArrayForEach(segmented_array *SA, It)          It: element *
// void SegmentedArrayFlatten(segmented_array *SA, arena *A, array *Out)

#ifndef SEGMENTED_ARRAY_H
#define SEGMENTED_ARRAY_H

#include <assert.h>
#include <stddef.h>
#include <string.h>

#include "arena.h"
#include "types.h"

#ifndef SEGMENT_INIT_CAPACITY
#define SEGMENT_INIT_CAPACITY 8
#endif

#define SegmentedArrayDefine(Name, T)          \
    typedef struct Name##_node Name##_node;    \
    struct Name##_node {                       \
        Name##_node *Next;                     \
        Name##_node *Prev;                     \
        u32 Size;                              \
        u32 Capacity;                          \
        T Items[];                             \
    };                                         \
    typedef struct {                           \
        Name##_node *Head;                     \
        Name##_node *Tail;                     \
        u32 Size;                              \
    } Name

#define SegmentedArrayInit(SA)                                                  \
    do {                                                                        \
        __typeof__(SA) SegArr_SA = (SA);                                        \
        SegArr_SA->Head = NULL;                                                 \
        SegArr_SA->Tail = NULL;                                                 \
        SegArr_SA->Size = 0;                                                    \
    } while (0)

#define SegmentedArray__Grow(SA, A, MinCapacity)                                \
    do {                                                                        \
        __typeof__(SA) SegArr_GSA = (SA);                                       \
        u32 SegArr_GMin = (MinCapacity);                                        \
        u32 SegArr_GCap = SegArr_GSA->Tail ? SegArr_GSA->Tail->Capacity << 1    \
                                           : SEGMENT_INIT_CAPACITY;             \
        if (SegArr_GCap < SegArr_GMin) SegArr_GCap = SegArr_GMin;               \
        __typeof__(SegArr_GSA->Head) SegArr_GN =                                \
            SegArr_GSA->Tail ? SegArr_GSA->Tail->Next : NULL;                   \
        if (SegArr_GN && SegArr_GN->Capacity >= SegArr_GMin) {                  \
            SegArr_GN->Size = 0;                                                \
        } else {                                                                \
            __typeof__(SegArr_GSA->Head) SegArr_GSpare = SegArr_GN;             \
            SegArr_GN = (__typeof__(SegArr_GSA->Head))ArenaAllocBytesWithAlignment( \
                (A),                                                            \
                sizeof(*SegArr_GN) + SegArr_GCap * sizeof(SegArr_GN->Items[0]), \
                _Alignof(__typeof__(*SegArr_GN)));                              \
            SegArr_GN->Next = SegArr_GSpare;                                    \
            SegArr_GN->Prev = SegArr_GSA->Tail;                                 \
            SegArr_GN->Size = 0;                                                \
            SegArr_GN->Capacity = SegArr_GCap;                                  \
            if (SegArr_GSpare) SegArr_GSpare->Prev = SegArr_GN;                 \
            if (SegArr_GSA->Tail)                                               \
                SegArr_GSA->Tail->Next = SegArr_GN;                             \
            else                                                                \
                SegArr_GSA->Head = SegArr_GN;                                   \
        }                                                                       \
        SegArr_GSA->Tail = SegArr_GN;                                           \
    } while (0)

#define SegmentedArrayPush(SA, A, Value)                                        \
    do {                                                                        \
        __typeof__(SA) SegArr_SA = (SA);                                        \
        __typeof__(SegArr_SA->Head->Items[0]) SegArr_V = (Value);               \
        if (!SegArr_SA->Tail || SegArr_SA->Tail->Size == SegArr_SA->Tail->Capacity) \
            SegmentedArray__Grow(SegArr_SA, A, 1);                              \
        SegArr_SA->Tail->Items[SegArr_SA->Tail->Size++] = SegArr_V;             \
        ++SegArr_SA->Size;                                                      \
    } while (0)

#define SegmentedArrayPushN(SA, A, Ptr, Count)                                  \
    do {                                                                        \
        __typeof__(SA) SegArr_SA = (SA);                                        \
        const __typeof__(SegArr_SA->Head->Items[0]) *SegArr_Src = (Ptr);        \
        u32 SegArr_Left = (Count);                                              \
        u32 SegArr_Room = SegArr_SA->Tail                                       \
                              ? SegArr_SA->Tail->Capacity - SegArr_SA->Tail->Size \
                              : 0;                                              \
        u32 SegArr_First = SegArr_Left < SegArr_Room ? SegArr_Left : SegArr_Room; \
        if (SegArr_First) {                                                     \
            memcpy(SegArr_SA->Tail->Items + SegArr_SA->Tail->Size, SegArr_Src,  \
                   SegArr_First * sizeof(*SegArr_Src));                         \
            SegArr_SA->Tail->Size += SegArr_First;                              \
        }                                                                       \
        if (SegArr_Left > SegArr_First) {                                       \
            u32 SegArr_Rest = SegArr_Left - SegArr_First;                       \
            SegmentedArray__Grow(SegArr_SA, A, SegArr_Rest);                    \
            memcpy(SegArr_SA->Tail->Items, SegArr_Src + SegArr_First,           \
                   SegArr_Rest * sizeof(*SegArr_Src));                          \
            SegArr_SA->Tail->Size = SegArr_Rest;                                \
        }                                                                       \
        SegArr_SA->Size += SegArr_Left;                                         \
    } while (0)

#define SegmentedArrayPushArray(SA, A, Arr)                                     \
    do {                                                                        \
        __typeof__(Arr) SegArr_Arr = (Arr);                                     \
        SegmentedArrayPushN(SA, A, SegArr_Arr->Items, SegArr_Arr->Size);        \
    } while (0)

#define SegmentedArrayAt(SA, Index, Out)                                 \
    do {                                                                 \
        __typeof__(SA) SegArr_SA = (SA);                                 \
        u32 SegArr_I = (Index);                                          \
        assert(SegArr_I < SegArr_SA->Size && "Index out of bounds");     \
        __typeof__(SegArr_SA->Head) SegArr_N = SegArr_SA->Head;          \
        while (SegArr_I >= SegArr_N->Size) {                             \
            SegArr_I -= SegArr_N->Size;                                  \
            SegArr_N = SegArr_N->Next;                                   \
        }                                                                \
        (Out) = &SegArr_N->Items[SegArr_I];                              \
    } while (0)

#define SegmentedArrayDeleteSwap(SA, Index)                              \
    do {                                                                 \
        __typeof__(SA) SegArr_SA = (SA);                                 \
        u32 SegArr_I = (Index);                                          \
        assert(SegArr_I < SegArr_SA->Size && "Index out of bounds");     \
        __typeof__(SegArr_SA->Head) SegArr_N = SegArr_SA->Head;          \
        while (SegArr_I >= SegArr_N->Size) {                             \
            SegArr_I -= SegArr_N->Size;                                  \
            SegArr_N = SegArr_N->Next;                                   \
        }                                                                \
        __typeof__(SegArr_SA->Head) SegArr_T = SegArr_SA->Tail;          \
        SegArr_N->Items[SegArr_I] = SegArr_T->Items[--SegArr_T->Size];   \
        --SegArr_SA->Size;                                               \
        if (!SegArr_T->Size && SegArr_T->Prev)                           \
            SegArr_SA->Tail = SegArr_T->Prev;                            \
    } while (0)

#define SegmentedArrayPopN(SA, Count)                                    \
    do {                                                                 \
        __typeof__(SA) SegArr_SA = (SA);                                 \
        u32 SegArr_Left = (Count);                                       \
        assert(SegArr_Left <= SegArr_SA->Size && "Pop past start");     \
        SegArr_SA->Size -= SegArr_Left;                                  \
        while (SegArr_Left) {                                            \
            __typeof__(SegArr_SA->Head) SegArr_T = SegArr_SA->Tail;      \
            u32 SegArr_Take =                                            \
                SegArr_Left < SegArr_T->Size ? SegArr_Left : SegArr_T->Size; \
            SegArr_T->Size -= SegArr_Take;                               \
            SegArr_Left -= SegArr_Take;                                  \
            if (!SegArr_T->Size && SegArr_T->Prev)                       \
                SegArr_SA->Tail = SegArr_T->Prev;                        \
        }                                                                \
    } while (0)

#define SegmentedArrayPop(SA) SegmentedArrayPopN(SA, 1)

#define SegmentedArrayForEach(SA, It)                                          \
    for (__typeof__((SA)->Head) It##_Node = (SA)->Head; It##_Node;              \
         It##_Node = It##_Node->Next)                                          \
        for (__typeof__(It##_Node->Items[0]) *It = It##_Node->Items;           \
             It < It##_Node->Items + It##_Node->Size; ++It)

#define SegmentedArrayFlatten(SA, A, Out)                                       \
    do {                                                                        \
        __typeof__(SA) SegArr_SA = (SA);                                        \
        __typeof__(Out) SegArr_Out = (Out);                                     \
        __typeof__(SegArr_SA->Head->Items[0]) *SegArr_Items = ArenaAllocArray(  \
            (A), __typeof__(SegArr_SA->Head->Items[0]), SegArr_SA->Size);       \
        u32 SegArr_Pos = 0;                                                     \
        for (__typeof__(SegArr_SA->Head) SegArr_N = SegArr_SA->Head; SegArr_N;  \
             SegArr_N = SegArr_N->Next) {                                       \
            memcpy(SegArr_Items + SegArr_Pos, SegArr_N->Items,                  \
                   SegArr_N->Size * sizeof(SegArr_N->Items[0]));                \
            SegArr_Pos += SegArr_N->Size;                                       \
        }                                                                       \
        SegArr_Out->Items = SegArr_Items;                                       \
        SegArr_Out->Size = SegArr_SA->Size;                                     \
    } while (0)

#endif  // SEGMENTED_ARRAY_H

#if defined(SEGMENTED_ARRAY_TESTS) && !defined(SEGMENTED_ARRAY_TESTS_DONE)
#define SEGMENTED_ARRAY_TESTS_DONE

SegmentedArrayDefine(int_seg_array, i32);

UTEST(segmented_array, init) {
    int_seg_array SegArray;
    SegmentedArrayInit(&SegArray);
    ASSERT_EQ(SegArray.Size, 0);
}

UTEST(segmented_array, push_iterate_pop) {
    arena *A = ArenaInit();
    int_seg_array SA;
    SegmentedArrayInit(&SA);
    u32 Size = 1000;
    ForI(Size) SegmentedArrayPush(&SA, A, (i32)I);
    ForI(Size) { int *E; SegmentedArrayAt(&SA, I, E); ASSERT_EQ(*E, I); }
    ASSERT_EQ(SA.Size, Size);
    i32 I = 0; SegmentedArrayForEach(&SA, E) ASSERT_EQ(*E, I++);
    while (SA.Size) {
        int *E; SegmentedArrayAt(&SA, SA.Size - 1, E); ASSERT_EQ(*E, SA.Size - 1);
        SegmentedArrayPop(&SA);
    }
    ASSERT_EQ(SA.Size, 0);
    ArenaRelease(A);
}

#ifndef ARRAY_TESTS
#include "array.h"
ArrayDefine(int_array, i32);
#endif

UTEST(segmented_array, push_n_pop_n) {
    arena *A = ArenaInit();
    int_seg_array SA;
    SegmentedArrayInit(&SA);
    i32 Elements[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
    i32 N = 100;
    ForI(N) SegmentedArrayPushN(&SA, A, Elements, ARRAY_SIZE(Elements));
    ASSERT_EQ(SA.Size, N * ARRAY_SIZE(Elements));
    int_array Arr; ArrayInit(&Arr, A, ARRAY_SIZE(Elements));
    ForI(ARRAY_SIZE(Elements)) *ArrayAt(&Arr, I) = Elements[I];
    ForI(N) SegmentedArrayPushArray(&SA, A, &Arr);
    ASSERT_EQ(SA.Size, 2 * N * ARRAY_SIZE(Elements));
    i32 I = 0; SegmentedArrayForEach(&SA, E)
        ASSERT_EQ(*E, Elements[I++ % ARRAY_SIZE(Elements)]);
    ForI(2 * N) SegmentedArrayPopN(&SA, ARRAY_SIZE(Elements));
    ASSERT_EQ(SA.Size, 0);
    ArenaRelease(A);
}

UTEST(segmented_array, flatten) {
    arena *A = ArenaInit();
    int_seg_array SA;
    SegmentedArrayInit(&SA);
    i32 Size = 1000;
    ForI(Size) SegmentedArrayPush(&SA, A, I);
    int_array Flattened;
    ArrayInit(&Flattened, A, SA.Size);
    SegmentedArrayFlatten(&SA, A, &Flattened);
    i32 I = 0; SegmentedArrayForEach(&SA, E)
        ASSERT_EQ(*E, *ArrayAt(&Flattened, I++));
    ArenaRelease(A);
}

UTEST(segmented_array, del_swap) {
    arena *A = ArenaInit();
    int_seg_array SA;
    SegmentedArrayInit(&SA);
    i32 Size = 1000;
    ForI(Size) SegmentedArrayPush(&SA, A, I);
    while (SA.Size > 1) {
        SegmentedArrayDeleteSwap(&SA, 0);
        int *E; SegmentedArrayAt(&SA, 0, E); 
        ASSERT_EQ(*E, SA.Size);
    }
    ASSERT_EQ(SA.Size, 1);
    ArenaRelease(A);
}

#endif
