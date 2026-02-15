/*
 * cac_sampler.c — Character frequency sampling
 *
 * Hoeffding's inequality: P(|f_sample - f_true| > ε) ≤ 2·exp(-2nε²)
 * Solve for n: n ≥ ln(2/δ) / (2ε²)
 */
#include "cac_sampler.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

void cac_sampler_init(cac_sampler_t *s) {
  memset(s->freq, 0, sizeof(s->freq));
  s->total = 0;
}

void cac_sampler_feed(cac_sampler_t *s, const uint8_t *data, size_t len) {
  for (size_t i = 0; i < len; i++) {
    s->freq[data[i]]++;
  }
  s->total += len;
}

/* Helper: compare uint64_t descending (for qsort) */
static int cmp_u64_desc(const void *a, const void *b) {
  uint64_t va = *(const uint64_t *)a;
  uint64_t vb = *(const uint64_t *)b;
  if (va > vb)
    return -1;
  if (va < vb)
    return 1;
  return 0;
}

double cac_sampler_coverage(const cac_sampler_t *s, int k) {
  if (s->total == 0 || k <= 0)
    return 0.0;
  if (k >= 256)
    return 1.0;

  /* Copy and sort frequencies descending */
  uint64_t sorted[256];
  memcpy(sorted, s->freq, sizeof(sorted));
  qsort(sorted, 256, sizeof(uint64_t), cmp_u64_desc);

  /* Sum top-k */
  uint64_t top_sum = 0;
  for (int i = 0; i < k; i++) {
    top_sum += sorted[i];
  }

  return (double)top_sum / (double)s->total;
}

size_t cac_sampler_min_sample_size(double epsilon, double delta) {
  /*
   * From Hoeffding: n ≥ ln(2/δ) / (2ε²)
   */
  if (epsilon <= 0.0 || delta <= 0.0)
    return 0;
  return (size_t)ceil(log(2.0 / delta) / (2.0 * epsilon * epsilon));
}

int cac_sampler_select_k(const cac_sampler_t *s, double target) {
  if (s->total == 0)
    return 64; /* no data, use sane default */

  if (target <= 0.0)
    target = 0.95;
  if (target > 1.0)
    target = 1.0;

  /* Sort frequencies descending */
  uint64_t sorted[256];
  memcpy(sorted, s->freq, sizeof(sorted));
  qsort(sorted, 256, sizeof(uint64_t), cmp_u64_desc);

  /* Sweep k from 1..128, find smallest k where coverage ≥ target */
  uint64_t cumsum = 0;
  double total = (double)s->total;
  int best_k = 128; /* fallback */

  for (int k = 0; k < 128 && k < 256; k++) {
    cumsum += sorted[k];
    if ((double)cumsum / total >= target) {
      best_k = k + 1; /* k is 0-indexed, alphabet size = k+1 */
      break;
    }
  }

  /* Clamp to [16, 128] — too small wastes accuracy, too big wastes memory */
  if (best_k < 16)
    best_k = 16;
  if (best_k > 128)
    best_k = 128;

  return best_k;
}
