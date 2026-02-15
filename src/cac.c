/*
 * cac.c — Top-level Compressed Aho-Corasick API
 *
 * Ties together: sampler → alphabet → trie/DFA → search → monitor
 *
 * E[Throughput] = T_learning × P(learning) + T_optimized × P(optimized)
 *   P(learning) ≈ 0.001, P(optimized) ≈ 0.999
 */
#include "cac.h"
#include "cac_alphabet.h"
#include "cac_monitor.h"
#include "cac_sampler.h"
#include "cac_search.h"
#include "cac_trie.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CAC_DEFAULT_K 64
#define CAC_DEFAULT_THRESHOLD 0.15

/* ── Internal struct (opaque to callers) ──────────────────────── */
struct cac {
  /* Stored patterns (survive re-optimization) */
  char **pat_texts;
  int *pat_lens;
  int *pat_ids;
  int n_pats;
  int cap_pats;

  /* Built components */
  cac_sampler_t sampler;
  cac_alphabet_t alphabet;
  cac_trie_t trie;
  cac_monitor_t monitor;

  bool compiled;
};

/* ── Build phase ─────────────────────────────────────────────── */

cac_t *cac_create(void) {
  cac_t *cac = (cac_t *)calloc(1, sizeof(cac_t));
  if (!cac)
    return NULL;

  cac->cap_pats = 256;
  cac->pat_texts = (char **)malloc(sizeof(char *) * (size_t)cac->cap_pats);
  cac->pat_lens = (int *)malloc(sizeof(int) * (size_t)cac->cap_pats);
  cac->pat_ids = (int *)malloc(sizeof(int) * (size_t)cac->cap_pats);

  if (!cac->pat_texts || !cac->pat_lens || !cac->pat_ids) {
    free(cac->pat_texts);
    free(cac->pat_lens);
    free(cac->pat_ids);
    free(cac);
    return NULL;
  }

  cac->n_pats = 0;
  cac->compiled = false;
  return cac;
}

bool cac_add_pattern(cac_t *cac, const char *pattern, int len, int id) {
  if (cac->compiled)
    return false;
  if (len <= 0)
    return false;

  /* Grow pattern storage if needed */
  if (cac->n_pats >= cac->cap_pats) {
    int new_cap = cac->cap_pats * 2;
    char **new_texts =
        (char **)realloc(cac->pat_texts, sizeof(char *) * (size_t)new_cap);
    int *new_lens =
        (int *)realloc(cac->pat_lens, sizeof(int) * (size_t)new_cap);
    int *new_ids = (int *)realloc(cac->pat_ids, sizeof(int) * (size_t)new_cap);
    if (!new_texts || !new_lens || !new_ids)
      return false;
    cac->pat_texts = new_texts;
    cac->pat_lens = new_lens;
    cac->pat_ids = new_ids;
    cac->cap_pats = new_cap;
  }

  /* Copy pattern string */
  char *copy = (char *)malloc((size_t)len + 1);
  if (!copy)
    return false;
  memcpy(copy, pattern, (size_t)len);
  copy[len] = '\0';

  int idx = cac->n_pats++;
  cac->pat_texts[idx] = copy;
  cac->pat_lens[idx] = len;
  cac->pat_ids[idx] = id;
  return true;
}

/*
 * Internal: build the trie from stored patterns using current alphabet.
 */
static bool build_trie(cac_t *cac) {
  if (!cac_trie_init(&cac->trie, &cac->alphabet))
    return false;

  for (int i = 0; i < cac->n_pats; i++) {
    if (!cac_trie_add_pattern(&cac->trie, cac->pat_texts[i], cac->pat_lens[i],
                              cac->pat_ids[i]))
      return false;
  }

  return cac_trie_build(&cac->trie);
}

