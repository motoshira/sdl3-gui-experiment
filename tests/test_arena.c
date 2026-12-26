#include "util/arena.h"

#include <stdalign.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(cond)                                                              \
    do {                                                                         \
        if (!(cond)) {                                                           \
            fprintf(stderr, "FAIL: %s:%d: %s\n", __FILE__, __LINE__, #cond);     \
            exit(1);                                                             \
        }                                                                        \
    } while (0)

static void test_init_and_zero_alloc(void) {
    Arena a;
    CHECK(arena_init(&a, 128));
    CHECK(arena_chunk_count(&a) == 1);
    CHECK(arena_alloc(&a, 0, 1) == NULL);
    CHECK(arena_alloc(&a, 0, alignof(max_align_t)) == NULL);
    arena_free(&a);
    CHECK(arena_chunk_count(&a) == 0);
}

static void test_growth_and_pointer_stability(void) {
    Arena a;
    CHECK(arena_init(&a, 256));

    enum { N = 1000 };
    char *ptrs[N];
    char expected[64];

    for (int i = 0; i < N; i++) {
        int n = snprintf(expected, sizeof expected, "item_%05d_payload_0123456789", i);
        CHECK(n > 0 && (size_t)n < sizeof expected);
        size_t len = (size_t)n + 1;
        char *dst = arena_alloc(&a, len, 1);
        CHECK(dst != NULL);
        memcpy(dst, expected, len);
        ptrs[i] = dst;
    }

    CHECK(arena_chunk_count(&a) > 1);

    for (int i = 0; i < N; i++) {
        snprintf(expected, sizeof expected, "item_%05d_payload_0123456789", i);
        CHECK(strcmp(ptrs[i], expected) == 0);
    }

    arena_free(&a);
}

static void test_alignment_and_data_integrity(void) {
    Arena a;
    CHECK(arena_init(&a, 256));

    enum { N = 256 };
    uint64_t *blocks[N];
    size_t max_align = alignof(max_align_t);

    for (int i = 0; i < N; i++) {
        /* Intentionally misalign cursor with a 1-byte allocation */
        uint8_t *tag = arena_alloc(&a, 1, 1);
        CHECK(tag != NULL);
        *tag = (uint8_t)(i & 0xFF);

        uint64_t *blk = arena_alloc(&a, sizeof(uint64_t) * 4, max_align);
        CHECK(blk != NULL);
        CHECK(((uintptr_t)blk % max_align) == 0);
        for (int j = 0; j < 4; j++) {
            blk[j] = ((uint64_t)i << 8) | (uint64_t)j;
        }
        blocks[i] = blk;
    }

    CHECK(arena_chunk_count(&a) > 1);

    for (int i = 0; i < N; i++) {
        for (int j = 0; j < 4; j++) {
            CHECK(blocks[i][j] == (((uint64_t)i << 8) | (uint64_t)j));
        }
    }

    arena_free(&a);
}

static void test_oversized_single_alloc(void) {
    Arena a;
    CHECK(arena_init(&a, 256));

    const char *prefix = "keep_me_intact";
    char *first = arena_alloc(&a, strlen(prefix) + 1, 1);
    CHECK(first != NULL);
    strcpy(first, prefix);

    size_t big_size = 65536;
    uint8_t *big = arena_alloc(&a, big_size, alignof(max_align_t));
    CHECK(big != NULL);
    CHECK(((uintptr_t)big % alignof(max_align_t)) == 0);
    memset(big, 0xAB, big_size);

    CHECK(strcmp(first, prefix) == 0);
    CHECK(big[0] == 0xAB && big[big_size - 1] == 0xAB);
    CHECK(arena_chunk_count(&a) >= 2);

    arena_free(&a);
}

static void test_reset_reuses_chunks(void) {
    Arena a;
    CHECK(arena_init(&a, 256));

    for (int i = 0; i < 200; i++) {
        void *p = arena_alloc(&a, 32, alignof(max_align_t));
        CHECK(p != NULL);
        memset(p, i & 0xFF, 32);
    }

    size_t peak_chunks = arena_chunk_count(&a);
    CHECK(peak_chunks > 1);

    /* Subsequent frames using the same or smaller budget must not add chunks */
    for (int frame = 0; frame < 5; frame++) {
        arena_reset(&a);
        for (int i = 0; i < 200; i++) {
            uint8_t *p = arena_alloc(&a, 32, alignof(max_align_t));
            CHECK(p != NULL);
            memset(p, (frame + i) & 0xFF, 32);
        }
        CHECK(arena_chunk_count(&a) == peak_chunks);
    }

    arena_free(&a);
}

static void test_invalid_alignments(void) {
    Arena a;
    CHECK(arena_init(&a, 256));

    /* Non-power-of-two alignments must be rejected */
    CHECK(arena_alloc(&a, 16, 3) == NULL);
    CHECK(arena_alloc(&a, 16, 6) == NULL);

    /* Alignments exceeding chunk payload guarantee (alignof(max_align_t)) must be rejected */
    size_t over_align = alignof(max_align_t) * 2u;
    CHECK(arena_alloc(&a, 16, over_align) == NULL);
    CHECK(arena_alloc(&a, 16, over_align * 2u) == NULL);

    /* Valid alignments still succeed without creating extra chunks */
    CHECK(arena_alloc(&a, 16, 0) != NULL);
    CHECK(arena_alloc(&a, 16, alignof(max_align_t)) != NULL);
    CHECK(arena_chunk_count(&a) == 1);

    arena_free(&a);
}

int main(void) {
    test_init_and_zero_alloc();
    test_growth_and_pointer_stability();
    test_alignment_and_data_integrity();
    test_oversized_single_alloc();
    test_reset_reuses_chunks();
    test_invalid_alignments();
    printf("test_arena: all tests passed\n");
    return 0;
}
