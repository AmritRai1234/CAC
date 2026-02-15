/*
 * cac.h — Compressed Aho-Corasick: Top-level public API
 *
 * Adaptive, alphabet-compressed multi-pattern matching.
 * Samples input to find the top-k "hot" characters, builds the
 * automaton over a compressed alphabet, achieving ~4-6× memory
 * reduction and better cache performance.
 *
 * Usage:
 *   cac_t *ac = cac_create();
 *   cac_add_pattern(ac, "secret", 6, 0);
 *   cac_add_pattern(ac, "password", 8, 1);
 *   cac_compile(ac, sample_data, sample_len, 64);
 *
 *   cac_search(ac, line, line_len, my_callback, my_ctx);
 *
 *   printf("coverage=%.2f%% miss_rate=%.2f%% memory=%zu bytes\n",
 *          cac_coverage(ac)*100, cac_miss_rate(ac)*100,
 *          cac_memory_usage(ac));
 *
 *   cac_destroy(ac);
 */
#ifndef CAC_H
#define CAC_H

#include "cac_search.h"
#include <stdbool.h>
#include <stddef.h>

/* Opaque handle (defined in cac.c) */
typedef struct cac cac_t;

/*
 * ── Build phase ──────────────────────────────────────────────
 */

/* Create a new CAC instance. Returns NULL on OOM. */
cac_t *cac_create(void);

/* Add a pattern to match. Call before cac_compile(). */
bool cac_add_pattern(cac_t *cac, const char *pattern, int len, int id);

/*
 * Compile the automaton.
 *   sample_data: representative input for character frequency sampling
 *   sample_len:  length of sample
 *   k:           alphabet size (64 recommended; 0 = auto-select)
 *
 * If sample_data is NULL, uses a uniform alphabet (fallback to top
 * characters from the patterns themselves).
 */
bool cac_compile(cac_t *cac, const char *sample_data, size_t sample_len, int k);

/*
 * ── Search phase ─────────────────────────────────────────────
 */

/* Search a buffer, report matches via callback. Returns match count. */
int cac_search(cac_t *cac, const char *data, size_t len, cac_match_fn callback,
               void *ctx);

/* Search a buffer, collect matches into array. Returns match count. */
int cac_search_collect(cac_t *cac, const char *data, size_t len,
                       cac_match_t *out, int max_matches);

/*
 * ── Statistics ───────────────────────────────────────────────
 */

double cac_coverage(const cac_t *cac);       /* alphabet coverage [0,1]    */
double cac_miss_rate(const cac_t *cac);      /* current "other" hit rate   */
size_t cac_memory_usage(const cac_t *cac);   /* total bytes for automaton  */
int cac_state_count(const cac_t *cac);       /* number of DFA states       */
int cac_alphabet_size(const cac_t *cac);     /* k value in use             */
bool cac_needs_reoptimize(const cac_t *cac); /* miss rate above threshold? */

/*
 * ── Re-optimization ─────────────────────────────────────────
 */

/* Rebuild alphabet and DFA from a new sample. Patterns are preserved. */
bool cac_reoptimize(cac_t *cac, const char *new_sample, size_t len, int new_k);

/*
 * ── Cleanup ─────────────────────────────────────────────────
 */

void cac_destroy(cac_t *cac);

#endif /* CAC_H */
