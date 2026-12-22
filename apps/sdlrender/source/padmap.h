/* A PS3 pad as the SDL2 wrappers' pad hook gives it (ticket 037; docs/sdlrender.md, "Pads and time"). No PS3 calls, so
 * tests/host/sdl_padmap_test.c tests it on the host. Included after translator/runtime/guest.h (rt_sdl_pad); needs
 * engine/src/input.c. Byte order: plain integers in the machine's own order; the pad's bytes are taken as values. */
#ifndef SDLRENDER_PADMAP_H
#define SDLRENDER_PADMAP_H

#include <stdint.h>

#include "engine/input.h"

/* What is kept of a pad's data: the low bytes of button[2] and button[3], and the raw sticks (128 is the centre). */
typedef struct {
  uint8_t d1, d2, lx, ly, rx, ry;
} padmap_raw;

#define PADMAP_REST ((padmap_raw){0, 0, 128, 128, 128, 128})

/* A raw stick value on an axis of -32767 to 32767, 0 in the engine's dead zone (input_stick). */
static inline int16_t padmap_axis(uint8_t raw) {
  return (int16_t)((int32_t)input_stick(raw) * 32767 / 1000);
}

/* Buttons by position: Circle is the Switch's A, Cross B, Triangle X and Square Y. */
static inline void padmap_convert(const padmap_raw *raw, rt_sdl_pad *pad) {
  static const uint16_t from[16] = {/* the PS3 button of each Switch button, A to down */
                                    INPUT_CIRCLE, INPUT_CROSS,  INPUT_TRIANGLE, INPUT_SQUARE, INPUT_L3,   INPUT_R3,
                                    INPUT_L1,     INPUT_R1,     INPUT_L2,       INPUT_R2,     INPUT_START, INPUT_SELECT,
                                    INPUT_LEFT,   INPUT_UP,     INPUT_RIGHT,    INPUT_DOWN};
  const uint16_t held = input_from_pad(raw->d1, raw->d2);
  pad->buttons = 0;
  for (int b = 0; b < 16; b++)
    if (held & from[b]) pad->buttons |= 1u << b;
  pad->axis[0] = padmap_axis(raw->lx);
  pad->axis[1] = padmap_axis(raw->ly);
  pad->axis[2] = padmap_axis(raw->rx);
  pad->axis[3] = padmap_axis(raw->ry);
}

#endif
