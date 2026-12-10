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
        u32 NextFree;                                                 \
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
        u32 FreeHead;                                                 \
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
        HashMap_HM->FreeHead = 0;                                                    \
    } while (0)

#define HashMap__EntryType(HM) __typeof__((HM)->Entries.Head->Items[0])
#define HashMap__SlotType(HM) __typeof__((HM)->Slots.Items[0])
#define HashMap__KeyType(HM) __typeof__((HM)->Entries.Head->Items[0].Key)
#define HashMap__ValueType(HM) __typeof__((HM)->Entries.Head->Items[0].Value)

#define HashMap__InsertEntryIndex(HM, KeyHash, EI)                                    \
    do {                                                                              \
        u64 HashMap_IHash = (KeyHash);                                                \
        u32 HashMap_IEntry = (EI);                                                    \
        u32 HashMap_IN = (HM)->Slots.Size;                                            \
        u32 HashMap_IStart = (u32)(HashMap_IHash % HashMap_IN);                       \
        for (u32 HashMap_II = 0; HashMap_II < HashMap_IN; ++HashMap_II) {             \
            HashMap__SlotType(HM) *HashMap_ISlot =                                    \
                ArrayAt(&(HM)->Slots, (HashMap_IStart + HashMap_II) % HashMap_IN);    \
            if (HashMap_ISlot->Tombstone != HashMapEntryState_Occupied) {             \
                if (HashMap_ISlot->Tombstone == HashMapEntryState_Empty) ++(HM)->Used; \
                HashMap_ISlot->Hash = HashMap_IHash;                                  \
                HashMap_ISlot->Tombstone = HashMapEntryState_Occupied;                \
                HashMap_ISlot->EntryIndex = HashMap_IEntry;                           \
                break;                                                                \
            }                                                                         \
        }                                                                             \
    } while (0)

#define HashMap__Rebuild(HM, A, NewSize)                                         \
    do {                                                                         \
        __typeof__((HM)->Slots) HashMap_ROld = (HM)->Slots;                      \
        ArrayInit(&(HM)->Slots, A, NewSize);                                     \
        (HM)->Used = 0;                                                          \
        for (u32 HashMap_RI = 0; HashMap_RI < HashMap_ROld.Size; ++HashMap_RI) { \
            HashMap__SlotType(HM) *HashMap_RSlot = &HashMap_ROld.Items[HashMap_RI]; \
            if (HashMap_RSlot->Tombstone == HashMapEntryState_Occupied)          \
                HashMap__InsertEntryIndex(HM, HashMap_RSlot->Hash,               \
                                          HashMap_RSlot->EntryIndex);            \
        }                                                                        \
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
        u32 HashMap_EntryIndex;                                                              \
        if (HashMap_HM->FreeHead) {                                                          \
            HashMap_EntryIndex = HashMap_HM->FreeHead - 1;                                   \
            SegmentedArrayAt(&HashMap_HM->Entries, HashMap_EntryIndex, HashMap_Entry);       \
            HashMap_HM->FreeHead = HashMap_Entry->NextFree;                                  \
            HashMap_Entry->Key = HashMap_Key;                                                \
            HashMap_Entry->Value = HashMap_Value;                                            \
            HashMap_Entry->NextFree = 0;                                                     \
        } else {                                                                             \
            HashMap_EntryIndex = HashMap_HM->Entries.Size;                                   \
            HashMap__EntryType(HashMap_HM) HashMap_NewEntry = {                              \
                .Key = HashMap_Key, .Value = HashMap_Value};                                 \
            SegmentedArrayPush(&HashMap_HM->Entries, A, HashMap_NewEntry);                   \
        }                                                                                    \
        HashMap__InsertEntryIndex(HashMap_HM, HashMap_Hash, HashMap_EntryIndex);             \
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
        HashMap__EntryType(HashMap_HM) *HashMap_Entry = NULL;                                \
        SegmentedArrayAt(&HashMap_HM->Entries, HashMap_Slot->EntryIndex, HashMap_Entry);     \
        HashMap_Entry->NextFree = HashMap_HM->FreeHead;                                      \
        HashMap_HM->FreeHead = HashMap_Slot->EntryIndex + 1;                                 \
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

#endif  // HASH_MAP_H
