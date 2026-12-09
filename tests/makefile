CC = gcc

CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -g
CPPFLAGS = -I../include
LDLIBS = -lm

# Automatically discover all test source files.
TEST_SOURCES := $(wildcard test_*.c)
BUILD_DIR := .build
TEST_BINS := $(patsubst %.c,$(BUILD_DIR)/%,$(TEST_SOURCES))

# Include every project source except the program entry point.
CORE_SOURCES := $(filter-out ../src/main.c,$(wildcard ../src/*.c))

.PHONY: all test clean

all: test

ifeq ($(strip $(TEST_SOURCES)),)
test:
	@echo "No test files found."
else
test: $(TEST_BINS)
	@set -e; \
	for t in $(TEST_BINS); do \
		printf "\n==> Running %s\n" "$$t"; \
		./$$t; \
	done
endif

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

# Generic rule for every test executable.
$(BUILD_DIR)/%: %.c $(CORE_SOURCES) | $(BUILD_DIR)
	$(CC) $(CPPFLAGS) $(CFLAGS) $< $(CORE_SOURCES) -o $@ $(LDLIBS)

clean:
	rm -rf $(BUILD_DIR)
