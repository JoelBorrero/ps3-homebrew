/* The guest's frame to RSX texels (apps/breakout, ticket 026). Portable C11, no PS3 header: tested on the host
 * (tests/host/nx_framebuffer_test.c) and on a big-endian CPU (tests/big-endian/nx_framebuffer.c).
 * Byte order: the input is bytes, 4 per pixel in the order the Switch program wrote them, R, G, B, A (its RGBA8
 * values stored little-endian). The output is uint32_t texels 0xAARRGGBB in the machine's own order: on the PS3
 * that is big-endian, the A8R8G8B8 layout the RSX reads (bytes A, R, G, B), as the engine's font atlas is. */
#ifndef BREAKOUT_RGBA_H
#define BREAKOUT_RGBA_H

#include <stdint.h>

/* Converts width x height pixels: row y of the input starts at rgba + y * stride (bytes), row y of the output at
 * out + y * pitch (bytes; a multiple of 4). Bytes past width * 4 in an input row and texels past width in an output
 * row are neither read nor written. */
void rgba_to_argb(uint32_t *out, uint32_t pitch, const uint8_t *rgba, uint32_t stride, uint32_t width,
                  uint32_t height);

#endif
