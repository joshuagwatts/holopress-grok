#ifndef HOLOPRESS_GROK_TREE_PREV_H
#define HOLOPRESS_GROK_TREE_PREV_H

#include <stddef.h>
#include <stdint.h>

/* Context-tree mode with an extra previous-residual mix. */
uint8_t *hpg_encode_tree_prev(const uint8_t *rgba, int w, int h, int fast, size_t *out_n);
int hpg_decode_tree_prev(const uint8_t *in, size_t n, uint8_t *rgba, int w, int h);

#endif
