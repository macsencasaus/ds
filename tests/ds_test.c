#include "utest.h"

#define ForI(N) for (i32 I = 0; I < (N); ++I)
#define ARRAY_SIZE(Arr) (sizeof(Arr)/sizeof(*(Arr)))

#define ARENA_IMPLEMENTATION
#define ARENA_TESTS
#include "../arena.h"

#define ARRAY_TESTS
#include "../array.h"

#define LINKED_LIST_TESTS
#include "../linked_list.h"

#define SEGMENTED_ARRAY_TESTS
#include "../segmented_array.h"

#define HASH_MAP_TESTS
#include "../hash_map.h"

UTEST_MAIN();
