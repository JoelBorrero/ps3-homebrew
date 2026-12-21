/* xlat_sdlrender's checkpoints (ticket 034), written for this project: the frames whose picture is hashed, and the
 * hash. Shared by tests/switch-host/xlat_sdlrender/main.c and apps/sdlrender's test build
 * (tests/switch-ps3-emulator/sdlrender_frames), so x86-64 and the PS3 print the same lines. Frame n (1 for the first)
 * is the picture the n-th SDL_RenderPresent hands to the framebuffer hook; tests/switch/sdlrender draws 120. */
#ifndef XLAT_SDLRENDER_FRAMES_H
#define XLAT_SDLRENDER_FRAMES_H

#include <stddef.h>
#include <stdint.h>

#define SDLRENDER_FRAMES 120u /* the frames tests/switch/sdlrender draws (its SDLRENDER_TEST_FRAMES) */

/* Whether frame n is hashed. */
static inline int sdlrender_checkpoint(uint32_t n) {
  return n == 1 || n == 2 || n == 30 || n == 60 || n == 120;
}

/* FNV-1a 64 of n bytes. */
static inline uint64_t sdlrender_fnv1a64(const uint8_t *p, size_t n) {
  uint64_t h = UINT64_C(14695981039346656037);
  for (size_t i = 0; i < n; i++) {
    h ^= p[i];
    h *= UINT64_C(1099511628211);
  }
  return h;
}

#endif
