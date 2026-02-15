/*
 * cac_trie.c — Compressed Aho-Corasick trie / DFA construction
 *
 * Build steps:
 *  1. Insert patterns into trie (using compressed alphabet indices)
 *  2. BFS to compute failure links
 *  3. DFA completion: for each state s and each compressed index c,
 *     if go[s][c] is unset, set go[s][c] = go[fail[s]][c]
 *     (BFS order guarantees fail[s] is already completed)
 *  4. Propagate output links through failure chain
 *  5. Bit-pack transitions into narrowest integer type:
 *        n_states ≤ 255   → uint8_t  (1 byte/transition)
 *        n_states ≤ 65535 → uint16_t (2 bytes/transition)
 *        otherwise        → uint32_t (4 bytes/transition)
 */
#include "cac_trie.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ── Internal helpers ─────────────────────────────────────────── */

static bool ensure_state_capacity(cac_trie_t *t, int needed) {
  if (needed <= t->cap_states)
    return true;

  int new_cap = t->cap_states * 2;
  if (new_cap < needed)
    new_cap = needed;

  cac_state_t *new_states =
      (cac_state_t *)realloc(t->states, (size_t)new_cap * sizeof(cac_state_t));
  if (!new_states)
    return false;

  t->states = new_states;
  t->cap_states = new_cap;
  return true;
}

static int alloc_state(cac_trie_t *t) {
  if (!ensure_state_capacity(t, t->n_states + 1))
    return -1;

  int sid = t->n_states++;
  cac_state_t *s = &t->states[sid];

  /* Allocate transition array individually (not arena — realloc
   * would invalidate existing go[] pointers) */
  s->go = (int32_t *)malloc((size_t)t->width * sizeof(int32_t));
  if (!s->go)
    return -1;

  /* Initialize: -1 = no transition */
  for (int i = 0; i < t->width; i++)
    s->go[i] = -1;

  s->fail = 0;
  s->output = -1;
  s->output_link = -1;
  s->depth = 0;

  return sid;
}

static bool ensure_pattern_capacity(cac_trie_t *t) {
  if (t->n_patterns < t->cap_patterns)
    return true;

  int new_cap = t->cap_patterns * 2;
  if (new_cap == 0)
    new_cap = 256;

  cac_pattern_t *new_pats = (cac_pattern_t *)realloc(
      t->patterns, (size_t)new_cap * sizeof(cac_pattern_t));
  if (!new_pats)
    return false;

  t->patterns = new_pats;
  t->cap_patterns = new_cap;
  return true;
}

/* ── Public API ───────────────────────────────────────────────── */

bool cac_trie_init(cac_trie_t *t, const cac_alphabet_t *alphabet) {
  memset(t, 0, sizeof(*t));

  t->alphabet = alphabet;
  t->width = cac_alphabet_width(alphabet);

  /* Initialize arena: estimate ~64KB initial, will grow */
  if (!cac_arena_init(&t->arena, 64 * 1024))
    return false;

  /* Pre-allocate state array */
  t->cap_states = CAC_INITIAL_STATES;
  t->states =
      (cac_state_t *)malloc((size_t)t->cap_states * sizeof(cac_state_t));
  if (!t->states) {
    cac_arena_destroy(&t->arena);
    return false;
  }

  /* Pattern array */
  t->cap_patterns = 256;
  t->patterns =
      (cac_pattern_t *)malloc((size_t)t->cap_patterns * sizeof(cac_pattern_t));
  if (!t->patterns) {
    free(t->states);
    cac_arena_destroy(&t->arena);
    return false;
  }
  t->n_patterns = 0;

  /* Create root state (index 0) */
  t->n_states = 0;
  if (alloc_state(t) != 0) {
    free(t->states);
    free(t->patterns);
    cac_arena_destroy(&t->arena);
    return false;
  }

  t->compiled = false;
  return true;
}

bool cac_trie_add_pattern(cac_trie_t *t, const char *pattern, int len, int id) {
  if (t->compiled)
    return false; /* can't add after build */
  if (len <= 0)
    return false;

  /* Store pattern */
  if (!ensure_pattern_capacity(t))
    return false;

  int pidx = t->n_patterns;
  t->patterns[pidx].text = (char *)malloc((size_t)len + 1);
  if (!t->patterns[pidx].text)
    return false;
  memcpy(t->patterns[pidx].text, pattern, (size_t)len);
  t->patterns[pidx].text[len] = '\0';
  t->patterns[pidx].len = len;
  t->patterns[pidx].id = id;
  t->n_patterns++;

  /* Insert into trie using compressed alphabet indices */
  int cur = 0; /* root */
  for (int i = 0; i < len; i++) {
    uint8_t ci = cac_alphabet_map(t->alphabet, (uint8_t)pattern[i]);
    if (t->states[cur].go[ci] < 0) {
      int ns = alloc_state(t);
      if (ns < 0)
        return false;
      t->states[ns].depth = (uint16_t)(i + 1);
      t->states[cur].go[ci] = ns;
    }
    cur = t->states[cur].go[ci];
  }

  /* Mark output — store pattern index */
  t->states[cur].output = pidx;
  return true;
}

/*
 * Pack transitions from per-state int32_t go[] pointers into a single
 * flat array using the narrowest integer type that fits n_states.
 * After packing, the original go[] arrays are freed.
 */
