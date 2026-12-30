/* xlat_capture's game (ticket 053), a script written for this project: the pads and the frames whose hash is printed. It
 * depends only on how many frames SDL_RenderPresent has shown, never on a clock or on how often a pad is read. Shared by
 * tests/switch-host/xlat_capture/main.c and apps/sdlrender's test build of Capture the Flag
 * (tests/switch-ps3-emulator/capture_frames), so x86-64 and the PS3 play the same game. Included after guest.h
 * (rt_sdl_pad). Buttons are the Switch's, by position (apps/sdlrender/source/padmap.h).
 *
 * - 20: pad 0 opens the match menu with START; 40: pad 1 joins as player 2 with Cross, which must not start the match; 46: pad 2
 *   joins as player 3.
 * - 66: TEAMS puts pad 1 in player 1's team, as player 3, and pad 2 in the other; 74: pad 2 is pulled out. 78 to 85: stick up, and
 *   PLAYERS below the number of people, so pad 1 is player 2 again; 88 to 95: TEAMS again; 97 to 100: CPU from EASY to NORMAL (059);
 *   101 to 105: the stage before the first, Factory, which must keep NORMAL; 110: START, which saves it.
 * - 112 to 330: 3, 2, 1, GO. Players 1 and 3 run, jump, dash and attack; the computer is player 2.
 * - 440: pad 2 is in again; 450: it takes player 2 over from the computer and goes on playing it.
 * - 560: pad 1 pauses; CONTROLS, Circle back; CREDITS (640), Circle back; MUSIC OFF (680); Circle
 *   resumes (690). The rest has no music, the title at the end neither.
 * - 720: pad 2 is pulled out: the game pauses. 745: RESUME, the computer plays player 2.
 * - 780: pad 2 is in again; 800: it takes player 2 back with Cross, and goes left.
 * - 850: pause, QUIT TO TITLE (870); after 889 frames SELECT leaves the game. */
#ifndef XLAT_CAPTURE_SCRIPT_H
#define XLAT_CAPTURE_SCRIPT_H

#include <stdint.h>

/* The frames the game shows. */
#define CAPTURE_FRAMES 889u

/* One button or stick held from frame `from` until before frame `to`. axis is -1 for a button. */
typedef struct {
  int16_t from, to;
  int8_t pad, button, axis;
  int16_t value;
} capture_input;

/* *pad is all 0 before. */
static inline int capture_script_pad(uint32_t frames, int index, rt_sdl_pad *pad) {
  enum { CIRCLE = 0, CROSS = 1, SQUARE = 3, R1 = 7, START = 10, SELECT = 11, LEFT = 12, UP = 13, RIGHT = 14, DOWN = 15 };
  static const capture_input script[] = {
      {20, 24, 0, START, -1, 0},     {40, 44, 1, CROSS, -1, 0},    {46, 50, 2, SQUARE, -1, 0},   {50, 54, 0, DOWN, -1, 0},
      {58, 62, 0, DOWN, -1, 0},      {66, 70, 0, RIGHT, -1, 0},     {78, 81, 0, 0, 1, -32767},
      {83, 86, 0, LEFT, -1, 0},      {88, 91, 0, DOWN, -1, 0},      {93, 96, 0, RIGHT, -1, 0},
      {97, 99, 0, DOWN, -1, 0},      {99, 101, 0, RIGHT, -1, 0},
      {101, 103, 0, DOWN, -1, 0},    {103, 106, 0, LEFT, -1, 0},    {110, 114, 0, START, -1, 0},   {335, 400, 0, RIGHT, -1, 0},
      {345, 365, 0, CROSS, -1, 0},   {375, 379, 0, CROSS, -1, 0},   {385, 389, 0, CIRCLE, -1, 0},
      {400, 550, 0, LEFT, -1, 0},    {405, 409, 0, SQUARE, -1, 0},  {430, 450, 0, CROSS, -1, 0},
      {460, 464, 0, R1, -1, 0},      {500, 520, 0, CROSS, -1, 0},   {335, 420, 1, 0, 0, -32767},
      {350, 370, 1, CROSS, -1, 0},   {420, 540, 1, 0, 0, 20000},    {440, 444, 1, SQUARE, -1, 0},
      {470, 490, 1, CROSS, -1, 0},   {450, 470, 2, CROSS, -1, 0},   {452, 540, 2, RIGHT, -1, 0},
      {490, 510, 2, CROSS, -1, 0},   {560, 564, 1, START, -1, 0},   {580, 584, 0, DOWN, -1, 0},
      {590, 594, 0, CROSS, -1, 0},   {610, 618, 0, CIRCLE, -1, 0},  {624, 626, 0, DOWN, -1, 0},
      {630, 632, 0, DOWN, -1, 0},    {636, 638, 0, DOWN, -1, 0},    {640, 644, 0, CROSS, -1, 0},   {665, 669, 1, CIRCLE, -1, 0},
      {674, 677, 0, UP, -1, 0},      {680, 683, 2, CROSS, -1, 0},
      {690, 694, 2, CIRCLE, -1, 0},  {695, 720, 2, LEFT, -1, 0},    {745, 749, 0, CROSS, -1, 0},
      {800, 804, 2, CROSS, -1, 0},   {806, 846, 2, LEFT, -1, 0},    {850, 854, 0, START, -1, 0},
      {858, 862, 0, UP, -1, 0},      {870, 874, 0, CROSS, -1, 0},   {889, 895, 0, SELECT, -1, 0},
  };
  const int n = (int)frames;
  if (index > 2 || (index == 2 && ((n >= 74 && n < 440) || (n >= 720 && n < 780)))) return 0;
  for (unsigned i = 0; i < sizeof script / sizeof script[0]; i++) {
    const capture_input *s = &script[i];
    if (s->pad != index || n < s->from || n >= s->to) continue;
    if (s->axis >= 0)
      pad->axis[s->axis] = s->value;
    else
      pad->buttons |= 1u << s->button;
  }
  return 1;
}

