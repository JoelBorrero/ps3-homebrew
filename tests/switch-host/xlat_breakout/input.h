/* xlat_breakout's script (ticket 026), written for this project: the pad's buttons at each padUpdate, the frames
 * whose picture is hashed, and the hash. Shared by tests/switch-host/xlat_breakout/main.c and apps/breakout's test
 * build (BREAKOUT_TEST_FRAMES, tests/switch-ps3-emulator/breakout_frames), so x86-64 and the PS3 run the same
 * frames and print the same lines. It depends only on how many times padUpdate was called and framebufferEnd ran,
 * never on a clock.
 *
 * The patched game reads the pad once per main-loop iteration, before drawing, and runs updateWorld on iterations
 * 0, 3, 6 and so on; frame n is the picture framebufferEnd gets on iteration n - 1. With the script below:
 * - frame 1 is the attract screen (the game starts on the game-over screen);
 * - - (HidNpadButton_Minus) held for iterations 9 to 14 starts a game at iteration 9;
 * - the first ball drops past the paddle (about iteration 120: 2 balls left);
 * - the D-pad's left (iterations 150 to 167) moves the paddle under the second ball, which bounces and breaks a
 *   brick (score 5);
 * - the D-pad's right (iterations 330 to 368) moves the paddle under it again; another brick goes (score 10).
 * The game is in play at frames 150, 300, 450 and 600, and every hashed picture differs from the others. */
#ifndef XLAT_BREAKOUT_INPUT_H
#define XLAT_BREAKOUT_INPUT_H

#include <stddef.h>
#include <stdint.h>

#define BREAKOUT_SCRIPT_FRAMES 600u /* the run's length in frames */
#define BREAKOUT_DUMP_FRAME 300u    /* the frame the reference image shows (tools/breakout-reference.py) */

/* HidNpadButton bits (libnx 4.12.0, switch/services/hid.h). */
#define BREAKOUT_NX_MINUS (UINT64_C(1) << 11)
#define BREAKOUT_NX_LEFT (UINT64_C(1) << 12)
#define BREAKOUT_NX_RIGHT (UINT64_C(1) << 14)

/* The buttons held at padUpdate call `call` (0 for the first). */
static inline uint64_t breakout_script_buttons(uint64_t call) {
  static const struct {
    uint32_t from, to; /* calls from <= call < to */
    uint64_t buttons;
  } script[] = {
      {9, 15, BREAKOUT_NX_MINUS},
      {150, 168, BREAKOUT_NX_LEFT},
      {330, 369, BREAKOUT_NX_RIGHT},
  };
  uint64_t buttons = 0;
  for (size_t i = 0; i < sizeof script / sizeof script[0]; i++)
    if (call >= script[i].from && call < script[i].to) buttons |= script[i].buttons;
  return buttons;
}

/* Whether frame n (1 for the first) is hashed. */
static inline int breakout_checkpoint(uint32_t n) {
  return n == 1 || n == 150 || n == 300 || n == 450 || n == 600;
}

/* FNV-1a 64 of n bytes. */
static inline uint64_t breakout_fnv1a64(const uint8_t *p, size_t n) {
  uint64_t h = UINT64_C(14695981039346656037);
  for (size_t i = 0; i < n; i++) {
    h ^= p[i];
    h *= UINT64_C(1099511628211);
  }
  return h;
}

#endif
