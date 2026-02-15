/*
 * cac_monitor.c — Miss-rate monitoring
 */
#include "cac_monitor.h"
#include <string.h>

void cac_monitor_init(cac_monitor_t *m, double threshold) {
  m->n_total = 0;
  m->n_other = 0;
  m->threshold = threshold;
  m->baseline = 0.0;
}

void cac_monitor_reset(cac_monitor_t *m) {
  m->n_total = 0;
  m->n_other = 0;
}

void cac_monitor_set_baseline(cac_monitor_t *m, double baseline) {
  m->baseline = baseline;
}
