/* Big-endian test for Switch Breakout's frame conversion (apps/breakout/source/rgba.c, ticket 026): the guest's
 * bytes R, G, B, A become texels whose bytes in the PPU's memory are A, R, G, B, the A8R8G8B8 layout the RSX reads.
 * Bytes are read through memcpy into an unsigned char array, never through a pointer cast. Prints what it checks;
 * exits 0 only when all pass. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../../apps/breakout/source/rgba.c"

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
  /* 2 x 2 pixels, input rows of 12 bytes (4 of padding), output rows of 3 texels (one of padding). */
  static const uint8_t in[2 * 12] = {
      0x11, 0x22, 0x33, 0x44, 0xee, 0x40, 0x35, 0xff, 0x99, 0x99, 0x99, 0x99,
      0x00, 0x00, 0x00, 0x00, 0xfa, 0xf0, 0xe6, 0x80, 0x99, 0x99, 0x99, 0x99,
  };
  static const unsigned char row0[12] = {0x44, 0x11, 0x22, 0x33, 0xff, 0xee, 0x40, 0x35, 0x5a, 0x5a, 0x5a, 0x5a};
  static const unsigned char row1[12] = {0x00, 0x00, 0x00, 0x00, 0x80, 0xfa, 0xf0, 0xe6, 0x5a, 0x5a, 0x5a, 0x5a};
  uint32_t out[2][3];
  memset(out, 0x5a, sizeof out);
  rgba_to_argb(&out[0][0], 12, in, 12, 2, 2);
  expect_bytes(out[0], row0, 12, "row 0: texels A, R, G, B, then the untouched padding texel");
  expect_bytes(out[1], row1, 12, "row 1: texels A, R, G, B, then the untouched padding texel");
  printf("%s texel value 0xAARRGGBB: %08lx\n", out[0][1] == 0xffee4035u ? "ok  " : "FAIL", (unsigned long)out[0][1]);
  if (out[0][1] != 0xffee4035u) failures++;
  if (failures) {
    printf("%d checks failed\n", failures);
    return 1;
  }
  printf("all checks passed\n");
  return 0;
}
