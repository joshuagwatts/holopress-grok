#ifndef HOLOPRESS_GROK_UI_MODE_H
#define HOLOPRESS_GROK_UI_MODE_H

#include <stddef.h>
#include <stdint.h>

/* Neighbor-copy palette mode for flat graphics, screenshots, and UI. */
uint8_t *hpg_encode_flat(const uint8_t *rgba, int w, int h, size_t *out_n);
int hpg_decode_flat(const uint8_t *in, size_t n, uint8_t *rgba, int w, int h);

/* Same token coder, with the palette stored as compressed channel deltas. */
uint8_t *hpg_encode_flat_cpal(const uint8_t *rgba, int w, int h, size_t *out_n);
int hpg_decode_flat_cpal(const uint8_t *in, size_t n, uint8_t *rgba, int w, int h);

/* Compressed palette with a 256-rank move-to-front window. Mode 15 stays at 64. */
uint8_t *hpg_encode_flat_cpal_wide(const uint8_t *rgba, int w, int h, size_t *out_n);
int hpg_decode_flat_cpal_wide(const uint8_t *in, size_t n, uint8_t *rgba, int w, int h);

/* Exact-key value sets with median-residual escape. */
uint8_t *hpg_encode_vset(const uint8_t *rgba, int w, int h, int fast, size_t *out_n);
int hpg_decode_vset(const uint8_t *in, size_t n, uint8_t *rgba, int w, int h);

/* Fitted correction on top of the median predictor, for photos. */
uint8_t *hpg_encode_photo(const uint8_t *rgba, int w, int h, int fast, size_t *out_n);
int hpg_decode_photo(const uint8_t *in, size_t n, uint8_t *rgba, int w, int h);

#endif
