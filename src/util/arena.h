#ifndef UTIL_ARENA_H
#define UTIL_ARENA_H

#include <stdbool.h>
#include <stddef.h>

typedef struct ArenaChunk ArenaChunk;

typedef struct {
    ArenaChunk *head;
    ArenaChunk *current;
    size_t default_cap;
} Arena;

bool arena_init(Arena *a, size_t default_cap);
void arena_reset(Arena *a);
void arena_free(Arena *a);
void *arena_alloc(Arena *a, size_t size, size_t align);
size_t arena_chunk_count(const Arena *a);
size_t arena_bytes_used(const Arena *a);
size_t arena_bytes_allocated(const Arena *a);

#endif
