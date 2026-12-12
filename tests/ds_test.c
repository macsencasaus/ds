#include "utest.h"

#define ForI(N) for (i32 I = 0; I < (N); ++I)

#define ARENA_IMPLEMENTATION
#define ARENA_TESTS
#include "../arena.h"

#define ARRAY_TESTS
#include "../array.h"

UTEST_MAIN();
