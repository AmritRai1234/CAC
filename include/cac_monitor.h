/*
 * cac_monitor.h — Miss-rate monitoring & re-optimization trigger
 *
 * Tracks how often input characters fall into the "other" bucket
 * (i.e., are not in the hot alphabet).
 *
 * μ(t) = N_other(t) / N_total(t)
 * Reoptimize if: μ(t) > θ   (default θ = 0.15)
 */
#ifndef CAC_MONITOR_H
#define CAC_MONITOR_H

#include <stdbool.h>
#include <stdint.h>

typedef struct {
  uint64_t n_total; /* total transitions                   */
  uint64_t n_other; /* transitions to "other" bucket       */
  double threshold; /* θ: re-optimization trigger          */
  double baseline;  /* expected miss rate from initial sample */
} cac_monitor_t;

/* Initialize with a miss-rate threshold (e.g. 0.15). */
void cac_monitor_init(cac_monitor_t *m, double threshold);

/* Record a transition. compressed_idx == k means "other" bucket. */
static inline void cac_monitor_record(cac_monitor_t *m, uint8_t compressed_idx,
                                      uint8_t k) {
  m->n_total++;
  if (compressed_idx == k)
    m->n_other++;
}

/* Current miss rate μ(t). */
static inline double cac_monitor_miss_rate(const cac_monitor_t *m) {
  if (m->n_total == 0)
    return 0.0;
  return (double)m->n_other / (double)m->n_total;
}

/* Should we re-optimize the alphabet? */
static inline bool cac_monitor_should_reoptimize(const cac_monitor_t *m) {
  return m->n_total > 1000 && cac_monitor_miss_rate(m) > m->threshold;
}

/* Reset counters after re-optimization. */
void cac_monitor_reset(cac_monitor_t *m);

/* Set the baseline miss rate (from initial sample). */
void cac_monitor_set_baseline(cac_monitor_t *m, double baseline);

#endif /* CAC_MONITOR_H */
