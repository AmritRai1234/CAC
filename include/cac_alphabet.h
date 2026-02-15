/*
 * cac_alphabet.h — Hot alphabet selection & byte mapping
 *
 * Selects the top-k most frequent characters from the sampled distribution,
 * builds a mapping table: byte → compressed index [0..k-1] for hot chars,
 * and index k for the "other" (cold) bucket.
 *
 * H = argmax_{H⊂C, |H|=k} Σ f(c) for c ∈ H
 * Coverage(H) = Σf(c∈H) / Σf(c∈C),  target ≥ 0.95
 */
#ifndef CAC_ALPHABET_H
#define CAC_ALPHABET_H

#include "cac_sampler.h"
#include <stdbool.h>
#include <stdint.h>

#define CAC_MAX_K 128 /* maximum compressed alphabet size */

typedef struct {
  uint8_t k;                    /* compressed alphabet size          */
  uint8_t map[256];             /* byte → compressed index [0..k]   */
                                /* k = "other" bucket               */
  uint8_t unmap[CAC_MAX_K];     /* compressed index → original byte */
  double coverage;              /* fraction of traffic covered      */
  uint64_t hot_freq[CAC_MAX_K]; /* frequency of each hot char       */
} cac_alphabet_t;

/*
 * Build alphabet from sampler frequencies.
 *   k: desired number of hot characters (e.g. 64)
 * All non-hot bytes map to index k ("other" bucket).
 */
void cac_alphabet_build(cac_alphabet_t *alpha, const cac_sampler_t *s, int k);

/* Map a byte to its compressed index. Hot path — keep inline. */
static inline uint8_t cac_alphabet_map(const cac_alphabet_t *a, uint8_t byte) {
  return a->map[byte];
}

/* Check if a byte is in the hot set. */
static inline bool cac_alphabet_is_hot(const cac_alphabet_t *a, uint8_t byte) {
  return a->map[byte] < a->k;
}

/* Number of transition slots per state: k + 1 (including "other"). */
static inline int cac_alphabet_width(const cac_alphabet_t *a) {
  return (int)a->k + 1;
}

#endif /* CAC_ALPHABET_H */
