#include "util/arena.h"

#include <stdalign.h>
#include <stdint.h>
#include <stdlib.h>

struct ArenaChunk {
    struct ArenaChunk *next;
    size_t cap;
    size_t used;
    uint8_t *buf;
};

static ArenaChunk *arena_chunk_new(size_t cap) {
    size_t align = alignof(max_align_t);
    size_t hdr_size = (sizeof(ArenaChunk) + (align - 1u)) & ~(align - 1u);
    if (cap > SIZE_MAX - hdr_size) return NULL;
    ArenaChunk *chunk = malloc(hdr_size + cap);
    if (!chunk) return NULL;
    chunk->next = NULL;
    chunk->cap = cap;
    chunk->used = 0;
    chunk->buf = (uint8_t *)chunk + hdr_size;
    return chunk;
}

bool arena_init(Arena *a, size_t default_cap) {
    if (!a) return false;
    a->head = NULL;
    a->current = NULL;
    a->default_cap = default_cap > 0 ? default_cap : 4096u;
    ArenaChunk *first = arena_chunk_new(a->default_cap);
    if (!first) return false;
    a->head = first;
    a->current = first;
    return true;
}

void arena_reset(Arena *a) {
    if (!a) return;
    for (ArenaChunk *c = a->head; c; c = c->next) {
        c->used = 0;
    }
    a->current = a->head;
}

void arena_free(Arena *a) {
    if (!a) return;
    ArenaChunk *c = a->head;
    while (c) {
        ArenaChunk *next = c->next;
        free(c);
        c = next;
    }
    a->head = NULL;
    a->current = NULL;
}

void *arena_alloc(Arena *a, size_t size, size_t align) {
    if (!a || size == 0) return NULL;
    if (align == 0) align = 1u;
    if ((align & (align - 1u)) != 0u || align > alignof(max_align_t)) return NULL;
    size_t mask = align - 1u;

    ArenaChunk *c = a->current ? a->current : a->head;
    ArenaChunk *last = c;

    while (c) {
        if (c->used <= SIZE_MAX - mask) {
            size_t aligned = (c->used + mask) & ~mask;
            if (aligned <= c->cap && size <= c->cap - aligned) {
                c->used = aligned + size;
                a->current = c;
                return c->buf + aligned;
            }
        }
        last = c;
        c = c->next;
    }

    size_t base_cap = last ? last->cap : a->default_cap;
    size_t next_cap = (base_cap <= SIZE_MAX / 2u) ? (base_cap * 2u) : base_cap;
    if (next_cap < a->default_cap) next_cap = a->default_cap;
    if (next_cap < size) next_cap = size;

    ArenaChunk *fresh = arena_chunk_new(next_cap);
    if (!fresh) return NULL;

    if (last) {
        last->next = fresh;
    } else {
        a->head = fresh;
    }
    a->current = fresh;
    fresh->used = size;
    return fresh->buf;
}

size_t arena_chunk_count(const Arena *a) {
    if (!a) return 0;
    size_t count = 0;
    for (const ArenaChunk *c = a->head; c; c = c->next) {
        count++;
    }
    return count;
}

size_t arena_bytes_used(const Arena *a) {
    if (!a) return 0;
    size_t total = 0;
    for (const ArenaChunk *c = a->head; c; c = c->next) {
        total += c->used;
    }
    return total;
}

size_t arena_bytes_allocated(const Arena *a) {
    if (!a) return 0;
    size_t total = 0;
    for (const ArenaChunk *c = a->head; c; c = c->next) {
        total += c->cap;
    }
    return total;
}
