/*
 * cac_arena.h — Bump allocator for bulk AC state allocation
 *
 * Avoids per-state malloc overhead. Allocates a single large block
 * and hands out aligned chunks via pointer bumping.
 */
#ifndef CAC_ARENA_H
#define CAC_ARENA_H

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

typedef struct {
    uint8_t *base;
    size_t   offset;
    size_t   capacity;
} cac_arena_t;

/* Initialize arena with given capacity (bytes). Returns false on OOM. */
bool cac_arena_init(cac_arena_t *a, size_t capacity);

/* Allocate `size` bytes, aligned to `align`. Returns NULL if exhausted. */
void *cac_arena_alloc(cac_arena_t *a, size_t size, size_t align);

/* Reset arena (keeps allocation, rewinds offset). */
void cac_arena_reset(cac_arena_t *a);

/* Free entire arena. */
void cac_arena_destroy(cac_arena_t *a);

/* Bytes currently used. */
static inline size_t cac_arena_used(const cac_arena_t *a) {
    return a->offset;
}

#endif /* CAC_ARENA_H */
