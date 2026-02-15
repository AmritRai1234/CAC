/*
 * test_search.c — Tests for compressed DFA search correctness
 */
#include "cac.h"
#include <stdio.h>
#include <string.h>

/* Callback context for collecting matches */
typedef struct {
  int matches[64]; /* pattern IDs of matches found */
  int offsets[64];
  int count;
} match_ctx_t;

static void collect_cb(int line_idx, int offset, int pattern_id,
                       int pattern_len, void *ctx) {
  (void)line_idx;
  (void)pattern_len;
  match_ctx_t *mc = (match_ctx_t *)ctx;
  if (mc->count < 64) {
    mc->matches[mc->count] = pattern_id;
    mc->offsets[mc->count] = offset;
    mc->count++;
  }
}

static int test_classic_ac(void) {
  /*
   * Classic Aho-Corasick test:
   * Patterns: "he", "she", "his", "hers"
   * Input:    "ahishers"
   * Expected: "his" at pos 3, "he" at pos 5, "she" at pos 5, "hers" at pos 7
   */
  cac_t *ac = cac_create();
  cac_add_pattern(ac, "he", 2, 0);
  cac_add_pattern(ac, "she", 3, 1);
  cac_add_pattern(ac, "his", 3, 2);
  cac_add_pattern(ac, "hers", 4, 3);

  /* Use input itself as sample */
  const char *input = "ahishers";
  cac_compile(ac, input, strlen(input), 32);

  match_ctx_t mc = {.count = 0};
  int n = cac_search(ac, input, strlen(input), collect_cb, &mc);

  printf("  found %d matches in \"%s\":", n, input);
  for (int i = 0; i < mc.count; i++)
    printf(" [id=%d@%d]", mc.matches[i], mc.offsets[i]);
  printf("\n");

  /* We expect at least 4 matches: his, he, she, hers */
  if (n < 4) {
    fprintf(stderr, "FAIL: expected >= 4 matches, got %d\n", n);
    cac_destroy(ac);
    return 1;
  }

  /* Verify specific patterns were found */
  int found[4] = {0};
  for (int i = 0; i < mc.count; i++) {
    if (mc.matches[i] >= 0 && mc.matches[i] < 4)
      found[mc.matches[i]] = 1;
  }

  const char *names[] = {"he", "she", "his", "hers"};
  for (int i = 0; i < 4; i++) {
    if (!found[i]) {
      fprintf(stderr, "FAIL: pattern \"%s\" (id=%d) not found\n", names[i], i);
      cac_destroy(ac);
      return 1;
    }
  }

  printf("  ✓ classic_ac\n");
  cac_destroy(ac);
  return 0;
}

static int test_no_false_matches(void) {
  cac_t *ac = cac_create();
  cac_add_pattern(ac, "xyz", 3, 0);
  cac_add_pattern(ac, "123", 3, 1);

  const char *input = "hello world abcdefghij";
  cac_compile(ac, input, strlen(input), 32);

  match_ctx_t mc = {.count = 0};
  int n = cac_search(ac, input, strlen(input), collect_cb, &mc);

  if (n != 0) {
    fprintf(stderr, "FAIL: expected 0 matches, got %d\n", n);
    cac_destroy(ac);
    return 1;
  }

  printf("  ✓ no_false_matches\n");
  cac_destroy(ac);
  return 0;
}

static int test_empty_input(void) {
  cac_t *ac = cac_create();
  cac_add_pattern(ac, "test", 4, 0);
  cac_compile(ac, "sample", 6, 32);

  int n = cac_search(ac, "", 0, NULL, NULL);
  if (n != 0) {
    fprintf(stderr, "FAIL: expected 0 matches on empty input\n");
    cac_destroy(ac);
    return 1;
  }

  printf("  ✓ empty_input\n");
  cac_destroy(ac);
  return 0;
}

