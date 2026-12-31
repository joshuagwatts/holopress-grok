#ifndef HOLOPRESS_GROK_TREE_MODE_H
#define HOLOPRESS_GROK_TREE_MODE_H

#include <stddef.h>
#include <stdint.h>

/* Signed subtract-green context-tree mode. Returns a malloc'd payload, or NULL. */
uint8_t *hpg_encode_tree(const uint8_t *rgba, int w, int h, int fast, size_t *out_n);
int hpg_decode_tree(const uint8_t *in, size_t n, uint8_t *rgba, int w, int h);

#endif
