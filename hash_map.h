// Hash map with open addressing and linear probing.
//
// Configuration:
//   HASH_MAP_INIT_CAPACITY                          u32
//   HASH_MAP_DEFAULT_LOAD_FACTOR                    u32 (percent, 1-100)
//
// HashMapDefine(Name, K, V)
// void HashMapInit(hash_map *HM, arena *A, u64 (*Hash)(const key *Key), bool (*Eq)(const key *Key1, const key *Key2), ...)
//                                                   .LoadFactor: u32 (percent, 1-100)
// void HashMapInsert(hash_map *HM, arena *A, key Key, value Value)
// void HashMapAt(hash_map *HM, key Key, value *Out)
// void HashMapRemove(hash_map *HM, key Key)
// void HashMapContains(hash_map *HM, key Key, bool Out)
// u32  HM->Count
//      HashMapForEachEntry(hash_map *HM, It)                      It: entry *
//
// Entries are kept dense: removal swaps the last entry into the removed one's place, so
// iteration order is not stable across removals. Do not insert or remove while iterating.

#ifndef HASH_MAP_H
#define HASH_MAP_H

#include <assert.h>
#include <stdbool.h>

#include "arena.h"
#include "array.h"
#include "segmented_array.h"
#include "types.h"

#ifndef HASH_MAP_INIT_CAPACITY
#define HASH_MAP_INIT_CAPACITY 16
#endif

#ifndef HASH_MAP_DEFAULT_LOAD_FACTOR
#define HASH_MAP_DEFAULT_LOAD_FACTOR 70
#endif

typedef struct {
    u32 LoadFactor;
} hash_map_params;

typedef u32 hash_map_entry_state;
enum {
    HashMapEntryState_Empty,
    HashMapEntryState_Occupied,
    HashMapEntryState_Available,
};