static int test_overlapping_patterns(void) {
  cac_t *ac = cac_create();
  cac_add_pattern(ac, "a", 1, 0);
  cac_add_pattern(ac, "ab", 2, 1);
  cac_add_pattern(ac, "abc", 3, 2);

  const char *input = "abc";
  cac_compile(ac, input, strlen(input), 32);

  match_ctx_t mc = {.count = 0};
  int n = cac_search(ac, input, strlen(input), collect_cb, &mc);

  /* Should find all 3: "a" at 0, "ab" at 1, "abc" at 2 */
  if (n < 3) {
    fprintf(stderr, "FAIL: expected >= 3 matches, got %d\n", n);
    cac_destroy(ac);
    return 1;
  }

  printf("  ✓ overlapping_patterns (found %d)\n", n);
  cac_destroy(ac);
  return 0;
}

static int test_collect_api(void) {
  cac_t *ac = cac_create();
  cac_add_pattern(ac, "foo", 3, 10);
  cac_add_pattern(ac, "bar", 3, 20);
  cac_add_pattern(ac, "baz", 3, 30);

  const char *input = "foobar and baz";
  cac_compile(ac, input, strlen(input), 32);

  cac_match_t matches[16];
  int n = cac_search_collect(ac, input, strlen(input), matches, 16);

  printf("  found %d matches via collect API:", n);
  for (int i = 0; i < n; i++)
    printf(" [id=%d@%d len=%d]", matches[i].pattern_id, matches[i].offset,
           matches[i].length);
  printf("\n");

  if (n != 3) {
    fprintf(stderr, "FAIL: expected 3 matches, got %d\n", n);
    cac_destroy(ac);
    return 1;
  }

  printf("  ✓ collect_api\n");
  cac_destroy(ac);
  return 0;
}

static int test_stats(void) {
  cac_t *ac = cac_create();
  cac_add_pattern(ac, "hello", 5, 0);
  cac_add_pattern(ac, "world", 5, 1);

  const char *sample =
      "the quick brown fox jumps over the lazy dog hello world";
  cac_compile(ac, sample, strlen(sample), 32);

  /* Search to generate some monitor data */
  cac_search(ac, sample, strlen(sample), NULL, NULL);

  printf("  stats: coverage=%.1f%%, miss_rate=%.1f%%, "
         "memory=%zu bytes, states=%d, k=%d\n",
         cac_coverage(ac) * 100, cac_miss_rate(ac) * 100, cac_memory_usage(ac),
         cac_state_count(ac), cac_alphabet_size(ac));

  printf("  ✓ stats\n");
  cac_destroy(ac);
  return 0;
}

static int test_cold_chars_no_crash(void) {
  /*
   * Ensure searching with characters entirely outside the hot alphabet
   * doesn't crash or produce false matches.
   */
  cac_t *ac = cac_create();
  cac_add_pattern(ac, "abc", 3, 0);

  /* Sample only lowercase letters */
  const char *sample = "abcdefghijklmnopqrstuvwxyz";
  cac_compile(ac, sample, strlen(sample), 8);

  /* Search with binary data that has bytes not in hot set */
  uint8_t binary[] = {0xFF, 0xFE, 0x01, 0x02, 0x80, 0x90};
  int n = cac_search(ac, (const char *)binary, sizeof(binary), NULL, NULL);

  if (n != 0) {
    fprintf(stderr, "FAIL: expected 0 matches in binary data\n");
    cac_destroy(ac);
    return 1;
  }

  printf("  ✓ cold_chars_no_crash (miss_rate=%.1f%%)\n",
         cac_miss_rate(ac) * 100);
  cac_destroy(ac);
  return 0;
}

int main(void) {
  printf("test_search\n");
  int rc = 0;
  rc |= test_classic_ac();
  rc |= test_no_false_matches();
  rc |= test_empty_input();
  rc |= test_overlapping_patterns();
  rc |= test_collect_api();
  rc |= test_stats();
  rc |= test_cold_chars_no_crash();

  if (rc == 0)
    printf("All search tests passed ✓\n");
  return rc;
}
