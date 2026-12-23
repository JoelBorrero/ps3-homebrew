/* The check of Starfall's picture (ticket 040), written for this project: 960x720 in the middle of 1280x720, black at
 * both sides, also while the screen shakes. Shared by tests/switch-host/xlat_starfall/main.c (and so by
 * xlat_starfall_boss) and apps/sdlrender's test build (tests/switch-ps3-emulator/starfall_frames). */
#ifndef XLAT_STARFALL_PICTURE_H
#define XLAT_STARFALL_PICTURE_H

#include <stdint.h>

/* The pixels of columns x0 to x1 - 1 that are not black. */
static inline uint32_t starfall_lit(const uint8_t *rgba, uint32_t stride, uint32_t x0, uint32_t x1) {
  uint32_t lit = 0;
  for (uint32_t y = 0; y < 720; y++) {
    const uint8_t *p = rgba + (uint64_t)y * stride + x0 * 4;
    for (uint32_t x = x0; x < x1; x++, p += 4) lit += (p[0] | p[1] | p[2]) != 0;
  }
  return lit;
}

/* What the checks print after a frame's hash. */
static inline const char *starfall_picture(const uint8_t *rgba, uint32_t stride) {
  if (starfall_lit(rgba, stride, 0, 160) || starfall_lit(rgba, stride, 1120, 1280))
    return "WRONG: a side bar is not black";
  if (!starfall_lit(rgba, stride, 160, 640)) return "WRONG: the left half is empty";
  if (!starfall_lit(rgba, stride, 640, 1120)) return "WRONG: the right half is empty";
  return "bars black, both halves drawn";
}

#endif
