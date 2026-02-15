/*
 * test_benchmark.c — CAC Stress Test: Scale until OOM
 *
 * Keeps doubling pattern count until malloc fails or we hit 5M patterns.
 * Prints results live so we see the last successful row before crash.
 */
#define _POSIX_C_SOURCE 199309L
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "cac.h"

static double time_sec(void) {
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

static void gen_pattern(char *buf, int len, unsigned *seed) {
  static const char charset[] = "abcdefghijklmnopqrstuvwxyz"
                                "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
                                "0123456789._-:/";
  int cs_len = (int)sizeof(charset) - 1;
  for (int i = 0; i < len; i++) {
    *seed = *seed * 1103515245 + 12345;
    buf[i] = charset[(*seed >> 16) % cs_len];
  }
  buf[len] = '\0';
}

static char *generate_log_data(size_t *out_len, int n_lines) {
  const char *templates[] = {
      "2024-01-15 10:23:45 INFO  [main] User logged in from 192.168.1.%d\n",
      "2024-01-15 10:23:46 WARN  [auth] Failed password for user admin%d\n",
      "2024-01-15 10:23:47 ERROR [db] Connection timeout after %dms\n",
      "2024-01-15 10:23:48 DEBUG [api] GET /api/v1/users/%d HTTP/1.1 200\n",
      "2024-01-15 10:23:49 INFO  [worker] Processing batch job #%d\n",
      "2024-01-15 10:23:50 WARN  [security] Suspicious from 10.0.0.%d\n",
      "2024-01-15 10:23:51 INFO  [metrics] cpu=%d%% mem=%d\n",
      "2024-01-15 10:23:52 ERROR [email] SMTP fail user%d@mail.com\n",
  };
  int n_tmpl = (int)(sizeof(templates) / sizeof(templates[0]));
  size_t buf_size = (size_t)n_lines * 80;
  char *buf = (char *)malloc(buf_size);
  if (!buf)
    return NULL;
  size_t offset = 0;
  srand(42);
  for (int i = 0; i < n_lines; i++) {
    int val = rand() % 1000;
    int w = snprintf(buf + offset, buf_size - offset, templates[i % n_tmpl],
                     val, val);
    if (w > 0)
      offset += (size_t)w;
  }
  *out_len = offset;
  return buf;
}

int main(void) {
  printf("╔════════════════════════════════════════════════════════════════════"
         "═══╗\n");
  printf("║       CAC Stress Test — Scaling to OOM (k=64)                      "
         " ║\n");
  printf("╚════════════════════════════════════════════════════════════════════"
         "═══╝\n\n");

  size_t data_len;
  char *data = generate_log_data(&data_len, 100000);
  if (!data) {
    fprintf(stderr, "OOM generating data\n");
    return 1;
  }
  printf("Search data: %.2f MB\n\n", (double)data_len / 1048576.0);

  printf("┌───────────┬───────────┬──────────────┬───────────┬───────────┬─────"
         "─────┐\n");
  printf("│ Patterns  │ Build(ms) │ Throughput   │ Memory    │ States    │ "
         "Coverage │\n");
  printf("├───────────┼───────────┼──────────────┼───────────┼───────────┼─────"
         "─────┤\n");
  fflush(stdout);

  int steps[] = {1000,   2000,   5000,    10000,   20000,   50000,   100000,
                 200000, 500000, 1000000, 1500000, 2000000, 2250000, 3000000};
  int n_steps = (int)(sizeof(steps) / sizeof(steps[0]));

  /* Pre-generate max patterns we'll need */
  int max_pats = steps[n_steps - 1];
  int pat_min = 4, pat_max = 12;
  unsigned seed = 12345;

  /* Allocate pattern array in chunks to avoid single huge alloc */
  char **patterns = (char **)malloc((size_t)max_pats * sizeof(char *));
  int *pat_lens = (int *)malloc((size_t)max_pats * sizeof(int));
  if (!patterns || !pat_lens) {
    fprintf(stderr, "OOM allocating pattern arrays for %d patterns\n",
            max_pats);
    /* Try with smaller max */
    max_pats = 1000000;
    patterns = (char **)realloc(patterns, (size_t)max_pats * sizeof(char *));
    pat_lens = (int *)realloc(pat_lens, (size_t)max_pats * sizeof(int));
    if (!patterns || !pat_lens) {
      fprintf(stderr, "Still OOM, aborting\n");
      return 1;
    }
  }

  /* Generate patterns incrementally */
  int generated = 0;

  for (int si = 0; si < n_steps; si++) {
    int n_pats = steps[si];
    if (n_pats > max_pats)
      n_pats = max_pats;

    /* Generate any new patterns needed */
    while (generated < n_pats) {
      seed = seed * 1103515245 + 12345;
      int len =
          pat_min + (int)((seed >> 16) % (unsigned)(pat_max - pat_min + 1));
      patterns[generated] = (char *)malloc((size_t)len + 1);
      if (!patterns[generated]) {
        printf("│ %8dK │  ** OOM generating patterns at %d **                  "
               "        │\n",
               n_pats / 1000, generated);
        fflush(stdout);
        goto cleanup;
      }
      gen_pattern(patterns[generated], len, &seed);
      pat_lens[generated] = len;
      generated++;
    }

    /* Build CAC */
    double t0 = time_sec();
    cac_t *cac = cac_create();
    if (!cac) {
      printf("│ %8dK │  ** OOM in cac_create **                                "
             "       │\n",
             n_pats / 1000);
      fflush(stdout);
      goto cleanup;
    }

    for (int i = 0; i < n_pats; i++) {
      if (!cac_add_pattern(cac, patterns[i], pat_lens[i], i)) {
        printf("│ %8dK │  ** OOM adding pattern %d **                          "
               "        │\n",
               n_pats / 1000, i);
        fflush(stdout);
        cac_destroy(cac);
        goto cleanup;
      }
    }

    if (!cac_compile(cac, data, data_len, 64)) {
      printf("│ %8dK │  ** OOM during compile **                               "
             "       │\n",
             n_pats / 1000);
      fflush(stdout);
      cac_destroy(cac);
      goto cleanup;
    }
    double t1 = time_sec();

    /* Search (just 1 iter at high pattern counts) */
    int iters = (n_pats <= 100000) ? 3 : 1;
    double ts0 = time_sec();
    for (int it = 0; it < iters; it++)
      cac_search(cac, data, data_len, NULL, NULL);
    double ts1 = time_sec();

    double build_ms = (t1 - t0) * 1000.0;
    double throughput = ((double)data_len * iters / 1048576.0) / (ts1 - ts0);
    size_t mem = cac_memory_usage(cac);
    int states = cac_state_count(cac);
    double coverage = cac_coverage(cac) * 100.0;

    if (n_pats >= 1000000) {
      printf(
          "│ %7.1fM  │ %7.0f   │ %8.1f MB/s │ %6.0f MB │ %8d  │  %5.1f%%  │\n",
          (double)n_pats / 1000000.0, build_ms, throughput,
          (double)mem / 1048576.0, states, coverage);
    } else {
      printf("│ %7dK  │ %7.0f   │ %8.1f MB/s │ %6.1f MB │ %8d  │  %5.1f%%  │\n",
             n_pats / 1000, build_ms, throughput, (double)mem / 1048576.0,
             states, coverage);
    }
    fflush(stdout);

    cac_destroy(cac);

    if (n_pats >= max_pats)
      break;
  }

  printf("└───────────┴───────────┴──────────────┴───────────┴───────────┴─────"
         "─────┘\n");

cleanup:
  for (int i = 0; i < generated; i++)
    free(patterns[i]);
  free(patterns);
  free(pat_lens);
  free(data);

  printf("\n✓ Stress test complete\n");
  return 0;
}
