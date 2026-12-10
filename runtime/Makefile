CC ?= cc
AR ?= ar
CFLAGS ?= -O2 -fPIC -Wall -Wextra -std=c11

all: libsymruntime.a

sym_runtime.o: sym_runtime.c ../include/sym_runtime.h
	$(CC) $(CFLAGS) -c sym_runtime.c -o sym_runtime.o

libsymruntime.a: sym_runtime.o
	$(AR) rcs libsymruntime.a sym_runtime.o

clean:
	rm -f sym_runtime.o libsymruntime.a

.PHONY: all clean
