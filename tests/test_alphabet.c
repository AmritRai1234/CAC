/*
 * test_alphabet.c — Tests for hot alphabet selection
 */
#include "cac_alphabet.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

#define ASSERT_EQ(a, b)                                                        \
  do {                                                                         \
    if ((a) != (b)) {                                                          \
      fprintf(stderr, "FAIL: %s:%d: %s (%d) != %s (%d)\n", __FILE__, __LINE__, \
              #a, (int)(a), #b, (int)(b));                                     \
      return 1;                                                                \
    }                                                                          \
  } while (0)

static int test_top_k_selection(void) {
  cac_sampler_t s;
  cac_sampler_init(&s);

  /* Clear distribution: a=100, b=50, c=30, d=10, e=5, rest=0 */
  for (int i = 0; i < 100; i++)
    cac_sampler_feed(&s, (const uint8_t *)"a", 1);
  for (int i = 0; i < 50; i++)
    cac_sampler_feed(&s, (const uint8_t *)"b", 1);
  for (int i = 0; i < 30; i++)
    cac_sampler_feed(&s, (const uint8_t *)"c", 1);
  for (int i = 0; i < 10; i++)
    cac_sampler_feed(&s, (const uint8_t *)"d", 1);
  for (int i = 0; i < 5; i++)
    cac_sampler_feed(&s, (const uint8_t *)"e", 1);

  cac_alphabet_t alpha;
  cac_alphabet_build(&alpha, &s, 3);

  /* Top-3 should be: a, b, c */
  ASSERT_EQ(alpha.k, 3);

  /* a, b, c should be hot */
  if (!cac_alphabet_is_hot(&alpha, 'a')) {
    fprintf(stderr, "FAIL: 'a' not hot\n");
    return 1;
  }
  if (!cac_alphabet_is_hot(&alpha, 'b')) {
    fprintf(stderr, "FAIL: 'b' not hot\n");
    return 1;
  }
  if (!cac_alphabet_is_hot(&alpha, 'c')) {
    fprintf(stderr, "FAIL: 'c' not hot\n");
    return 1;
  }

  /* d, e should NOT be hot */
  if (cac_alphabet_is_hot(&alpha, 'd')) {
    fprintf(stderr, "FAIL: 'd' is hot (shouldn't be)\n");
    return 1;
  }
  if (cac_alphabet_is_hot(&alpha, 'e')) {
    fprintf(stderr, "FAIL: 'e' is hot (shouldn't be)\n");
    return 1;
  }

  /* Non-hot chars should map to the "other" index (k=3) */
  ASSERT_EQ(cac_alphabet_map(&alpha, 'd'), 3);
  ASSERT_EQ(cac_alphabet_map(&alpha, 'z'), 3);

  printf("  ✓ top_k_selection\n");
  return 0;
}

static int test_mapping_roundtrip(void) {
  cac_sampler_t s;
  cac_sampler_init(&s);

  /* Feed a broad mix */
  const char *data = "Hello, World! 123 abcdefghijklmnopqrstuvwxyz";
  cac_sampler_feed(&s, (const uint8_t *)data, strlen(data));

  cac_alphabet_t alpha;
  cac_alphabet_build(&alpha, &s, 16);

  /* For every hot char, unmap[map[c]] == c */
  for (int c = 0; c < 256; c++) {
    uint8_t ci = cac_alphabet_map(&alpha, (uint8_t)c);
    if (ci < alpha.k) {
      /* Hot char: roundtrip must work */
      if (alpha.unmap[ci] != (uint8_t)c) {
        fprintf(stderr,
                "FAIL: roundtrip failed for byte %d (ci=%d, unmap=%d)\n", c, ci,
                alpha.unmap[ci]);
        return 1;
      }
    }
  }

  printf("  ✓ mapping_roundtrip\n");
  return 0;
}

static int test_coverage_value(void) {
  cac_sampler_t s;
  cac_sampler_init(&s);

  /* 100 a's + 5 z's → k=1 should give coverage ~95.2% */
  for (int i = 0; i < 100; i++)
    cac_sampler_feed(&s, (const uint8_t *)"a", 1);
  for (int i = 0; i < 5; i++)
    cac_sampler_feed(&s, (const uint8_t *)"z", 1);

  cac_alphabet_t alpha;
  cac_alphabet_build(&alpha, &s, 1);

  if (alpha.coverage < 0.90 || alpha.coverage > 1.0) {
    fprintf(stderr, "FAIL: coverage=%.3f, expected ~0.952\n", alpha.coverage);
    return 1;
  }

  printf("  ✓ coverage_value (%.1f%%)\n", alpha.coverage * 100);
  return 0;
}

static int test_alphabet_width(void) {
  cac_sampler_t s;
  cac_sampler_init(&s);
  cac_sampler_feed(&s, (const uint8_t *)"abc", 3);

  cac_alphabet_t alpha;
  cac_alphabet_build(&alpha, &s, 64);

  /* Width = k + 1 */
  ASSERT_EQ(cac_alphabet_width(&alpha), 65);

  printf("  ✓ alphabet_width\n");
  return 0;
}

int main(void) {
  printf("test_alphabet\n");
  int rc = 0;
  rc |= test_top_k_selection();
  rc |= test_mapping_roundtrip();
  rc |= test_coverage_value();
  rc |= test_alphabet_width();

  if (rc == 0)
    printf("All alphabet tests passed ✓\n");
  return rc;
}
