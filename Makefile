# ProcWatch OS core. Works whether the .c files are in the repo root or in src/
CC      ?= gcc
CFLAGS  ?= -O2 -g
CFLAGS  += -std=c11 -D_GNU_SOURCE -Wall -Wextra
LDFLAGS ?=

BIN    := procwatch-core
SRCDIR := $(if $(wildcard src/main.c),src,.)
SRCS   := $(wildcard $(SRCDIR)/*.c)
HDRS   := $(wildcard $(SRCDIR)/*.h)
OBJS   := $(patsubst $(SRCDIR)/%.c,build/%.o,$(SRCS))

.PHONY: all clean
all: $(BIN)

$(BIN): $(OBJS)
	$(CC) $(CFLAGS) -o $@ $^ $(LDFLAGS)

build/%.o: $(SRCDIR)/%.c $(HDRS) | build
	$(CC) $(CFLAGS) -c -o $@ $<

build:
	mkdir -p build

clean:
	rm -rf build $(BIN)