static bool pack_transitions(cac_trie_t *t) {
  int n = t->n_states;
  int w = t->width;

  /* Choose pack width */
  int bits;
  if (n <= 255)
    bits = 8;
  else if (n <= 65535)
    bits = 16;
  else
    bits = 32;

  t->pack_bits = bits;

  /* Allocate flat transition array */
  size_t bytes_per_id = (size_t)bits / 8;
  size_t total_bytes = (size_t)n * (size_t)w * bytes_per_id;
  void *packed = malloc(total_bytes);
  if (!packed)
    return false;

  /* Allocate flat output arrays */
  int32_t *out = (int32_t *)malloc((size_t)n * sizeof(int32_t));
  int32_t *out_link = (int32_t *)malloc((size_t)n * sizeof(int32_t));
  if (!out || !out_link) {
    free(packed);
    free(out);
    free(out_link);
    return false;
  }

  /* Pack transitions + flatten output */
  for (int s = 0; s < n; s++) {
    out[s] = t->states[s].output;
    out_link[s] = t->states[s].output_link;

    const int32_t *go = t->states[s].go;
    if (bits == 8) {
      uint8_t *dst = (uint8_t *)packed + s * w;
      for (int c = 0; c < w; c++)
        dst[c] = (uint8_t)go[c];
    } else if (bits == 16) {
      uint16_t *dst = (uint16_t *)packed + s * w;
      for (int c = 0; c < w; c++)
        dst[c] = (uint16_t)go[c];
    } else {
      uint32_t *dst = (uint32_t *)packed + s * w;
      for (int c = 0; c < w; c++)
        dst[c] = (uint32_t)go[c];
    }
  }

  /* Free original per-state go[] arrays */
  for (int s = 0; s < n; s++)
    free(t->states[s].go);

  t->packed_go = packed;
  t->output_arr = out;
  t->output_link_arr = out_link;
  t->packed = true;

  return true;
}

bool cac_trie_build(cac_trie_t *t) {
  if (t->compiled)
    return true;
  if (t->n_states == 0)
    return false;

  int width = t->width;

  /*
   * BFS queue for failure link computation + DFA completion.
   * We process states in BFS order so that when we handle state s,
   * fail[s] has already been completed.
   */
  int *queue = (int *)malloc((size_t)t->n_states * sizeof(int));
  if (!queue)
    return false;
  int qhead = 0, qtail = 0;

  /* Step 1: Initialize depth-1 states (children of root) */
  for (int c = 0; c < width; c++) {
    int child = t->states[0].go[c];
    if (child > 0) {
      t->states[child].fail = 0; /* depth-1 always fails to root */
      queue[qtail++] = child;
    } else {
      /* Root self-loops on missing transitions */
      t->states[0].go[c] = 0;
    }
  }

  /* Step 2: BFS — compute failure links + complete DFA */
  while (qhead < qtail) {
    int s = queue[qhead++];

    for (int c = 0; c < width; c++) {
      int child = t->states[s].go[c];

      if (child > 0) {
        /*
         * Failure link: follow parent's failure chain until
         * we find a state with a transition on c.
         * Since we complete DFA in BFS order, fail[s] is
         * already fully resolved — so we just need one lookup.
         */
        t->states[child].fail = t->states[t->states[s].fail].go[c];

        /* Propagate output link through failure chain */
        int f = t->states[child].fail;
        t->states[child].output_link =
            (t->states[f].output >= 0) ? f : t->states[f].output_link;

        queue[qtail++] = child;

        /* Grow queue if needed */
        if (qtail >= t->n_states) {
          int *new_q =
              (int *)realloc(queue, (size_t)(t->n_states * 2) * sizeof(int));
          if (!new_q) {
            free(queue);
            return false;
          }
          queue = new_q;
        }
      } else {
        /*
         * DFA completion: no explicit transition on c from s.
         * Copy the transition from fail[s], which is already
         * completed (BFS order guarantee).
         */
        t->states[s].go[c] = t->states[t->states[s].fail].go[c];
      }
    }
  }

  free(queue);
  t->compiled = true;

  /* Step 5: Bit-pack transitions into flat arrays */
  if (!pack_transitions(t)) {
    return false;
  }

  return true;
}

int cac_trie_state_count(const cac_trie_t *t) { return t->n_states; }

size_t cac_trie_memory_usage(const cac_trie_t *t) {
  size_t patterns = 0;
  for (int i = 0; i < t->n_patterns; i++)
    patterns += (size_t)t->patterns[i].len + 1 + sizeof(cac_pattern_t);

  if (t->packed) {
    /* Packed layout: flat arrays only */
    size_t bytes_per_id = (size_t)t->pack_bits / 8;
    size_t transitions = (size_t)t->n_states * (size_t)t->width * bytes_per_id;
    size_t output_arrays =
        (size_t)t->n_states * 2 * sizeof(int32_t); /* output + output_link */
    return transitions + output_arrays + patterns;
  } else {
    /* Unpacked (during build) */
    size_t state_structs = (size_t)t->n_states * sizeof(cac_state_t);
    size_t transitions =
        (size_t)t->n_states * (size_t)t->width * sizeof(int32_t);
    return state_structs + transitions + patterns;
  }
}

void cac_trie_destroy(cac_trie_t *t) {
  /* Free pattern strings */
  for (int i = 0; i < t->n_patterns; i++)
    free(t->patterns[i].text);
  free(t->patterns);

  if (t->packed) {
    /* Packed: free flat arrays (per-state go[] already freed) */
    free(t->packed_go);
    free(t->output_arr);
    free(t->output_link_arr);
  } else {
    /* Unpacked: free each state's go[] array */
    for (int i = 0; i < t->n_states; i++)
      free(t->states[i].go);
  }
  free(t->states);
  cac_arena_destroy(&t->arena);

  memset(t, 0, sizeof(*t));
}
