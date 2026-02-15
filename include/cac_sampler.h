/*
 * cac_sampler.h — Character frequency sampling
 *
 * Counts byte frequencies in a sample of input data.
 * Uses Hoeffding's inequality for confidence bounds:
 *   n ≥ ln(2/δ) / (2ε²)
 *   For ε=0.01, δ=0.05 → n ≥ 18,445 characters
 */
#ifndef CAC_SAMPLER_H
#define CAC_SAMPLER_H

#include <stddef.h>
#include <stdint.h>

typedef struct {
  uint64_t freq[256]; /* frequency count per byte value */
  uint64_t total;     /* total bytes sampled            */
} cac_sampler_t;

/* Initialize sampler (zeroes all counters). */
void cac_sampler_init(cac_sampler_t *s);

/* Feed raw bytes into the sampler. */
void cac_sampler_feed(cac_sampler_t *s, const uint8_t *data, size_t len);

/*
 * Compute coverage: what fraction of total bytes are covered
 * by the top-k most frequent characters.
 * Returns value in [0.0, 1.0].
 */
double cac_sampler_coverage(const cac_sampler_t *s, int k);

/*
 * Minimum sample size for given confidence.
 *   epsilon: error tolerance (e.g. 0.01)
 *   delta:   failure probability (e.g. 0.05 for 95% confidence)
 */
size_t cac_sampler_min_sample_size(double epsilon, double delta);

/*
 * Adaptive k selection: find smallest k where coverage ≥ target.
 *   target: desired coverage (e.g. 0.95 for 95%)
 *   Returns k ∈ [16, 128].
 */
int cac_sampler_select_k(const cac_sampler_t *s, double target);

#endif /* CAC_SAMPLER_H */
