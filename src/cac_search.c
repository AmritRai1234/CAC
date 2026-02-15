/*
 * cac_search.c — Compressed DFA search (bit-packed transitions)
 *
 * After DFA build, transitions are packed into a flat array using
 * the narrowest integer type (uint8/16/32).  The search dispatches
 * to the matching typed inner loop for maximum throughput.
 *
 * Hot loop per byte (3 operations):
 *   ci    = map[byte]                          — 1 LUT lookup
 *   state = packed_go[state * width + ci]      — 1 flat index
 *   check output                               — 1 comparison
 */
#include "cac_search.h"
#include <string.h>

/* ── Output collection (shared by all variants) ─────────────── */

static inline int collect_outputs_packed(const cac_trie_t *trie, int state,
                                         int byte_pos, cac_match_t *matches_out,
                                         int max_matches, int match_count) {
  const int32_t *output = trie->output_arr;
  const int32_t *output_link = trie->output_link_arr;
  int s = state;

  while (s > 0) {
    if (output[s] >= 0) {
      int pidx = output[s];
      if (matches_out && match_count < max_matches) {
        matches_out[match_count].pattern_id = trie->patterns[pidx].id;
        matches_out[match_count].length = trie->patterns[pidx].len;
        matches_out[match_count].offset = byte_pos;
      }
      match_count++;
    }
    s = output_link[s];
  }

  return match_count;
}

/* ── Typed search loops (one per pack width) ───────────────── */

/*
 * Macro to generate a typed search function.
 * TYPE = uint8_t / uint16_t / uint32_t
 */
#define DEFINE_SEARCH_LINE(SUFFIX, TYPE)                                       \
  static int search_line_##SUFFIX(                                             \
      const cac_trie_t *trie, const cac_alphabet_t *alphabet,                  \
      const uint8_t *data, size_t len, cac_match_t *matches_out,               \
      int max_matches, cac_monitor_t *monitor) {                               \
    const TYPE *go = (const TYPE *)trie->packed_go;                            \
    const int32_t *output = trie->output_arr;                                  \
    const int32_t *output_link = trie->output_link_arr;                        \
    const uint8_t *map = alphabet->map;                                        \
    const int w = trie->width;                                                 \
    const uint8_t k = alphabet->k;                                             \
    int state = 0;                                                             \
    int match_count = 0;                                                       \
                                                                               \
    for (size_t i = 0; i < len; i++) {                                         \
      uint8_t ci = map[data[i]];                                               \
      if (monitor)                                                             \
        cac_monitor_record(monitor, ci, k);                                    \
      state = (int)go[state * w + ci];                                         \
      if (output[state] >= 0 || output_link[state] >= 0) {                     \
        match_count = collect_outputs_packed(trie, state, (int)i, matches_out, \
                                             max_matches, match_count);        \
      }                                                                        \
    }                                                                          \
    return match_count;                                                        \
  }

DEFINE_SEARCH_LINE(u8, uint8_t)
DEFINE_SEARCH_LINE(u16, uint16_t)
DEFINE_SEARCH_LINE(u32, uint32_t)

#define DEFINE_SEARCH_CALLBACK(SUFFIX, TYPE)                                   \
  static int search_callback_##SUFFIX(                                         \
      const cac_trie_t *trie, const cac_alphabet_t *alphabet,                  \
      const uint8_t *data, size_t len, int line_idx, cac_match_fn callback,    \
      void *ctx, cac_monitor_t *monitor) {                                     \
    const TYPE *go = (const TYPE *)trie->packed_go;                            \
    const int32_t *output = trie->output_arr;                                  \
    const int32_t *output_link = trie->output_link_arr;                        \
    const uint8_t *map = alphabet->map;                                        \
    const int w = trie->width;                                                 \
    const uint8_t k = alphabet->k;                                             \
    int state = 0;                                                             \
    int match_count = 0;                                                       \
                                                                               \
    for (size_t i = 0; i < len; i++) {                                         \
      uint8_t ci = map[data[i]];                                               \
      if (monitor)                                                             \
        cac_monitor_record(monitor, ci, k);                                    \
      state = (int)go[state * w + ci];                                         \
      if (output[state] >= 0 || output_link[state] >= 0) {                     \
        int s = state;                                                         \
        while (s > 0) {                                                        \
          if (output[s] >= 0) {                                                \
            int pidx = output[s];                                              \
            if (callback)                                                      \
              callback(line_idx, (int)i, trie->patterns[pidx].id,              \
                       trie->patterns[pidx].len, ctx);                         \
            match_count++;                                                     \
          }                                                                    \
          s = output_link[s];                                                  \
        }                                                                      \
      }                                                                        \
    }                                                                          \
    return match_count;                                                        \
  }

DEFINE_SEARCH_CALLBACK(u8, uint8_t)
DEFINE_SEARCH_CALLBACK(u16, uint16_t)
DEFINE_SEARCH_CALLBACK(u32, uint32_t)

/* ── Public dispatch ──────────────────────────────────────────── */

int cac_search_line(const cac_trie_t *trie, const cac_alphabet_t *alphabet,
                    const uint8_t *data, size_t len, cac_match_t *matches_out,
                    int max_matches, cac_monitor_t *monitor) {
  switch (trie->pack_bits) {
  case 8:
    return search_line_u8(trie, alphabet, data, len, matches_out, max_matches,
                          monitor);
  case 16:
    return search_line_u16(trie, alphabet, data, len, matches_out, max_matches,
                           monitor);
  default:
    return search_line_u32(trie, alphabet, data, len, matches_out, max_matches,
                           monitor);
  }
}

int cac_search_callback(const cac_trie_t *trie, const cac_alphabet_t *alphabet,
                        const uint8_t *data, size_t len, int line_idx,
                        cac_match_fn callback, void *ctx,
                        cac_monitor_t *monitor) {
  switch (trie->pack_bits) {
  case 8:
    return search_callback_u8(trie, alphabet, data, len, line_idx, callback,
                              ctx, monitor);
  case 16:
    return search_callback_u16(trie, alphabet, data, len, line_idx, callback,
                               ctx, monitor);
  default:
    return search_callback_u32(trie, alphabet, data, len, line_idx, callback,
                               ctx, monitor);
  }
}
