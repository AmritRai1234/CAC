/*
 * test_sampler.c — Tests for character frequency sampling
 */
#include "cac_sampler.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#define ASSERT_EQ(a, b)                                                        \
  do {                                                                         \
    if ((a) != (b)) {                                                          \
      fprintf(stderr, "FAIL: %s:%d: %s (%llu) != %s (%llu)\n", __FILE__,       \
              __LINE__, #a, (unsigned long long)(a), #b,                       \
              (unsigned long long)(b));                                        \
      return 1;                                                                \
    }                                                                          \
  } while (0)

#define ASSERT_NEAR(a, b, eps)                                                 \
  do {                                                                         \
    if (fabs((double)(a) - (double)(b)) > (eps)) {                             \
      fprintf(stderr, "FAIL: %s:%d: %s (%.6f) != %s (%.6f) ± %.6f\n",          \
              __FILE__, __LINE__, #a, (double)(a), #b, (double)(b),            \
              (double)(eps));                                                  \
      return 1;                                                                \
    }                                                                          \
  } while (0)

static int test_basic_counting(void) {
  cac_sampler_t s;
  cac_sampler_init(&s);

  const char *data = "aaabbc";
  cac_sampler_feed(&s, (const uint8_t *)data, strlen(data));

  ASSERT_EQ(s.total, 6);
  ASSERT_EQ(s.freq['a'], 3);
  ASSERT_EQ(s.freq['b'], 2);
  ASSERT_EQ(s.freq['c'], 1);
  ASSERT_EQ(s.freq['d'], 0);

  printf("  ✓ basic_counting\n");
  return 0;
}

static int test_coverage(void) {
  cac_sampler_t s;
  cac_sampler_init(&s);

  /* "aaabbc" → a:3, b:2, c:1 */
  const char *data = "aaabbc";
  cac_sampler_feed(&s, (const uint8_t *)data, strlen(data));

  /* top-1 = {a} → coverage = 3/6 = 0.5 */
  ASSERT_NEAR(cac_sampler_coverage(&s, 1), 0.5, 0.001);

  /* top-2 = {a,b} → coverage = 5/6 ≈ 0.833 */
  ASSERT_NEAR(cac_sampler_coverage(&s, 2), 5.0 / 6.0, 0.001);

  /* top-3 = {a,b,c} → coverage = 1.0 */
  ASSERT_NEAR(cac_sampler_coverage(&s, 3), 1.0, 0.001);

  /* k >= 256 → full coverage */
  ASSERT_NEAR(cac_sampler_coverage(&s, 256), 1.0, 0.001);

  printf("  ✓ coverage\n");
  return 0;
}

static int test_sample_size(void) {
  /* ε=0.01, δ=0.05 → n ≥ 18,445 */
  size_t n = cac_sampler_min_sample_size(0.01, 0.05);
  if (n < 18000 || n > 20000) {
    fprintf(stderr,
            "FAIL: min_sample_size(0.01, 0.05) = %zu, expected ~18445\n", n);
    return 1;
  }

  printf("  ✓ sample_size (n=%zu)\n", n);
  return 0;
}

static int test_incremental_feed(void) {
  cac_sampler_t s;
  cac_sampler_init(&s);

  /* Feed in chunks */
  cac_sampler_feed(&s, (const uint8_t *)"aaa", 3);
  cac_sampler_feed(&s, (const uint8_t *)"bb", 2);
  cac_sampler_feed(&s, (const uint8_t *)"c", 1);

  ASSERT_EQ(s.total, 6);
  ASSERT_EQ(s.freq['a'], 3);
  ASSERT_EQ(s.freq['b'], 2);
  ASSERT_EQ(s.freq['c'], 1);

  printf("  ✓ incremental_feed\n");
  return 0;
}

int main(void) {
  printf("test_sampler\n");
  int rc = 0;
  rc |= test_basic_counting();
  rc |= test_coverage();
  rc |= test_sample_size();
  rc |= test_incremental_feed();

  if (rc == 0)
    printf("All sampler tests passed ✓\n");
  return rc;
}
