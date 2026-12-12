#include "utest.h"

#define ForI(N) for (i32 I = 0; I < (N); ++I)

#define ARENA_IMPLEMENTATION
#define ARENA_TESTS
#include "../arena.h"

#define ARRAY_TESTS
#include "../array.h"

#define LINKED_LIST_TESTS
#include "../linked_list.h"

UTEST_MAIN();
