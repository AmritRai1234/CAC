# ─────────────────────────────────────────────────────────────
# Compressed Aho-Corasick (CAC) — Makefile
# ─────────────────────────────────────────────────────────────

CC       = gcc
CFLAGS   = -O2 -march=native -Wall -Wextra -Wpedantic -std=c11
INCLUDES = -Iinclude
LDFLAGS  = -lm

# Directories
SRC_DIR   = src
BUILD_DIR = build
TEST_DIR  = tests

# Source files
SRCS = $(SRC_DIR)/cac_arena.c    \
       $(SRC_DIR)/cac_sampler.c  \
       $(SRC_DIR)/cac_alphabet.c \
       $(SRC_DIR)/cac_monitor.c  \
       $(SRC_DIR)/cac_trie.c     \
       $(SRC_DIR)/cac_search.c   \
       $(SRC_DIR)/cac.c

OBJS = $(patsubst $(SRC_DIR)/%.c, $(BUILD_DIR)/%.o, $(SRCS))

# Static library
LIB = $(BUILD_DIR)/libcac.a

# Test executables
TESTS = $(BUILD_DIR)/test_sampler   \
        $(BUILD_DIR)/test_alphabet  \
        $(BUILD_DIR)/test_trie      \
        $(BUILD_DIR)/test_search    \
        $(BUILD_DIR)/test_benchmark \
        $(BUILD_DIR)/test_snort

# ───────────────────── Targets ─────────────────────

.PHONY: all lib test bench clean debug \
        test-sampler test-alphabet test-trie test-search test-snort

all: lib

lib: $(LIB)

$(LIB): $(OBJS)
	ar rcs $@ $^

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(INCLUDES) -c $< -o $@

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

# ───────────────────── Tests ──────────────────────

# Run all tests
test: $(TESTS)
	@echo "═══════════════════════════════════════════"
	@echo " Running all tests..."
	@echo "═══════════════════════════════════════════"
	@for t in $(TESTS); do \
		if [ "$$(basename $$t)" != "test_benchmark" ]; then \
			echo "\n──── $$t ────"; \
			$$t || exit 1; \
		fi; \
	done
	@echo "\n═══════════════════════════════════════════"
	@echo " All tests passed! ✓"
	@echo "═══════════════════════════════════════════"

# Run individual tests separately
test-sampler: $(BUILD_DIR)/test_sampler
	@echo "──── Running test_sampler ────"
	$(BUILD_DIR)/test_sampler

test-alphabet: $(BUILD_DIR)/test_alphabet
	@echo "──── Running test_alphabet ────"
	$(BUILD_DIR)/test_alphabet

test-trie: $(BUILD_DIR)/test_trie
	@echo "──── Running test_trie ────"
	$(BUILD_DIR)/test_trie

test-search: $(BUILD_DIR)/test_search
	@echo "──── Running test_search ────"
	$(BUILD_DIR)/test_search


test-snort: $(BUILD_DIR)/test_snort
	@echo "──── Running Snort/Suricata benchmark ────"
	$(BUILD_DIR)/test_snort

bench: $(BUILD_DIR)/test_benchmark
	@echo "═══════════════════════════════════════════"
	@echo " Running benchmark..."
	@echo "═══════════════════════════════════════════"
	$(BUILD_DIR)/test_benchmark

$(BUILD_DIR)/test_%: $(TEST_DIR)/test_%.c $(LIB) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(INCLUDES) $< -L$(BUILD_DIR) -lcac $(LDFLAGS) -o $@

# ───────────────────── Debug (ASAN) ───────────────

debug: CFLAGS = -O0 -g -fsanitize=address -fno-omit-frame-pointer -Wall -Wextra -std=c11
debug: LDFLAGS += -fsanitize=address
debug: clean all test

# ───────────────────── Clean ──────────────────────

clean:
	rm -rf $(BUILD_DIR)
