/* Big-endian test for the copy of Switch Breakout's frame to the RSX's memory (ticket 026; since 042 picture_copy in
 * apps/sdlrender/source/picture.c): the guest's bytes R, G, B, A stay in that order in the PPU's memory, where the RSX takes
 * them for the A, R, G, B of an A8R8G8B8 texel, and the texture's remap word gives 0xAARRGGBB back. Prints what it checks;
 * exits 0 only when all pass. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../../apps/sdlrender/source/picture.c"
#include "../../engine/src/font8x8.c"
#include "../../engine/src/sprite.c"

static int failures;

static void expect_bytes(const void *p, const unsigned char *want, size_t n, const char *what) {
  unsigned char got[16];
  memcpy(got, p, n);
  int ok = memcmp(got, want, n) == 0;
  printf("%s %s:", ok ? "ok  " : "FAIL", what);
  for (size_t i = 0; i < n; i++) printf(" %02x", got[i]);
  printf("\n");
  if (!ok) failures++;
}

int main(void) {
  /* 2 x 2 pixels, input rows of 12 bytes (4 of padding), output rows of 16 bytes (8 of padding). */
  static const uint8_t in[2 * 12] = {
      0x11, 0x22, 0x33, 0x44, 0xee, 0x40, 0x35, 0xff, 0x99, 0x99, 0x99, 0x99,
      0x00, 0x00, 0x00, 0x00, 0xfa, 0xf0, 0xe6, 0x80, 0x99, 0x99, 0x99, 0x99,
  };
  static const unsigned char row0[12] = {0x11, 0x22, 0x33, 0x44, 0xee, 0x40, 0x35, 0xff, 0x5a, 0x5a, 0x5a, 0x5a};
  static const unsigned char row1[12] = {0x00, 0x00, 0x00, 0x00, 0xfa, 0xf0, 0xe6, 0x80, 0x5a, 0x5a, 0x5a, 0x5a};
  uint32_t out[2][4];
  memset(out, 0x5a, sizeof out);
  picture_copy((uint8_t *)out, 16, in, 12, 8, 2);
  expect_bytes(out[0], row0, 12, "row 0: the bytes R, G, B, A, then untouched padding");
  expect_bytes(out[1], row1, 12, "row 1: the bytes R, G, B, A, then untouched padding");
  /* On this CPU a texel read as a word is 0xAARRGGBB to the RSX before its remap: component i is bits 24 - 8 * i and up. */
  uint32_t v = 0;
  for (unsigned i = 0; i < 4; i++) v = v << 8 | (out[0][1] >> (24 - 8 * (PICTURE_REMAP_RGBA >> (2 * i) & 3)) & 255);
  printf("%s the remap gives 0xAARRGGBB: %08lx\n", v == 0xffee4035u ? "ok  " : "FAIL", (unsigned long)v);
  if (v != 0xffee4035u) failures++;
  if (failures) {
    printf("%d checks failed\n", failures);
    return 1;
  }
  printf("all checks passed\n");
  return 0;
}
