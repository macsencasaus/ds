// Doubly linked list.
//
// LinkedListDefine(Name, T)
// void  LinkedListInit(list *L, arena *A)
// node *LinkedListFirst(list *L)
// node *LinkedListLast(list *L)
// node *LinkedListEnd(list *L)
// void  LinkedListInsertAfter(list *L, arena *A, node *Node, element Val)
// void  LinkedListInsertBefore(list *L, arena *A, node *Node, element Val)
// void  LinkedListPushFront(list *L, arena *A, element Val)
// void  LinkedListPushBack(list *L, arena *A, element Val)
// void  LinkedListRemove(list *L, node *Node)
//       LinkedListForEach(list *L, It)                         It: node *
//       LinkedListForEachReverse(list *L, It)                  It: node *
// void  LinkedListFlatten(list *L, arena *A, array *Out)

#ifndef LINKED_LIST_H
#define LINKED_LIST_H

#include <assert.h>
#include <stddef.h>

#include "arena.h"
#include "types.h"

#define LinkedListDefine(Name, T)           \
    typedef struct Name##_node Name##_node; \
    struct Name##_node {                    \
        Name##_node *Next;                  \
        Name##_node *Prev;                  \
        T Value;                            \
    };                                      \
    typedef struct {                        \
        Name##_node *Sentinel;              \
        u32 Size;                           \
    } Name

#define LinkedListInit(L, A)                        \
    do {                                            \
        __typeof__(L) LnkLst_L = (L);               \
        __typeof__(LnkLst_L->Sentinel) LnkLst_S =   \
            ArenaAlloc((A), __typeof__(*LnkLst_S)); \
        LnkLst_S->Next = LnkLst_S;                  \
        LnkLst_S->Prev = LnkLst_S;                  \
        LnkLst_L->Sentinel = LnkLst_S;              \
        LnkLst_L->Size = 0;                         \
    } while (0)

#define LinkedListFirst(L) ((L)->Sentinel->Next)

#define LinkedListLast(L) ((L)->Sentinel->Prev)

#define LinkedListEnd(L) ((L)->Sentinel)

#define LinkedListInsertAfter(L, A, Node, Val)            \
    do {                                                  \
        __typeof__(L) LnkLst_L = (L);                     \
        __typeof__(LnkLst_L->Sentinel) LnkLst_P = (Node); \
        __typeof__(LnkLst_P) LnkLst_N =                   \
            ArenaAlloc((A), __typeof__(*LnkLst_N));       \
        LnkLst_N->Value = (Val);                          \
        LnkLst_N->Prev = LnkLst_P;                        \
        LnkLst_N->Next = LnkLst_P->Next;                  \
        LnkLst_P->Next->Prev = LnkLst_N;                  \
        LnkLst_P->Next = LnkLst_N;                        \
        ++LnkLst_L->Size;                                 \
    } while (0)

#define LinkedListInsertBefore(L, A, Node, Val) \
    LinkedListInsertAfter(L, A, (Node)->Prev, Val)

#define LinkedListPushFront(L, A, Val)                                 \
    do {                                                               \
        __typeof__(L) LnkLst_PF = (L);                                 \
        LinkedListInsertAfter(LnkLst_PF, A, LnkLst_PF->Sentinel, Val); \
    } while (0)

#define LinkedListPushBack(L, A, Val)                                        \
    do {                                                                     \
        __typeof__(L) LnkLst_PB = (L);                                       \
        LinkedListInsertAfter(LnkLst_PB, A, LinkedListLast(LnkLst_PB), Val); \
    } while (0)

#define LinkedListRemove(L, Node)                                               \
    do {                                                                        \
        __typeof__(L) LnkLst_L = (L);                                           \
        __typeof__(LnkLst_L->Sentinel) LnkLst_N = (Node);                       \
        assert(LnkLst_N != LnkLst_L->Sentinel && "Cannot remove the sentinel"); \
        LnkLst_N->Prev->Next = LnkLst_N->Next;                                  \
        LnkLst_N->Next->Prev = LnkLst_N->Prev;                                  \
        --LnkLst_L->Size;                                                       \
    } while (0)

#define LinkedListForEach(L, It)                            \
    for (__typeof__((L)->Sentinel) It = LinkedListFirst(L); \
         It != (L)->Sentinel; It = It->Next)

#define LinkedListForEachReverse(L, It)                    \
    for (__typeof__((L)->Sentinel) It = LinkedListLast(L); \
         It != (L)->Sentinel; It = It->Prev)

