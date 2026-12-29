# ProcWatch OS core
CC      ?= gcc
CFLAGS  ?= -O2 -g
CFLAGS  += -std=c11 -D_GNU_SOURCE -Wall -Wextra -Werror -Wshadow -Wformat=2 -Wno-format-nonliteral
LDFLAGS ?=

BIN  := procwatch-core
SRCS := $(wildcard src/*.c)
OBJS := $(SRCS:src/%.c=build/%.o)

.PHONY: all clean test valgrind demo asan

all: $(BIN) cpu_hog

$(BIN): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

build/%.o: src/%.c $(wildcard src/*.h) | build
	$(CC) $(CFLAGS) -c -o $@ $<

build:
	mkdir -p build

# Demo and test helper that keeps one CPU busy
cpu_hog: tools/cpu_hog.c
	$(CC) $(CFLAGS) -o $@ $<

test: all
	python3 -m unittest discover -s tests -v

# Every request type must be leak-free and error-free
valgrind: $(BIN)
	sh tests/memcheck.sh

asan: clean
	$(MAKE) CFLAGS="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover" LDFLAGS="-fsanitize=address,undefined" test

demo: all
	sh scripts/demo.sh

clean:
	rm -rf build $(BIN) cpu_hog
