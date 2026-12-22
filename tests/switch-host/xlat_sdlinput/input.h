/* xlat_sdlinput's pads (ticket 037), a script written for this project. It depends only on how many frames
 * SDL_RenderPresent has shown, never on a clock or on how often a pad is read. Shared by
 * tests/switch-host/xlat_sdlinput/main.c and apps/sdlrender's test build (tests/switch-ps3-emulator/sdlinput_frames),
 * so x86-64 and the PS3 see the same events and draw the same frames. Included after guest.h (rt_sdl_pad).
 *
 * Pad 0, plugged in all along:
 * - frames 2 to 33: buttons 0 to 15 in turn, each down for one frame and up for the next;
 * - 36 to 56: the left stick, slowly right (faster and faster) and up, then let go;
 * - 60 to 69: the right stick in jumps from end to end, then let go;
 * - 100 on: +, held when the program ends.
 * Pad 1 is plugged in at frame 40 and pulled out at 85:
 * - 45 to 49: A; 52 to 62: the left stick jumps to the left;
 * - 74 on: B, ZL and the right stick down, still held when it is pulled out.
 * The program polls nothing at frames 51 and 101 (it waited for an event just before).
 * The platform asks the program to quit once SDLINPUT_FRAMES frames were shown. */
#ifndef XLAT_SDLINPUT_INPUT_H
#define XLAT_SDLINPUT_INPUT_H

#include <stdint.h>

#define SDLINPUT_FRAMES 120u

/* Whether pad index is plugged in once `frames` frames were shown, and its state then, into *pad (all 0 before). */
static inline int sdlinput_script_pad(uint32_t frames, int index, rt_sdl_pad *pad) {
  static const struct {
    int16_t x, y;
  } jumps[5] = {{32767, 0}, {-32767, 0}, {0, 32767}, {0, -32767}, {20000, -20000}}; /* 2 frames each */
  const int n = (int)frames;
  if (index == 0) {
    if (n >= 2 && n < 34 && n % 2 == 0) pad->buttons = 1u << (n - 2) / 2;
    if (n >= 100) pad->buttons = 1u << 10;
    if (n >= 36 && n <= 56) {
      pad->axis[0] = (int16_t)((n - 35) * (n - 35) * 70);
      pad->axis[1] = (int16_t)((n - 35) * -1400);
    }
    if (n >= 60 && n < 70) {
      pad->axis[2] = jumps[(n - 60) / 2].x;
      pad->axis[3] = jumps[(n - 60) / 2].y;
    }
    return 1;
  }
  if (index != 1 || n < 40 || n >= 85) return 0;
  if (n >= 45 && n < 50) pad->buttons = 1u << 0;
  if (n >= 52 && n < 63) pad->axis[0] = -12000;
  if (n >= 74) {
    pad->buttons = 1u << 1 | 1u << 8;
    pad->axis[3] = 25000;
  }
  return 1;
}

/* rt_nx_host_running's result. */
static inline int sdlinput_script_running(uint32_t frames) {
  return frames < SDLINPUT_FRAMES;
}

#endif
