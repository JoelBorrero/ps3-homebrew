/* xlat_fjordrally's game (ticket 062), a script written for this project: the pads and the frames whose hash is printed. It depends only
 * on how many frames SDL_RenderPresent has shown, never on a clock or on how often a pad is read. Shared by
 * tests/switch-host/xlat_fjordrally/main.c and apps/sdlrender's test build of Fjordrally (tests/switch-ps3-emulator/fjordrally_frames), so
 * x86-64 and the PS3 play the same game. Included after guest.h (rt_sdl_pad). Buttons are the Switch's, by position
 * (apps/sdlrender/source/padmap.h).
 *
 * - 20: pad 0 goes up to HOW TO PLAY, opens it (36) and leaves it (46); 66: to the drivers, alone; 74: ready.
 * - 70: pad 1 comes in, so the screen waits; 84: it joins with Cross, takes another driver (92) and is ready (100).
 * - 108: the second track, and back to the first; 122: the race of two. GO! is at 363: both hold Cross early enough for a fast start.
 * - 363 to 620: pad 0 steers, hops and drifts; both burn the turbo; pad 1 drives into a box and uses the north wind (604).
 * - 620: pad 1 is pulled out: the game pauses. 632: START goes on, and the computer drives for player 2. 690: the pad is in again.
 * - 705: pause; 725: MUSIC OFF; 743: MAIN MENU; 770: RIVALS becomes NORMAL; 784: START and SELECT leave the game. */
#ifndef XLAT_FJORDRALLY_SCRIPT_H
#define XLAT_FJORDRALLY_SCRIPT_H

#include <stdint.h>

/* The frames the game shows. */
#define FJORDRALLY_FRAMES 785u

enum {
  FJ_CIRCLE = 0, FJ_CROSS = 1, FJ_L1 = 6, FJ_R1 = 7, FJ_START = 10, FJ_SELECT = 11, FJ_LEFT = 12, FJ_UP = 13, FJ_RIGHT = 14, FJ_DOWN = 15
};

/* One button held from frame `from` until before frame `to`. */
typedef struct {
  int16_t from, to;
  int8_t pad, button;
} fj_input;

/* *pad is all 0 before. */
static inline int fj_script_pad(uint32_t frames, int index, rt_sdl_pad *pad) {
  static const fj_input script[] = {
      {20, 23, 0, FJ_UP},      {28, 31, 0, FJ_UP},      {36, 39, 0, FJ_CROSS},   {46, 49, 0, FJ_CIRCLE},  {54, 57, 0, FJ_DOWN},
      {60, 63, 0, FJ_DOWN},    {66, 69, 0, FJ_CROSS},   {74, 77, 0, FJ_CROSS},   {84, 87, 1, FJ_CROSS},   {92, 95, 1, FJ_RIGHT},
      {100, 103, 1, FJ_CROSS}, {108, 111, 0, FJ_RIGHT}, {116, 119, 0, FJ_LEFT},  {122, 125, 0, FJ_CROSS},
      {314, 620, 0, FJ_CROSS}, {390, 412, 0, FJ_RIGHT}, {400, 418, 0, FJ_R1},    {420, 470, 0, FJ_L1},    {450, 456, 0, FJ_LEFT},
      {480, 488, 0, FJ_LEFT},  {522, 528, 0, FJ_RIGHT}, {604, 607, 1, FJ_CIRCLE},
      {324, 705, 1, FJ_CROSS}, {386, 404, 1, FJ_RIGHT}, {410, 460, 1, FJ_L1},    {436, 444, 1, FJ_RIGHT},
      {632, 635, 0, FJ_START}, {636, 705, 0, FJ_CROSS},
      {705, 708, 0, FJ_START}, {713, 716, 0, FJ_DOWN},  {719, 722, 0, FJ_DOWN},  {725, 728, 0, FJ_CROSS}, {737, 740, 0, FJ_DOWN},
      {743, 746, 0, FJ_CROSS}, {756, 759, 0, FJ_DOWN},  {763, 766, 0, FJ_DOWN},  {770, 773, 0, FJ_RIGHT},
      {784, 795, 0, FJ_START}, {784, 795, 0, FJ_SELECT},
  };
  const int n = (int)frames;
  if (index > 1 || (index == 1 && (n < 70 || (n >= 620 && n < 690)))) return 0;
  for (unsigned i = 0; i < sizeof script / sizeof script[0]; i++)
    if (script[i].pad == index && n >= script[i].from && n < script[i].to) pad->buttons |= 1u << script[i].button;
  return 1;
}

/* rt_nx_host_running's result: the game ends by itself; this only ends a run in which it did not. */
static inline int fj_script_running(uint32_t frames) {
  return frames < FJORDRALLY_FRAMES + 60;
}

/* Whether to print frame `frame`: loading (1), the title (12), HOW TO PLAY (42), the title (52), P2: CROSS TO JOIN (80), two drivers
 * (98), the first track (106), the second (114), 3 (200), 1 (310), GO! (366), the race (395 to 530), a box (548), an item that rolls
 * (570), the item (602), used (608), the race (618), CONTROLLER OFF (628), the computer drives (660), the race (702), pause (712), MUSIC
 * OFF (732), the title (752), NORMAL (780). */
static inline int fj_checkpoint(uint32_t frame) {
  static const uint16_t frames[] = {1,   12,  42,  52,  80,  98,  106, 114, 200, 310, 366, 395, 415, 440,
                                    470, 500, 530, 548, 570, 602, 608, 618, 628, 660, 702, 712, 732, 752, 780};
  for (unsigned i = 0; i < sizeof frames / sizeof frames[0]; i++)
    if (frames[i] == frame) return 1;
  return 0;
}

/* The second run of main.c, which starts with what the first one saved: MUSIC OFF and NORMAL. Until the first press nothing may sound,
 * after MUSIC ON the title's tune must.
 * - 20, 28, 36: down to MUSIC; 44: ON. */
#define FJORDRALLY_KEPT_FRAMES 120u
#define FJORDRALLY_KEPT_PRESS 20u
#define FJORDRALLY_KEPT_ON 60u

static inline int fj_kept_pad(uint32_t frames, int index, rt_sdl_pad *pad) {
  static const struct { uint16_t from, button; } script[] = {{FJORDRALLY_KEPT_PRESS, FJ_DOWN}, {28, FJ_DOWN}, {36, FJ_DOWN}, {44, FJ_CROSS}};
  for (unsigned i = 0; i < sizeof script / sizeof script[0]; i++)
    if (index == 0 && frames >= script[i].from && frames < script[i].from + 3u) pad->buttons |= 1u << script[i].button;
  return index == 0;
}

#endif