#define HashMapDefine(Name, K, V)                                     \
    typedef struct {                                                  \
        K Key;                                                        \
        V Value;                                                      \
        u32 SlotIndex;                                                \
    } Name##_entry;                                                   \
    SegmentedArrayDefine(Name##_entry_segmented_array, Name##_entry); \
    typedef struct {                                                  \
        u64 Hash;                                                     \
        hash_map_entry_state Tombstone;                               \
        u32 EntryIndex;                                               \
    } Name##_slot;                                                    \
    ArrayDefine(Name##_slot_array, Name##_slot);                      \
    typedef struct {                                                  \
        u64 (*Hash)(const K *Key);                                    \
        bool (*Eq)(const K *Key1, const K *Key2);                     \
        Name##_entry_segmented_array Entries;                         \
        Name##_slot_array Slots;                                      \
        u32 LoadFactor;                                               \
        u32 Count;                                                    \
        u32 Used;                                                     \
    } Name

#define HashMapInit(HM, A, HashF, EqF, ...)                                          \
    do {                                                                             \
        __typeof__(HM) HashMap_HM = (HM);                                            \
        hash_map_params HashMap_Params = (hash_map_params){__VA_ARGS__};             \
        HashMap_HM->Hash = (HashF);                                                  \
        HashMap_HM->Eq = (EqF);                                                      \
        SegmentedArrayInit(&HashMap_HM->Entries);                                    \
        ArrayInit(&HashMap_HM->Slots, A, HASH_MAP_INIT_CAPACITY);                    \
        HashMap_HM->LoadFactor = HashMap_Params.LoadFactor                           \
                                     ? HashMap_Params.LoadFactor                     \
                                     : HASH_MAP_DEFAULT_LOAD_FACTOR;                 \
        assert(HashMap_HM->LoadFactor <= 100 && "LoadFactor must be 1-100 percent"); \
        HashMap_HM->Count = 0;                                                       \
        HashMap_HM->Used = 0;                                                        \
    } while (0)

#define HashMap__EntryType(HM) __typeof__((HM)->Entries.Head->Items[0])
#define HashMap__SlotType(HM) __typeof__((HM)->Slots.Items[0])
#define HashMap__KeyType(HM) __typeof__((HM)->Entries.Head->Items[0].Key)
#define HashMap__ValueType(HM) __typeof__((HM)->Entries.Head->Items[0].Value)

#define HashMap__InsertEntryIndex(HM, KeyHash, EI, SlotIndexOut)                      \
    do {                                                                              \
        u64 HashMap_IHash = (KeyHash);                                                \
        u32 HashMap_IEntry = (EI);                                                    \
        u32 HashMap_IN = (HM)->Slots.Size;                                            \
        u32 HashMap_IStart = (u32)(HashMap_IHash % HashMap_IN);                       \
        for (u32 HashMap_II = 0; HashMap_II < HashMap_IN; ++HashMap_II) {             \
            u32 HashMap_ISlotIndex = (HashMap_IStart + HashMap_II) % HashMap_IN;      \
            HashMap__SlotType(HM) *HashMap_ISlot =                                    \
                ArrayAt(&(HM)->Slots, HashMap_ISlotIndex);                            \
            if (HashMap_ISlot->Tombstone != HashMapEntryState_Occupied) {             \
                if (HashMap_ISlot->Tombstone == HashMapEntryState_Empty) ++(HM)->Used; \
                HashMap_ISlot->Hash = HashMap_IHash;                                  \
                HashMap_ISlot->Tombstone = HashMapEntryState_Occupied;                \
                HashMap_ISlot->EntryIndex = HashMap_IEntry;                           \
                (SlotIndexOut) = HashMap_ISlotIndex;                                  \
                break;                                                                \
            }                                                                         \
        }                                                                             \
    } while (0)

#define HashMap__Rebuild(HM, A, NewSize)                                             \
    do {                                                                             \
        __typeof__((HM)->Slots) HashMap_ROld = (HM)->Slots;                          \
        ArrayInit(&(HM)->Slots, A, NewSize);                                         \
        (HM)->Used = 0;                                                              \
        u32 HashMap_REntryIndex = 0;                                                 \
        SegmentedArrayForEach(&(HM)->Entries, HashMap_REntry) {                      \
            u64 HashMap_RHash = HashMap_ROld.Items[HashMap_REntry->SlotIndex].Hash;  \
            HashMap__InsertEntryIndex(HM, HashMap_RHash, HashMap_REntryIndex,        \
                                      HashMap_REntry->SlotIndex);                    \
            ++HashMap_REntryIndex;                                                   \
        }                                                                            \
    } while (0)

#define HashMap__Find(HM, KeyP, SlotOut, HashOut)                                       \
    do {                                                                                \
        (SlotOut) = NULL;                                                               \
        (HashOut) = (HM)->Hash(KeyP);                                                   \
        u32 HashMap_FN = (HM)->Slots.Size;                                              \
        u32 HashMap_FStart = (u32)((HashOut) % HashMap_FN);                             \
        for (u32 HashMap_FI = 0; HashMap_FI < HashMap_FN; ++HashMap_FI) {               \
            HashMap__SlotType(HM) *HashMap_FSlot =                                      \
                ArrayAt(&(HM)->Slots, (HashMap_FStart + HashMap_FI) % HashMap_FN);      \
            if (HashMap_FSlot->Tombstone == HashMapEntryState_Empty) break;             \
            if (HashMap_FSlot->Tombstone == HashMapEntryState_Available) continue;      \
            if (HashMap_FSlot->Hash != (HashOut)) continue;                             \
            HashMap__EntryType(HM) *HashMap_FEntry = NULL;                              \
            SegmentedArrayAt(&(HM)->Entries, HashMap_FSlot->EntryIndex, HashMap_FEntry); \
            if (!(HM)->Eq(&HashMap_FEntry->Key, KeyP)) continue;                        \
            (SlotOut) = HashMap_FSlot;                                                  \
            break;                                                                      \
        }                                                                               \
    } while (0)

#define HashMapInsert(HM, A, Key_, Value_)                                                   \
    do {                                                                                     \
        __typeof__(HM) HashMap_HM = (HM);                                                    \
        HashMap__KeyType(HashMap_HM) HashMap_Key = (Key_);                                   \
        HashMap__ValueType(HashMap_HM) HashMap_Value = (Value_);                             \
        HashMap__SlotType(HashMap_HM) *HashMap_Slot = NULL;                                  \
        u64 HashMap_Hash;                                                                    \
        HashMap__Find(HashMap_HM, &HashMap_Key, HashMap_Slot, HashMap_Hash);                 \
        HashMap__EntryType(HashMap_HM) *HashMap_Entry = NULL;                                \
        if (HashMap_Slot) {                                                                  \
            SegmentedArrayAt(&HashMap_HM->Entries, HashMap_Slot->EntryIndex, HashMap_Entry); \
            HashMap_Entry->Value = HashMap_Value;                                            \
            break;                                                                           \
        }                                                                                    \
        u64 HashMap_Size = HashMap_HM->Slots.Size;                                           \
        if ((u64)(HashMap_HM->Used + 1) * 100 > HashMap_Size * HashMap_HM->LoadFactor) {     \
            u64 HashMap_NewSize = (u64)(HashMap_HM->Count + 1) * 200 >                       \
                                          HashMap_Size * HashMap_HM->LoadFactor              \
                                      ? HashMap_Size << 1                                    \
                                      : HashMap_Size;                                        \
            assert(HashMap_NewSize <= UINT32_MAX && "Hash map too large");                   \
            HashMap__Rebuild(HashMap_HM, A, (u32)HashMap_NewSize);                           \
        }                                                                                    \
        u32 HashMap_SlotIndex = 0;                                                           \
        HashMap__InsertEntryIndex(HashMap_HM, HashMap_Hash, HashMap_HM->Entries.Size,        \
                                  HashMap_SlotIndex);                                        \
        HashMap__EntryType(HashMap_HM) HashMap_NewEntry = {                                  \
            .Key = HashMap_Key, .Value = HashMap_Value, .SlotIndex = HashMap_SlotIndex};     \
        SegmentedArrayPush(&HashMap_HM->Entries, A, HashMap_NewEntry);                       \
        ++HashMap_HM->Count;                                                                 \
    } while (0)

#define HashMapAt(HM, Key_, Out)                                                             \
    do {                                                                                     \
        __typeof__(HM) HashMap_HM = (HM);                                                    \
        HashMap__KeyType(HashMap_HM) HashMap_Key = (Key_);                                   \
        HashMap__SlotType(HashMap_HM) *HashMap_Slot = NULL;                                  \
        u64 HashMap_Hash;                                                                    \
        HashMap__Find(HashMap_HM, &HashMap_Key, HashMap_Slot, HashMap_Hash);                 \
        HashMap__ValueType(HashMap_HM) *HashMap_Out = NULL;                                  \
        if (HashMap_Slot) {                                                                  \
            HashMap__EntryType(HashMap_HM) *HashMap_Entry = NULL;                            \
            SegmentedArrayAt(&HashMap_HM->Entries, HashMap_Slot->EntryIndex, HashMap_Entry); \
            HashMap_Out = &HashMap_Entry->Value;                                             \
        }                                                                                    \
        (Out) = HashMap_Out;                                                                 \
    } while (0)

#define HashMapRemove(HM, Key_)                                                              \
    do {                                                                                     \
        __typeof__(HM) HashMap_HM = (HM);                                                    \
        HashMap__KeyType(HashMap_HM) HashMap_Key = (Key_);                                   \
        HashMap__SlotType(HashMap_HM) *HashMap_Slot = NULL;                                  \
        u64 HashMap_Hash;                                                                    \
        HashMap__Find(HashMap_HM, &HashMap_Key, HashMap_Slot, HashMap_Hash);                 \
        if (!HashMap_Slot) break;                                                            \
        u32 HashMap_EI = HashMap_Slot->EntryIndex;                                           \
        u32 HashMap_Last = HashMap_HM->Entries.Size - 1;                                     \
        if (HashMap_EI != HashMap_Last) {                                                    \
            HashMap__EntryType(HashMap_HM) *HashMap_LastEntry = NULL;                        \
            SegmentedArrayAt(&HashMap_HM->Entries, HashMap_Last, HashMap_LastEntry);         \
            ArrayAt(&HashMap_HM->Slots, HashMap_LastEntry->SlotIndex)->EntryIndex =          \
                HashMap_EI;                                                                  \
        }                                                                                    \
        SegmentedArrayDeleteSwap(&HashMap_HM->Entries, HashMap_EI);                          \
        HashMap_Slot->Tombstone = HashMapEntryState_Available;                               \
        --HashMap_HM->Count;                                                                 \
    } while (0)

#define HashMapContains(HM, Key_, Out)                                       \
    do {                                                                     \
        __typeof__(HM) HashMap_HM = (HM);                                    \
        HashMap__KeyType(HashMap_HM) HashMap_Key = (Key_);                   \
        HashMap__SlotType(HashMap_HM) *HashMap_Slot = NULL;                  \
        u64 HashMap_Hash;                                                    \
        HashMap__Find(HashMap_HM, &HashMap_Key, HashMap_Slot, HashMap_Hash); \
        (Out) = HashMap_Slot != NULL;                                        \
    } while (0)

#define HashMapForEachEntry(HM, It) SegmentedArrayForEach(&(HM)->Entries, It)

#endif  // HASH_MAP_H

HashMapDefine(int_int_map, i32, i32);

#if defined(HASH_MAP_TESTS) && !defined(HASH_MAP_TESTS_DONE)
#define HASH_MAP_TESTS_DONE

static u64 IdentityHash(const i32 *Key) { return (u64)(*Key); }
static u64 BadHash(const i32 *) { return 0; }
static bool IntEq(const i32 *A, const i32 *B) { return *A == *B; }

UTEST(hash_map, init) {
    arena *A = ArenaInit();
    int_int_map IIM;
    HashMapInit(&IIM, A, IdentityHash, IntEq);
    ASSERT_EQ(IIM.Count, 0);
    ArenaRelease(A);
}

#define TestInsertAndRemoveGivenHash(HashFn)                \
    do {                                                    \
        arena *A = ArenaInit();                             \
        int_int_map IIM;                                    \
        HashMapInit(&IIM, A, HashFn, IntEq);                \
        const usize N = 1000;                               \
        i32 Keys[N], Values[N];                             \
        ForI(N) { Keys[I] = I; Values[I] = N - I - 1; }     \
        ForI(N) HashMapInsert(&IIM, A, Keys[I], Values[I]); \
        ASSERT_EQ(IIM.Count, N);                            \
        ForI(N) {                                           \
            bool ContainsKey;                               \
            HashMapContains(&IIM, Keys[I], ContainsKey);    \
            ASSERT_TRUE(ContainsKey);                       \
            i32 *V; HashMapAt(&IIM, Keys[I], V);            \
            ASSERT_NE(V, NULL);                             \
            ASSERT_EQ(*V, Values[I]);                       \
            HashMapRemove(&IIM, Keys[I]);                   \
            ASSERT_EQ(IIM.Entries.Size, IIM.Count);         \
            HashMapContains(&IIM, Keys[I], ContainsKey);    \
            ASSERT_FALSE(ContainsKey);                      \
            HashMapAt(&IIM, Keys[I], V);                    \
            ASSERT_EQ(V, NULL);                             \
        }                                                   \
        ArenaRelease(A);                                    \
    } while (0)

UTEST(hash_map, insert_and_remove) {
    TestInsertAndRemoveGivenHash(IdentityHash);
    TestInsertAndRemoveGivenHash(BadHash);
}

UTEST(hash_map, foreach) {
    arena *A = ArenaInit();
    int_int_map IIM;
    HashMapInit(&IIM, A, IdentityHash, IntEq);
    const i32 N = 1000;
    i32 Values[N];
    ForI(N) Values[I] = 2 * I * I + 3 * I - 1;
    ForI(N) HashMapInsert(&IIM, A, I, Values[I]);
    ASSERT_EQ(IIM.Count, N);
    HashMapForEachEntry(&IIM, Entry)
        ASSERT_EQ(Entry->Value, Values[Entry->Key]);
    ArenaRelease(A);
}

UTEST(hash_map, foreach_after_remove) {
    arena *A = ArenaInit();
    int_int_map IIM;
    HashMapInit(&IIM, A, IdentityHash, IntEq);
    const i32 N = 1000;
    ForI(N) HashMapInsert(&IIM, A, I, 3 * I);
    for (i32 K = 0; K < N; K += 2) HashMapRemove(&IIM, K);
    ASSERT_EQ(IIM.Count, (u32)N / 2);
    ASSERT_EQ(IIM.Entries.Size, IIM.Count);
    bool Seen[N];
    ForI(N) Seen[I] = false;
    u32 Visited = 0;
    HashMapForEachEntry(&IIM, Entry) {
        ASSERT_EQ(Entry->Key % 2, 1);
        ASSERT_EQ(Entry->Value, 3 * Entry->Key);
        ASSERT_FALSE(Seen[Entry->Key]);
        Seen[Entry->Key] = true;
        ++Visited;
    }
    ASSERT_EQ(Visited, IIM.Count);
    ArenaRelease(A);
}

UTEST(hash_map, remove_then_reinsert) {
    arena *A = ArenaInit();
    int_int_map IIM;
    HashMapInit(&IIM, A, IdentityHash, IntEq);
    const i32 N = 500;
    ForI(N) HashMapInsert(&IIM, A, I, I);
    ForI(N) HashMapRemove(&IIM, I);
    ASSERT_EQ(IIM.Count, 0u);
    ASSERT_EQ(IIM.Entries.Size, 0u);
    for (i32 K = 0; K < N; K += 3) HashMapInsert(&IIM, A, K, -K);
    ASSERT_EQ(IIM.Entries.Size, IIM.Count);
    ForI(N) {
        i32 *V; HashMapAt(&IIM, I, V);
        if (I % 3 == 0) {
            ASSERT_NE(V, NULL);
            ASSERT_EQ(*V, -I);
        } else {
            ASSERT_EQ(V, NULL);
        }
    }
    u32 Visited = 0;
    HashMapForEachEntry(&IIM, Entry) {
        ASSERT_EQ(Entry->Key % 3, 0);
        ASSERT_EQ(Entry->Value, -Entry->Key);
        ++Visited;
    }
    ASSERT_EQ(Visited, IIM.Count);
    ArenaRelease(A);
}

UTEST(hash_map, remove_last_and_only) {
    arena *A = ArenaInit();
    int_int_map IIM;
    HashMapInit(&IIM, A, IdentityHash, IntEq);
    HashMapInsert(&IIM, A, 7, 70);
    HashMapRemove(&IIM, 7);
    ASSERT_EQ(IIM.Count, 0u);
    ASSERT_EQ(IIM.Entries.Size, 0u);
    HashMapForEachEntry(&IIM, Entry) ASSERT_TRUE(false);

    ForI(10) HashMapInsert(&IIM, A, I, I * 10);
    HashMapRemove(&IIM, 9);  // most recently inserted: no swap needed
    ASSERT_EQ(IIM.Count, 9u);
    ForI(9) { i32 *V; HashMapAt(&IIM, I, V); ASSERT_NE(V, NULL); ASSERT_EQ(*V, I * 10); }
    HashMapRemove(&IIM, 0);  // first: swaps the last entry in
    ForI(9) {
        i32 *V; HashMapAt(&IIM, I, V);
        if (I == 0) { ASSERT_EQ(V, NULL); } else { ASSERT_NE(V, NULL); ASSERT_EQ(*V, I * 10); }
    }
    ArenaRelease(A);
}

UTEST(hash_map, remove_missing) {
    arena *A = ArenaInit();
    int_int_map IIM;
    HashMapInit(&IIM, A, IdentityHash, IntEq);
    HashMapRemove(&IIM, 1);
    ASSERT_EQ(IIM.Count, 0u);
    ForI(10) HashMapInsert(&IIM, A, I, I);
    HashMapRemove(&IIM, 100);
    HashMapRemove(&IIM, -1);
    ASSERT_EQ(IIM.Count, 10u);
    ASSERT_EQ(IIM.Entries.Size, 10u);
    ArenaRelease(A);
}

#define TestGrowthAfterRemovalsGivenHash(HashFn)                          \
    do {                                                                  \
        arena *A = ArenaInit();                                           \
        int_int_map IIM;                                                  \
        HashMapInit(&IIM, A, HashFn, IntEq);                              \
        const i32 N = 2000;                                               \
        /* Insert keys in rounds, removing some from each round, so */    \
        /* rebuilds happen while tombstones and swapped entries exist. */ \
        for (i32 Round = 0; Round < 4; ++Round) {                         \
            i32 Base = Round * N;                                         \
            ForI(N) HashMapInsert(&IIM, A, Base + I, (Base + I) * 7);     \
            for (i32 K = 0; K < N; K += 3) HashMapRemove(&IIM, Base + K); \
            ASSERT_EQ(IIM.Entries.Size, IIM.Count);                       \
        }                                                                 \
        u32 Live = 0;                                                     \
        for (i32 K = 0; K < 4 * N; ++K) {                                 \
            i32 *V; HashMapAt(&IIM, K, V);                                \
            if ((K % N) % 3 == 0) {                                       \
                ASSERT_EQ(V, NULL);                                       \
            } else {                                                      \
                ASSERT_NE(V, NULL);                                       \
                ASSERT_EQ(*V, K * 7);                                     \
                ++Live;                                                   \
            }                                                             \
        }                                                                 \
        ASSERT_EQ(Live, IIM.Count);                                       \
        HashMapForEachEntry(&IIM, Entry) {                                \
            ASSERT_NE((Entry->Key % N) % 3, 0);                           \
            ASSERT_EQ(Entry->Value, Entry->Key * 7);                      \
        }                                                                 \
        ArenaRelease(A);                                                  \
    } while (0)

UTEST(hash_map, growth_after_removals) {
    TestGrowthAfterRemovalsGivenHash(IdentityHash);
    TestGrowthAfterRemovalsGivenHash(BadHash);
}

#endif
