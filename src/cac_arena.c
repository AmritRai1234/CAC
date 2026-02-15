/*
 * cac_arena.c — Bump allocator implementation
 */
#include "cac_arena.h"
#include <stdlib.h>
#include <string.h>

bool cac_arena_init(cac_arena_t *a, size_t capacity) {
  a->base = (uint8_t *)malloc(capacity);
  if (!a->base)
    return false;
  a->offset = 0;
  a->capacity = capacity;
  return true;
}

void *cac_arena_alloc(cac_arena_t *a, size_t size, size_t align) {
  /* Align offset up */
  size_t mask = align - 1;
  size_t aligned = (a->offset + mask) & ~mask;

  if (aligned + size > a->capacity) {
    /* Grow: double or fit */
    size_t new_cap = a->capacity * 2;
    if (new_cap < aligned + size)
      new_cap = aligned + size + a->capacity;
    uint8_t *new_base = (uint8_t *)realloc(a->base, new_cap);
    if (!new_base)
      return NULL;
    a->base = new_base;
    a->capacity = new_cap;
  }

  void *ptr = a->base + aligned;
  a->offset = aligned + size;
  memset(ptr, 0, size);
  return ptr;
}

void cac_arena_reset(cac_arena_t *a) { a->offset = 0; }

void cac_arena_destroy(cac_arena_t *a) {
  free(a->base);
  a->base = NULL;
  a->offset = 0;
  a->capacity = 0;
}
