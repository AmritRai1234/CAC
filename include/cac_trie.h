/*
 * cac_trie.h — Compressed Aho-Corasick trie / DFA
 *
 * Each state has (k+1) transitions instead of 256.
 * DFA is fully completed: every state×symbol pair has a direct
 * target, eliminating failure-link chasing at search time.
 *
 * State size with k=64:
 *   65×4 + 4 + 4 + 2 + 2 = 272 bytes  (vs 1024 bytes standard)
 *   Compression ratio ≈ 3.8×
 */
#ifndef CAC_TRIE_H
#define CAC_TRIE_H

#include "cac_alphabet.h"
#include "cac_arena.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Maximum patterns and state limits */
#define CAC_MAX_PATTERNS (1 << 20) /* 1M patterns max */
#define CAC_INITIAL_STATES 4096

/*
 * A single AC state with compressed transitions.
 * go[i] for i in [0..k-1] = hot character transitions
 * go[k] = "other" bucket transition
 */
typedef struct {
  int32_t *go;         /* transitions array, length = k+1              */
  int32_t fail;        /* failure link (used during build, not search) */
  int32_t output;      /* index into match list, or -1                 */
  int32_t output_link; /* linked list of outputs via failure chain     */
  uint16_t depth;      /* depth in trie (= prefix length)             */
} cac_state_t;

/* Stored pattern info */
typedef struct {
  char *text; /* pattern string (owned copy) */
  int len;    /* length of pattern           */
  int id;     /* user-provided pattern ID    */
} cac_pattern_t;

/* The compressed trie / DFA */
typedef struct {
  cac_state_t *states; /* array of states                  */
  int n_states;        /* number of states allocated       */
  int cap_states;      /* capacity of states array         */
  int width;           /* k+1, transitions per state       */

  cac_pattern_t *patterns; /* pattern array                    */
  int n_patterns;          /* number of patterns               */
  int cap_patterns;        /* capacity of patterns array       */

  const cac_alphabet_t *alphabet; /* reference to alphabet (not owned)*/
  cac_arena_t arena;              /* arena for transition arrays      */
  bool compiled;                  /* true after cac_trie_build()      */

  /* ── Packed (succinct) transition storage ─────────────────── */
  void *packed_go;          /* flat transition array: uint8/16/32    */
  int32_t *output_arr;      /* flat output[state] array              */
  int32_t *output_link_arr; /* flat output_link[state] array         */
  int pack_bits;            /* 8, 16, or 32 — width of packed IDs   */
  bool packed;              /* true after packing                    */
} cac_trie_t;

/* Initialize trie with given alphabet. */
bool cac_trie_init(cac_trie_t *t, const cac_alphabet_t *alphabet);

/* Add a pattern. Must be called before cac_trie_build(). */
bool cac_trie_add_pattern(cac_trie_t *t, const char *pattern, int len, int id);

/*
 * Build the automaton:
 *  1. Compute failure links via BFS
 *  2. Complete DFA: fill every go[] slot so search has no branches
 *  3. Propagate output links
 */
bool cac_trie_build(cac_trie_t *t);

/* Query functions */
int cac_trie_state_count(const cac_trie_t *t);
size_t cac_trie_memory_usage(const cac_trie_t *t);

/* Cleanup */
void cac_trie_destroy(cac_trie_t *t);

#endif /* CAC_TRIE_H */
