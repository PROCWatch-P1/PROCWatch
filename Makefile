# ProcWatch OS core - Sprint 1
CC      ?= gcc
CFLAGS  ?= -O2 -g
CFLAGS  += -std=c11 -D_GNU_SOURCE -Wall -Wextra -Werror -Wshadow -Wformat=2 -Wno-format-nonliteral
LDFLAGS ?=

BIN  := procwatch-core
SRCS := src/main.c src/json.c src/proc_scan.c src/proc_tree.c src/proc_ctl.c
OBJS := $(SRCS:src/%.c=build/%.o)

.PHONY: all clean test valgrind demo asan

all: $(BIN)

$(BIN): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

build/%.o: src/%.c src/*.h | build
	$(CC) $(CFLAGS) -c -o $@ $<

build:
	mkdir -p build

# Fixture tests + live /proc tests (live tests are skipped automatically off Linux)
test: $(BIN)
	./tests/run_tests.sh ./$(BIN)

# Memory check: every request type must be leak-free and error-free
valgrind: $(BIN)
	VALGRIND=1 ./tests/run_tests.sh ./$(BIN)

# AddressSanitizer + UBSan build, then run the tests with it
asan: clean
	$(MAKE) CFLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer" LDFLAGS="-fsanitize=address,undefined"
	./tests/run_tests.sh ./$(BIN)

demo: $(BIN)
	./scripts/demo.sh

clean:
	rm -rf build $(BIN)
