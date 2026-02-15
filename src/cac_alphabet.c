/*
 * cac_alphabet.c — Hot alphabet selection
 *
 * H = argmax_{H⊂C, |H|=k} Σ f(c) for c ∈ H
 * = top-k characters by frequency
 */
#include "cac_alphabet.h"
#include <stdlib.h>
#include <string.h>

/* Frequency + original byte index, for sorting */
typedef struct {
  uint64_t freq;
  uint8_t byte;
} freq_entry_t;

static int cmp_freq_desc(const void *a, const void *b) {
  const freq_entry_t *fa = (const freq_entry_t *)a;
  const freq_entry_t *fb = (const freq_entry_t *)b;
  if (fa->freq > fb->freq)
    return -1;
  if (fa->freq < fb->freq)
    return 1;
  /* Tie-break by byte value for determinism */
  return (int)fa->byte - (int)fb->byte;
}

void cac_alphabet_build(cac_alphabet_t *alpha, const cac_sampler_t *s, int k) {
  if (k <= 0)
    k = 1;
  if (k > CAC_MAX_K)
    k = CAC_MAX_K;

  alpha->k = (uint8_t)k;

  /* Build sorted frequency table */
  freq_entry_t entries[256];
  for (int i = 0; i < 256; i++) {
    entries[i].freq = s->freq[i];
    entries[i].byte = (uint8_t)i;
  }
  qsort(entries, 256, sizeof(freq_entry_t), cmp_freq_desc);

  /* Initialize all mappings to "other" bucket (index k) */
  memset(alpha->map, k, sizeof(alpha->map));
  memset(alpha->unmap, 0, sizeof(alpha->unmap));
  memset(alpha->hot_freq, 0, sizeof(alpha->hot_freq));

  /* Assign top-k to compressed indices [0..k-1] */
  uint64_t hot_sum = 0;
  for (int i = 0; i < k && i < 256; i++) {
    uint8_t byte_val = entries[i].byte;
    alpha->map[byte_val] = (uint8_t)i;
    alpha->unmap[i] = byte_val;
    alpha->hot_freq[i] = entries[i].freq;
    hot_sum += entries[i].freq;
  }

  /* Compute coverage */
  alpha->coverage = (s->total > 0) ? (double)hot_sum / (double)s->total : 0.0;
}