bool cac_compile(cac_t *cac, const char *sample_data, size_t sample_len,
                 int k) {
  if (cac->compiled)
    return false;
  if (cac->n_pats == 0)
    return false;

  /* Step 1: Sample character frequencies */
  cac_sampler_init(&cac->sampler);

  if (sample_data && sample_len > 0) {
    cac_sampler_feed(&cac->sampler, (const uint8_t *)sample_data, sample_len);
  } else {
    /*
     * Fallback: sample from the patterns themselves.
     * This gives a reasonable alphabet for pattern-heavy content.
     */
    for (int i = 0; i < cac->n_pats; i++) {
      cac_sampler_feed(&cac->sampler, (const uint8_t *)cac->pat_texts[i],
                       (size_t)cac->pat_lens[i]);
    }
  }

  /* Step 2: Select k (adaptive or user-specified) */
  if (k <= 0) {
    k = cac_sampler_select_k(&cac->sampler, 0.95);
  }

  /* Step 3: Build compressed alphabet */
  cac_alphabet_build(&cac->alphabet, &cac->sampler, k);

  /* Step 4: Build trie and complete DFA */
  if (!build_trie(cac))
    return false;

  /* Step 5: Initialize monitor */
  cac_monitor_init(&cac->monitor, CAC_DEFAULT_THRESHOLD);
  cac_monitor_set_baseline(&cac->monitor, 1.0 - cac->alphabet.coverage);

  cac->compiled = true;
  return true;
}

/* ── Search phase ─────────────────────────────────────────────── */

int cac_search(cac_t *cac, const char *data, size_t len, cac_match_fn callback,
               void *ctx) {
  if (!cac->compiled)
    return 0;

  return cac_search_callback(&cac->trie, &cac->alphabet, (const uint8_t *)data,
                             len, 0, callback, ctx, &cac->monitor);
}

int cac_search_collect(cac_t *cac, const char *data, size_t len,
                       cac_match_t *out, int max_matches) {
  if (!cac->compiled)
    return 0;

  return cac_search_line(&cac->trie, &cac->alphabet, (const uint8_t *)data, len,
                         out, max_matches, &cac->monitor);
}

/* ── Statistics ───────────────────────────────────────────────── */

double cac_coverage(const cac_t *cac) { return cac->alphabet.coverage; }
double cac_miss_rate(const cac_t *cac) {
  return cac_monitor_miss_rate(&cac->monitor);
}
size_t cac_memory_usage(const cac_t *cac) {
  return cac_trie_memory_usage(&cac->trie);
}
int cac_state_count(const cac_t *cac) {
  return cac_trie_state_count(&cac->trie);
}
int cac_alphabet_size(const cac_t *cac) { return (int)cac->alphabet.k; }

bool cac_needs_reoptimize(const cac_t *cac) {
  return cac_monitor_should_reoptimize(&cac->monitor);
}

/* ── Re-optimization ─────────────────────────────────────────── */

bool cac_reoptimize(cac_t *cac, const char *new_sample, size_t len, int new_k) {
  if (!cac->compiled)
    return false;
  if (new_k <= 0)
    new_k = (int)cac->alphabet.k;

  /* Destroy old trie (patterns are stored separately) */
  cac_trie_destroy(&cac->trie);

  /* Re-sample */
  cac_sampler_init(&cac->sampler);
  cac_sampler_feed(&cac->sampler, (const uint8_t *)new_sample, len);

  /* Rebuild alphabet */
  cac_alphabet_build(&cac->alphabet, &cac->sampler, new_k);

  /* Rebuild trie */
  if (!build_trie(cac))
    return false;

  /* Reset monitor */
  cac_monitor_reset(&cac->monitor);
  cac_monitor_set_baseline(&cac->monitor, 1.0 - cac->alphabet.coverage);

  return true;
}

/* ── Cleanup ─────────────────────────────────────────────────── */

void cac_destroy(cac_t *cac) {
  if (!cac)
    return;

  if (cac->compiled)
    cac_trie_destroy(&cac->trie);

  for (int i = 0; i < cac->n_pats; i++)
    free(cac->pat_texts[i]);

  free(cac->pat_texts);
  free(cac->pat_lens);
  free(cac->pat_ids);
  free(cac);
}
