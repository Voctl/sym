
CC = gcc

CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -g
CPPFLAGS = -I../include
LDLIBS = -lm

# take automatically every test files
TEST_SOURCES := $(wildcard test_*.c)
TEST_BINS := $(TEST_SOURCES:.c=)

# except entry point include all program files
CORE_SOURCES := $(filter-out ../src/main.c,$(wildcard ../src/*.c))
.PHONY: all test clean
all: test

# build && run
ifeq ($(strip $(TEST_SOURCES)),)
test:
	@echo "test files not found"
else
test: $(TEST_BINS)
	@set -e; \
	for t in $(TEST_BINS); do \
		printf "\n=> Running %s\n" "$$t"; \
		./$$t; \
	done
endif

# my generic rule for every test
%: %.c $(CORE_SOURCES)
	$(CC) $(CPPFLAGS) $(CFLAGS) $< $(CORE_SOURCES) -o $@ $(LDLIBS)

clean:
	rm -f $(TEST_BINS)
