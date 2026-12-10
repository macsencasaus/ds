// Includes every data structure header. Define DS_IMPLEMENTATION in one .c file to
// compile the implementations.
//
// Configuration:
//   DS_IMPLEMENTATION                               defines ARENA_IMPLEMENTATION and STRING_BUILDER_IMPLEMENTATION
//
// Includes types.h, arena.h, array.h, linked_list.h, segmented_array.h, string_builder.h, hash_map.h

#ifndef DS_H
#define DS_H

#include "types.h"
#include "arena.h"
#include "array.h"
#include "linked_list.h"
#include "segmented_array.h"
#include "string_builder.h"
#include "hash_map.h"

#endif  // DS_H

#if defined(DS_IMPLEMENTATION) && !defined(DS_IMPLEMENTATION_DONE)
#define DS_IMPLEMENTATION_DONE

#define ARENA_IMPLEMENTATION
#define STRING_BUILDER_IMPLEMENTATION
#include "arena.h"
#include "string_builder.h"

#endif  // DS_IMPLEMENTATION
