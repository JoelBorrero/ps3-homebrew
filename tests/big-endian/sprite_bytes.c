/* Big-endian test for engine/src/sprite.c: the bytes the PPU writes for a sprite vertex and for font atlas texels
 * are the bytes the RSX reads (big-endian floats, texels 0xAARRGGBB as A, R, G, B). Bytes are read through memcpy
 * into an unsigned char array, never through a pointer cast. Prints what it checks; exits 0 only when all pass. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../../engine/src/font8x8.c"
#include "../../engine/src/sprite.c"

static int failures;

static void expect_bytes(const void *p, const unsigned char *want, size_t n, const char *what) {
  unsigned char got[8];
  memcpy(got, p, n);
  int ok = memcmp(got, want, n) == 0;
  printf("%s %s:", ok ? "ok  " : "FAIL", what);
  for (size_t i = 0; i < n; i++) printf(" %02x", got[i]);
  printf("\n");
  if (!ok) failures++;
}

int main(void) {
  static uint32_t atlas[128 * 48];
  static const unsigned char one[4] = {0x3f, 0x80, 0x00, 0x00};
  static const unsigned char set[4] = {0xff, 0xff, 0xff, 0xff};
  static const unsigned char clear[4] = {0x00, 0xff, 0xff, 0xff};
  sprite_vertex q[6];

  printf("%s sizeof(sprite_vertex) is %u\n", sizeof(sprite_vertex) == 32 ? "ok  " : "FAIL",
         (unsigned)sizeof(sprite_vertex));
  if (sizeof(sprite_vertex) != 32) failures++;

  sprite_quad(q, 6, 1.0f, 0.0f, 1.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, NULL);
  expect_bytes(&q[0], one, 4, "vertex with x = 1.0f starts");

  font_atlas_fill(atlas);
  /* '!' is cell 1: its column 3 is set in row 0, so texel (8 + 3, 0) is set and texel (8, 0) is clear. */
  expect_bytes(&atlas[8 + 3], set, 4, "atlas texel 0xFFFFFFFF is");
  expect_bytes(&atlas[8], clear, 4, "atlas texel 0x00FFFFFF is");

  printf("sprite_bytes: %s\n", failures ? "FAILED" : "all checks passed");
  return failures ? 1 : 0;
}
