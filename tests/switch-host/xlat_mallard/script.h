/* xlat_mallard's game (ticket 063), a script written for this project: the pads and the frames whose hash is printed. It depends only on
 * how many frames SDL_RenderPresent has shown, never on a clock or on how often a pad is read. Shared by
 * tests/switch-host/xlat_mallard/main.c and apps/sdlrender's test build of Mallard (tests/switch-ps3-emulator/mallard_frames), so x86-64
 * and the PS3 play the same game. Included after guest.h (rt_sdl_pad). Buttons are the Switch's, by position
 * (apps/sdlrender/source/padmap.h).
 *
 * - 10: pad 0 joins with Cross on the title; 16: pad 1. 26: Triangle, HOW TO PLAY; 33: Cross, back; 38: START, and a round at once.
 * - 60 to 92: pad 0 walks beside a snowman, with the stick and the D-pad; 100 to 170: pad 1 runs there from the other side. About 218: GO.
 * - 224 and 256: pad 0 slaps the snowman twice, 2 points; 272: pad 1 slaps the other duck and takes one of them.
 * - 290: pad 1 is pulled out: the game pauses. 304: it is in again; 308: MUSIC OFF; 312: Cross takes the duck back; 324: START.
 * - 328: pad 1 runs away; 338: it slaps and touches nothing, and stands until about 376.
 * - 372: pause; 378 and 384: SELECT twice, to WHO PLAYS?; 392: Circle, to the title; 420: SELECT leaves the game. */
#ifndef XLAT_MALLARD_SCRIPT_H
#define XLAT_MALLARD_SCRIPT_H

#include <stdint.h>

/* The frames the game shows. */
#define MALLARD_FRAMES 420u

enum {
  MALLARD_CIRCLE = 0, MALLARD_CROSS = 1, MALLARD_TRIANGLE = 2, MALLARD_SQUARE = 3, MALLARD_START = 10, MALLARD_SELECT = 11,
  MALLARD_LEFT = 12, MALLARD_UP = 13, MALLARD_RIGHT = 14, MALLARD_DOWN = 15
};

/* One button held from frame `from` until before frame `to`; button -1 is the left stick, to the right. */
typedef struct {
  int16_t from, to;
  int8_t pad, button;
} mallard_input;

/* *pad is all 0 before. */
static inline int mallard_script_pad(uint32_t frames, int index, rt_sdl_pad *pad) {
  static const mallard_input script[] = {
      {10, 13, 0, MALLARD_CROSS},    {16, 19, 1, MALLARD_CROSS},    {26, 29, 0, MALLARD_TRIANGLE}, {33, 36, 0, MALLARD_CROSS},
      {38, 41, 0, MALLARD_START},
      {60, 80, 0, -1},               {90, 92, 0, MALLARD_UP},       {100, 170, 1, MALLARD_LEFT},   {100, 170, 1, MALLARD_SQUARE},
      {100, 105, 1, MALLARD_DOWN},   {224, 227, 0, MALLARD_CROSS},  {256, 259, 0, MALLARD_CROSS},  {272, 275, 1, MALLARD_CROSS},
      {308, 311, 0, MALLARD_SQUARE}, {312, 315, 1, MALLARD_CROSS},  {324, 327, 0, MALLARD_START},  {328, 336, 1, MALLARD_RIGHT},
      {328, 336, 1, MALLARD_CIRCLE}, {338, 341, 1, MALLARD_CROSS},  {372, 375, 0, MALLARD_START},  {378, 381, 0, MALLARD_SELECT},
      {384, 387, 0, MALLARD_SELECT}, {392, 395, 0, MALLARD_CIRCLE}, {420, 425, 0, MALLARD_SELECT},
  };
  const int n = (int)frames;
  if (index > 1 || (index == 1 && n >= 290 && n < 304)) return 0;
  for (unsigned i = 0; i < sizeof script / sizeof script[0]; i++) {
    const mallard_input *s = &script[i];
    if (s->pad != index || n < s->from || n >= s->to) continue;
    if (s->button < 0)
      pad->axis[0] = 32767;
    else
      pad->buttons |= 1u << s->button;
  }
  return 1;
}

/* rt_nx_host_running's result: the game ends by itself; this only ends a run in which it did not. */
static inline int mallard_script_running(uint32_t frames) {
  return frames < MALLARD_FRAMES + 60;
}

/* Whether to print frame `frame`: WHO PLAYS? with two people (20), HOW TO PLAY (32), the countdown (210), the broken snowman (229), the
 * second slap and +2 (262), the slapped duck and -1 (278), a pad out (296), MUSIC OFF (318), a miss (360), the title (400). */
static inline int mallard_checkpoint(uint32_t frame) {
  static const uint16_t frames[] = {20, 32, 210, 229, 262, 278, 296, 318, 360, 400};
  for (unsigned i = 0; i < sizeof frames / sizeof frames[0]; i++)
    if (frames[i] == frame) return 1;
  return 0;
}

/* The second run of main.c, which starts with what the first one saved: MUSIC OFF. Until the first press nothing may sound, after MUSIC
 * ON the menus' tune must.
 * - 10: START; 18: MUSIC ON; 26: NORMAL; 34: START, HOW TO PLAY; 68: Cross starts a round, now that its buttons are there; 102: pause; 110
 *   and 114: SELECT; 118: START, and a round at once: HOW TO PLAY was shown. */
#define MALLARD_KEPT_FRAMES 150u
#define MALLARD_KEPT_PRESS 10u
#define MALLARD_KEPT_ON 24u

static inline int mallard_kept_pad(uint32_t frames, int index, rt_sdl_pad *pad) {
  static const struct { uint16_t from, button; } script[] = {
      {MALLARD_KEPT_PRESS, MALLARD_START}, {18, MALLARD_SQUARE}, {26, MALLARD_RIGHT}, {34, MALLARD_START}, {68, MALLARD_CROSS},
      {102, MALLARD_START}, {110, MALLARD_SELECT}, {114, MALLARD_SELECT}, {118, MALLARD_START}};
  for (unsigned i = 0; i < sizeof script / sizeof script[0]; i++)
    if (index == 0 && frames >= script[i].from && frames < script[i].from + 3u) pad->buttons |= 1u << script[i].button;
  return index == 0;
}

#endif
