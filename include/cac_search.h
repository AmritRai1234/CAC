/*
 * cac_search.h — Compressed DFA search
 *
 * Core search loop:
 *   state = 0;
 *   for each byte b in input:
 *       ci = alphabet->map[b];       // 1 table lookup
 *       state = states[state].go[ci]; // 1 array index
 *       if states[state].output >= 0: report_match()
 *
 * Every transition is O(1) — no failure-link chasing.
 */
#ifndef CAC_SEARCH_H
#define CAC_SEARCH_H

#include "cac_alphabet.h"
#include "cac_monitor.h"
#include "cac_trie.h"
#include <stddef.h>

/* Match result */
typedef struct {
  int pattern_id; /* user-provided pattern ID                 */
  int offset;     /* byte offset in input where match ends    */
  int length;     /* length of the matched pattern            */
} cac_match_t;

/* Match callback: called for each match found */
typedef void (*cac_match_fn)(int line_idx, int offset, int pattern_id,
                             int pattern_len, void *ctx);

/*
 * Search a single line/buffer.
 * Returns the number of matches found.
 * If matches_out is non-NULL, fills up to max_matches entries.
 * If monitor is non-NULL, records hit/miss statistics.
 */
int cac_search_line(const cac_trie_t *trie, const cac_alphabet_t *alphabet,
                    const uint8_t *data, size_t len, cac_match_t *matches_out,
                    int max_matches, cac_monitor_t *monitor);

/*
 * Search with callback (no buffer needed).
 * line_idx is passed through to the callback for context.
 */
int cac_search_callback(const cac_trie_t *trie, const cac_alphabet_t *alphabet,
                        const uint8_t *data, size_t len, int line_idx,
                        cac_match_fn callback, void *ctx,
                        cac_monitor_t *monitor);

#endif /* CAC_SEARCH_H */
