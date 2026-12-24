/* xlat_sdlcolours's run (ticket 042), written for this project: the frames whose picture is hashed, and the end. Shared by
 * tests/switch-host/xlat_sdlcolours/main.c and apps/sdlrender's test build (tests/switch-ps3-emulator/sdlcolours_frames),
 * so x86-64 and the PS3 print the same lines. Included after guest.h (rt_sdl_pad). */
#ifndef XLAT_SDLCOLOURS_SCRIPT_H
#define XLAT_SDLCOLOURS_SCRIPT_H

#include <stdint.h>

#define SDLCOLOURS_FRAMES 400u
/* The frames that are only a clear and a copy: 1 to 180, and 361 to 400. The others have the white square too. */
#define SDLCOLOURS_PICTURES 220u

/* The program needs no pad. */
static inline int sdlcolours_script_pad(uint32_t frames, int index, rt_sdl_pad *pad) {
  (void)frames;
  (void)index;
  (void)pad;
  return 0;
}

/* rt_nx_host_running's result once `frames` frames were shown. */
static inline int sdlcolours_script_running(uint32_t frames) {
  return frames < SDLCOLOURS_FRAMES;
}

/* Whether frame n is hashed: some of each kind, with the last and the first at each change. */
static inline int sdlcolours_checkpoint(uint32_t n) {
  return n == 1 || n == 2 || n == 90 || n == 180 || n == 181 || n == 270 || n == 360 || n == 361 || n == SDLCOLOURS_FRAMES;
}

#endif