/* rt_nx_host_running's result: the game ends by itself; this only ends a run in which it did not. */
static inline int capture_script_running(uint32_t frames) {
  return frames < CAPTURE_FRAMES + 60;
}

/* Whether to print frame `frame`: the title (1), the match menu (30, 45), three people (60), the teams changed (72), one player less (87), the
 * picture that changes TEAMS (94), the one that changes the stage (104) and a later one (108), 3 (150), GO (330), play (380, 408,
 * 462, 530), pause (570), CONTROLS (600), pause (620), CREDITS (650), MUSIC OFF (686), play (710), a pad out (735), the computer's play (790), the pad's again (840),
 * pause (865) and the title (880). */
static inline int capture_checkpoint(uint32_t frame) {
  static const uint16_t frames[] = {1,   30,  45,  60,  72,  87,  94,  104, 108, 150, 330, 380, 408,
                                    462, 530, 570, 600, 620, 650, 686, 710, 735, 790, 840, 865, 880};
  for (unsigned i = 0; i < sizeof frames / sizeof frames[0]; i++)
    if (frames[i] == frame) return 1;
  return 0;
}

/* The second run of ../xlat_capture/main.c, which starts with what the first one saved: MUSIC OFF, and NORMAL. Until the first press nothing may
 * sound, after MUSIC ON the music must, and all its sound together has the hash CAPTURE_KEPT_HASH.
 * - 20: START; 28: another stage, which must not turn the music on; 31: up to the last row, CPU; 34: one step right, from
 *   NORMAL to HARD; 36: START, which saves it; 46: START pauses the countdown; 70: MUSIC ON, the
 *   fourth line; 100: START goes on.
 * - 340: a pause in play; 364: MUSIC OFF; 382: MUSIC ON, and the tune goes on where it stopped; 404: RESTART.
 * - 660: a pause in play; 674: QUIT TO TITLE, with the menu tune. */
#define CAPTURE_KEPT_FRAMES 750u
#define CAPTURE_KEPT_HASH UINT64_C(0xcb8757b362f30439)
#define CAPTURE_KEPT_PRESS 20u
#define CAPTURE_KEPT_ON 90u

static inline int capture_kept_pad(uint32_t frames, int index, rt_sdl_pad *pad) {
  enum { CROSS = 1, START = 10, UP = 13, RIGHT = 14, DOWN = 15 };
  static const struct { uint16_t from, button; } script[] = {
      {CAPTURE_KEPT_PRESS, START}, {28, RIGHT}, {31, UP}, {34, RIGHT}, {36, START}, {46, START}, {52, DOWN}, {58, DOWN},
      {64, DOWN}, {70, CROSS}, {100, START}, {340, START}, {346, DOWN}, {352, DOWN}, {358, DOWN}, {364, CROSS}, {382, CROSS},
      {398, UP}, {404, CROSS}, {660, START}, {668, UP}, {674, CROSS}};
  for (unsigned i = 0; i < sizeof script / sizeof script[0]; i++)
    if (index == 0 && frames >= script[i].from && frames < script[i].from + 3u) pad->buttons |= 1u << script[i].button;
  return index == 0;
}

/* The third run: the kept level is broken, so it is EASY.
 * - 20: START; 28: up to the last row, CPU; 34: left, which must stay EASY; 40: right, to NORMAL; 46: START, which saves NORMAL.
 * - 56: START pauses the countdown; 62: up to QUIT TO TITLE; 68: Cross; 76: START, and the row is still CPU; 82: left, to EASY; 88: START,
 *   which must save EASY. */
#define CAPTURE_BROKEN_FRAMES 100u

static inline int capture_broken_pad(uint32_t frames, int index, rt_sdl_pad *pad) {
  enum { CROSS = 1, START = 10, LEFT = 12, UP = 13, RIGHT = 14 };
  static const struct { uint16_t from, button; } script[] = {
      {20, START}, {28, UP}, {34, LEFT}, {40, RIGHT}, {46, START}, {56, START}, {62, UP}, {68, CROSS}, {76, START}, {82, LEFT}, {88, START}};
  for (unsigned i = 0; i < sizeof script / sizeof script[0]; i++)
    if (index == 0 && frames >= script[i].from && frames < script[i].from + 3u) pad->buttons |= 1u << script[i].button;
  return index == 0;
}

#endif
