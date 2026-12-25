/* xlat_sdlwindow's run (ticket 048), written for this project: the frames whose picture is hashed, and the end. Shared by
 * tests/switch-host/xlat_sdlwindow/main.c and apps/sdlrender's test build (tests/switch-ps3-emulator/sdlwindow_frames), so
 * x86-64 and the PS3 print the same lines. Included after guest.h (rt_sdl_pad). */
#ifndef XLAT_SDLWINDOW_SCRIPT_H
#define XLAT_SDLWINDOW_SCRIPT_H

#include <stdint.h>

#define SDLWINDOW_PART 15u /* the program's QUICK: the frames of each of its six windows in its first round, played here */
#define SDLWINDOW_FRAMES (6u * SDLWINDOW_PART)
/* The frames that are only a clear and a copy in a 1280x720 window: the third part. */
#define SDLWINDOW_PICTURES SDLWINDOW_PART

/* The program needs no pad. */
static inline int sdlwindow_script_pad(uint32_t frames, int index, rt_sdl_pad *pad) {
  (void)frames;
  (void)index;
  (void)pad;
  return 0;
}

/* rt_nx_host_running's result once `frames` frames were shown. */
static inline int sdlwindow_script_running(uint32_t frames) {
  return frames < SDLWINDOW_FRAMES;
}

/* Whether frame n is hashed: each part's first two and its last. */
static inline int sdlwindow_checkpoint(uint32_t n) {
  return n % SDLWINDOW_PART <= 2;
}

#endif
