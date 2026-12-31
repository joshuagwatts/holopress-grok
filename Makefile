CC ?= cc
CFLAGS ?= -O3 -std=c11 -Wall -Wextra -Wno-unused-function
LDFLAGS ?= -lm -lzstd -lpng

.PHONY: all clean test

all: holopress-grok

holopress-grok: src/holopress-grok.c src/tree_mode.c src/tree_mode.h src/tree_prev.c src/tree_prev.h src/ui_mode.c src/ui_mode.h src/mix_mode.c src/mix_mode.h
	$(CC) $(CFLAGS) -o $@ src/holopress-grok.c src/tree_mode.c src/tree_prev.c src/ui_mode.c src/mix_mode.c $(LDFLAGS)

clean:
	rm -f holopress-grok

test: holopress-grok
	python3 tests/test_roundtrip.py