#define LinkedListFlatten(L, A, Out)                                             \
    do {                                                                         \
        __typeof__(L) LnkLst_L = (L);                                            \
        __typeof__(Out) LnkLst_Out = (Out);                                      \
        __typeof__(LnkLst_L->Sentinel->Value) *LnkLst_Items = ArenaAllocArray(   \
            (A), __typeof__(LnkLst_L->Sentinel->Value), LnkLst_L->Size);         \
        __typeof__(LnkLst_L->Sentinel) LnkLst_N = LinkedListFirst(LnkLst_L);     \
        for (u32 LnkLst_I = 0; LnkLst_I < LnkLst_L->Size; ++LnkLst_I) {          \
            assert(LnkLst_N != LnkLst_L->Sentinel && "Size exceeds node count"); \
            LnkLst_Items[LnkLst_I] = LnkLst_N->Value;                            \
            LnkLst_N = LnkLst_N->Next;                                           \
        }                                                                        \
        assert(LnkLst_N == LnkLst_L->Sentinel && "Node count exceeds Size");     \
        LnkLst_Out->Items = LnkLst_Items;                                        \
        LnkLst_Out->Size = LnkLst_L->Size;                                       \
    } while (0)

#endif  // LINKED_LIST_H

#if defined(LINKED_LIST_TESTS) && !defined(LINKED_LIST_TESTS_DONE)
#define LINKED_LIST_TESTS_DONE

LinkedListDefine(int_list, i32);

UTEST(linked_list, init) {
    arena *A = ArenaInit();
    int_list L;
    LinkedListInit(&L, A);
    ASSERT_EQ(L.Sentinel->Next, L.Sentinel->Prev);
    ASSERT_EQ(L.Size, 0u);
    ArenaRelease(A);
}

UTEST(linked_list, push_back_iterate_and_pop) {
    arena *A = ArenaInit();
    int_list L;
    LinkedListInit(&L, A);
    i32 Size = 1000;
    ForI(Size) LinkedListPushBack(&L, A, I);
    ASSERT_EQ(L.Size, Size);
    i32 I = 0; LinkedListForEach(&L, Node) ASSERT_EQ(Node->Value, I++);
    LinkedListForEach(&L, Node) Node->Value = 0;
    LinkedListForEach(&L, Node) ASSERT_EQ(Node->Value, 0);
    while (L.Size) LinkedListRemove(&L, LinkedListFirst(&L));
    ASSERT_EQ(L.Size, 0);
    ArenaRelease(A);
}

UTEST(linked_list, push_front_iterate_and_pop) {
    arena *A = ArenaInit();
    int_list L;
    LinkedListInit(&L, A);
    i32 Size = 1000;
    ForI(Size) LinkedListPushFront(&L, A, I);
    ASSERT_EQ(L.Size, Size);
    i32 I = Size; LinkedListForEach(&L, Node) ASSERT_EQ(Node->Value, --I);
    while (L.Size) LinkedListRemove(&L, LinkedListLast(&L));
    ASSERT_EQ(L.Size, 0);
    ArenaRelease(A);
}

UTEST(linked_list, insert) {
    arena *A = ArenaInit();
    int_list L;
    LinkedListInit(&L, A);
    i32 Size = 1000;
    int_list_node *Left = LinkedListFirst(&L),
                  *Right = LinkedListEnd(&L);
    ForI(Size / 2) {
        LinkedListInsertAfter(&L, A, Left, I);
        LinkedListInsertBefore(&L, A, Right, Size - I - 1);
        Left = Left->Next;
        Right = Right->Prev;
    }
    i32 I = 0; LinkedListForEach(&L, Node) ASSERT_EQ(Node->Value, I++);
    ArenaRelease(A);
}

#ifndef ARRAY_TESTS
#include "array.h"
ArrayDefine(int_array, i32);
#endif
UTEST(linked_list, flatten) {
    arena *A = ArenaInit();
    int_list L;
    LinkedListInit(&L, A);
    i32 Size = 1000;
    ForI(Size) LinkedListPushFront(&L, A, I);
    int_array Flattened;
    LinkedListFlatten(&L, A, &Flattened);
    ASSERT_EQ(L.Size, Flattened.Size);
    i32 I = 0; LinkedListForEach(&L, Node)
        ASSERT_EQ(Node->Value, *ArrayAt(&Flattened, I++));
    ArenaRelease(A);
}

#endif
