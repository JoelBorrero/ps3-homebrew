/* xlat_capture's game (ticket 053), a script written for this project: the pads and the frames whose hash is printed. It
 * depends only on how many frames SDL_RenderPresent has shown, never on a clock or on how often a pad is read. Shared by
 * tests/switch-host/xlat_capture/main.c and apps/sdlrender's test build of Capture the Flag
 * (tests/switch-ps3-emulator/capture_frames), so x86-64 and the PS3 play the same game. Included after guest.h
 * (rt_sdl_pad). Buttons are the Switch's, by position (apps/sdlrender/source/padmap.h).
 *
 * - 20: pad 0 opens the match menu with START; 40: pad 1 joins as player 2 with Cross, which must not start the match.
 * - 66: TEAMS puts pad 1 in player 1's team, as player 3; 78 to 85: stick up, and PLAYERS below the number of people, so pad 1
 *   is player 2 again; 88 to 95: TEAMS again; 98 to 105: the stage before the first, Factory; 110: START.
 * - 112 to 330: 3, 2, 1, GO. Players 1 and 3 run, jump, dash and attack; the computer is player 2.
 * - 450: pad 2 takes player 2 over and goes on playing it.
 * - 560: pad 1 pauses; CONTROLS, Circle back; CREDITS (640), Circle back; Circle resumes (690).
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
      {20, 24, 0, START, -1, 0},     {40, 44, 1, CROSS, -1, 0},    {50, 54, 0, DOWN, -1, 0},
      {58, 62, 0, DOWN, -1, 0},      {66, 70, 0, RIGHT, -1, 0},     {78, 81, 0, 0, 1, -32767},
      {83, 86, 0, LEFT, -1, 0},      {88, 91, 0, DOWN, -1, 0},      {93, 96, 0, RIGHT, -1, 0},
      {98, 101, 0, DOWN, -1, 0},     {103, 106, 0, LEFT, -1, 0},    {110, 114, 0, START, -1, 0},   {335, 400, 0, RIGHT, -1, 0},
      {345, 365, 0, CROSS, -1, 0},   {375, 379, 0, CROSS, -1, 0},   {385, 389, 0, CIRCLE, -1, 0},
      {400, 550, 0, LEFT, -1, 0},    {405, 409, 0, SQUARE, -1, 0},  {430, 450, 0, CROSS, -1, 0},
      {460, 464, 0, R1, -1, 0},      {500, 520, 0, CROSS, -1, 0},   {335, 420, 1, 0, 0, -32767},
      {350, 370, 1, CROSS, -1, 0},   {420, 540, 1, 0, 0, 20000},    {440, 444, 1, SQUARE, -1, 0},
      {470, 490, 1, CROSS, -1, 0},   {450, 470, 2, CROSS, -1, 0},   {452, 540, 2, RIGHT, -1, 0},
      {490, 510, 2, CROSS, -1, 0},   {560, 564, 1, START, -1, 0},   {580, 584, 0, DOWN, -1, 0},
      {590, 594, 0, CROSS, -1, 0},   {610, 618, 0, CIRCLE, -1, 0},  {624, 626, 0, DOWN, -1, 0},
      {630, 632, 0, DOWN, -1, 0},    {640, 644, 0, CROSS, -1, 0},   {665, 669, 1, CIRCLE, -1, 0},
      {690, 694, 2, CIRCLE, -1, 0},  {695, 720, 2, LEFT, -1, 0},    {745, 749, 0, CROSS, -1, 0},
      {800, 804, 2, CROSS, -1, 0},   {806, 846, 2, LEFT, -1, 0},    {850, 854, 0, START, -1, 0},
      {858, 862, 0, UP, -1, 0},      {870, 874, 0, CROSS, -1, 0},   {889, 895, 0, SELECT, -1, 0},
  };
  const int n = (int)frames;
  if (index > 2 || (index == 2 && n >= 720 && n < 780)) return 0;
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

/* Whether to print frame `frame`: the title (1), the match menu (30, 45), the teams changed (75), one player less (87), the
 * picture that changes the stage (104) and a later one (108), 3 (150), GO (330), play (380, 408, 462, 530), pause (570),
 * CONTROLS (600), pause (620), CREDITS (650), play (710), a pad out (735), the computer's play (790), the pad's again (840),
 * pause (865) and the title (880). */
static inline int capture_checkpoint(uint32_t frame) {
  static const uint16_t frames[] = {1,   30,  45,  75,  87,  104, 108, 150, 330, 380, 408, 462,
                                    530, 570, 600, 620, 650, 710, 735, 790, 840, 865, 880};
  for (unsigned i = 0; i < sizeof frames / sizeof frames[0]; i++)
    if (frames[i] == frame) return 1;
  return 0;
}

#endif
