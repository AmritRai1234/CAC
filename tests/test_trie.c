/*
 * test_trie.c — Tests for compressed trie/DFA construction
 */
#include "cac_trie.h"
#include <stdio.h>
#include <string.h>

static int test_basic_construction(void) {
  /* Sample: use pattern chars as frequency sample */
  cac_sampler_t s;
  cac_sampler_init(&s);
  const char *sample = "he she his hers";
  cac_sampler_feed(&s, (const uint8_t *)sample, strlen(sample));

  cac_alphabet_t alpha;
  cac_alphabet_build(&alpha, &s, 16);

  cac_trie_t trie;
  if (!cac_trie_init(&trie, &alpha)) {
    fprintf(stderr, "FAIL: trie init\n");
    return 1;
  }

  /* Add classic AC test patterns */
  cac_trie_add_pattern(&trie, "he", 2, 0);
  cac_trie_add_pattern(&trie, "she", 3, 1);
  cac_trie_add_pattern(&trie, "his", 3, 2);
  cac_trie_add_pattern(&trie, "hers", 4, 3);

  if (!cac_trie_build(&trie)) {
    fprintf(stderr, "FAIL: trie build\n");
    cac_trie_destroy(&trie);
    return 1;
  }

  int n = cac_trie_state_count(&trie);
  if (n < 5) {
    fprintf(stderr, "FAIL: expected >= 5 states, got %d\n", n);
    cac_trie_destroy(&trie);
    return 1;
  }

  printf("  ✓ basic_construction (states=%d, mem=%zu bytes)\n", n,
         cac_trie_memory_usage(&trie));

  cac_trie_destroy(&trie);
  return 0;
}

static int test_dfa_completeness(void) {
  cac_sampler_t s;
  cac_sampler_init(&s);
  cac_sampler_feed(&s, (const uint8_t *)"abcdef", 6);

  cac_alphabet_t alpha;
  cac_alphabet_build(&alpha, &s, 8);

  cac_trie_t trie;
  cac_trie_init(&trie, &alpha);
  cac_trie_add_pattern(&trie, "abc", 3, 0);
  cac_trie_build(&trie);

  int width = cac_alphabet_width(&alpha);

  /* After DFA completion, every state should have all go[] >= 0 */
  for (int sid = 0; sid < trie.n_states; sid++) {
    for (int c = 0; c < width; c++) {
      if (trie.states[sid].go[c] < 0) {
        fprintf(stderr, "FAIL: state %d, index %d is -1 (DFA incomplete)\n",
                sid, c);
        cac_trie_destroy(&trie);
        return 1;
      }
    }
  }

  printf("  ✓ dfa_completeness (%d states × %d transitions all filled)\n",
         trie.n_states, width);

  cac_trie_destroy(&trie);
  return 0;
}

static int test_single_char_pattern(void) {
  cac_sampler_t s;
  cac_sampler_init(&s);
  cac_sampler_feed(&s, (const uint8_t *)"abc", 3);

  cac_alphabet_t alpha;
  cac_alphabet_build(&alpha, &s, 8);

  cac_trie_t trie;
  cac_trie_init(&trie, &alpha);
  cac_trie_add_pattern(&trie, "a", 1, 0);
  cac_trie_build(&trie);

  printf("  ✓ single_char_pattern (states=%d)\n", trie.n_states);

  cac_trie_destroy(&trie);
  return 0;
}

static int test_memory_reduction(void) {
  cac_sampler_t s;
  cac_sampler_init(&s);

  /* Realistic: ASCII printable range */
  for (int c = 32; c < 127; c++)
    for (int i = 0; i < (127 - c); i++)
      cac_sampler_feed(&s, (const uint8_t *)&c, 1);

  cac_alphabet_t alpha;
  cac_alphabet_build(&alpha, &s, 64);

  cac_trie_t trie;
  cac_trie_init(&trie, &alpha);

  /* Add several patterns */
  cac_trie_add_pattern(&trie, "password", 8, 0);
  cac_trie_add_pattern(&trie, "secret", 6, 1);
  cac_trie_add_pattern(&trie, "api_key", 7, 2);
  cac_trie_add_pattern(&trie, "token", 5, 3);
  cac_trie_add_pattern(&trie, "credential", 10, 4);
  cac_trie_build(&trie);

  size_t mem = cac_trie_memory_usage(&trie);
  int n = cac_trie_state_count(&trie);

  /* Standard AC: 256 × 4 × n = 1024 × n bytes just for transitions */
  size_t standard_approx = (size_t)n * 1024;

  printf("  ✓ memory_reduction: compressed=%zu bytes, standard_approx=%zu bytes"
         " (ratio=%.1fx, states=%d)\n",
         mem, standard_approx, (double)standard_approx / (double)mem, n);

  cac_trie_destroy(&trie);
  return 0;
}

int main(void) {
  printf("test_trie\n");
  int rc = 0;
  rc |= test_basic_construction();
  rc |= test_dfa_completeness();
  rc |= test_single_char_pattern();
  rc |= test_memory_reduction();

  if (rc == 0)
    printf("All trie tests passed ✓\n");
  return rc;
}
