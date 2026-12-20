/* The guest's frame to RSX texels; see rgba.h. */
#include "rgba.h"

void rgba_to_argb(uint32_t *out, uint32_t pitch, const uint8_t *rgba, uint32_t stride, uint32_t width,
                  uint32_t height) {
  for (uint32_t y = 0; y < height; y++) {
    const uint8_t *s = rgba + (uint64_t)y * stride;
    uint32_t *d = (uint32_t *)((uint8_t *)out + (uint64_t)y * pitch);
    for (uint32_t x = 0; x < width; x++, s += 4) {
      /* The four bytes as one big-endian word, 0xRRGGBBAA (GCC makes this a single load on the PS3), rotated
       * right by 8: 0xAARRGGBB. */
      const uint32_t w = (uint32_t)s[0] << 24 | (uint32_t)s[1] << 16 | (uint32_t)s[2] << 8 | (uint32_t)s[3];
      d[x] = w >> 8 | w << 24;
    }
  }
}
