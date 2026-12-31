#ifndef HOLOPRESS_GROK_MIX_MODE_H
#define HOLOPRESS_GROK_MIX_MODE_H

#include <stddef.h>
#include <stdint.h>

/* Bit-mixer residual mode. Returns a malloc'd payload, or NULL. */
uint8_t *hpg_encode_mix(const uint8_t *rgba, int w, int h, int fast, size_t *out_n);
int hpg_decode_mix(const uint8_t *in, size_t n, uint8_t *rgba, int w, int h);

#endif
