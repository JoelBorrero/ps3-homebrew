/* xlat_hydra's game (tickets 060, 061), a script written for this project: the pads and the frames whose hash is printed. It depends only
 * on how many frames SDL_RenderPresent has shown, never on a clock or on how often a pad is read. Shared by
 * tests/switch-host/xlat_hydra/main.c and apps/sdlrender's test build of Hydra Harmonics (tests/switch-ps3-emulator/hydra_frames), so
 * x86-64 and the PS3 play the same game. Included after guest.h (rt_sdl_pad). Buttons are the Switch's, by position
 * (apps/sdlrender/source/padmap.h).
 *
 * - 20: pad 0 joins with Cross on the title; 36: pad 1; 44: pad 2, which is pulled out at 56 and becomes the computer again.
 * - 52: pad 1 presses down in WHO PLAYS?, 1 ROUND; 65: up, 3 ROUNDS again.
 * - 62: NORMAL; 70: pad 1 opens HOW TO PLAY with Triangle, in its colour; 92: back; 98: EASY; 106: START, whose rule is new, so HOW TO
 *   PLAY comes again; 126: Cross starts the round.
 * - 126 to 590: the curtain, the first notes. Pad 0 bites now and then; pad 1, the last head, waits in the lower row and eats a note
 *   (540). 480: pad 2 is in again, and joins in the round with Cross (490).
 * - 600: pad 1 pauses; 612: MUSIC OFF; 624: Cross, which must not bite after the pause; 640: START.
 * - 690: pad 1 is pulled out: the game pauses. 715: it is in again; 725: START takes the head back and goes on. 752: it eats another
 *   note; 772: pad 0 eats a white one, for which it changes places with pad 2.
 * - 840: pause; 852 and 857: SELECT, which ends a match when it comes twice, to WHO PLAYS?; 870: Circle, to the title; after 900
 *   frames SELECT leaves the game. */
#ifndef XLAT_HYDRA_SCRIPT_H
#define XLAT_HYDRA_SCRIPT_H

#include <stdint.h>

/* The frames the game shows. */
#define HYDRA_FRAMES 900u

enum {
  HYDRA_CIRCLE = 0, HYDRA_CROSS = 1, HYDRA_TRIANGLE = 2, HYDRA_SQUARE = 3, HYDRA_START = 10, HYDRA_SELECT = 11,
  HYDRA_LEFT = 12, HYDRA_UP = 13, HYDRA_RIGHT = 14, HYDRA_DOWN = 15
};

/* One button held from frame `from` until before frame `to`; button -1 is the left stick, up. */
typedef struct {
  int16_t from, to;
  int8_t pad, button;
} hydra_input;

/* *pad is all 0 before. */
static inline int hydra_script_pad(uint32_t frames, int index, rt_sdl_pad *pad) {
  static const hydra_input script[] = {
      {20, 24, 0, HYDRA_CROSS},    {36, 40, 1, HYDRA_CROSS},     {44, 48, 2, HYDRA_CROSS},   {62, 65, 0, HYDRA_RIGHT},
      {52, 55, 1, HYDRA_DOWN},     {65, 68, 1, HYDRA_UP},
      {70, 73, 1, HYDRA_TRIANGLE}, {92, 95, 0, HYDRA_CIRCLE},    {98, 101, 0, HYDRA_LEFT},   {106, 109, 0, HYDRA_START},
      {126, 129, 0, HYDRA_CROSS},
      {400, 447, 0, HYDRA_DOWN},   {425, 428, 0, HYDRA_CROSS},   {470, 520, 0, -1},          {500, 503, 0, HYDRA_CROSS},
      {575, 578, 0, HYDRA_CROSS},  {465, 468, 1, HYDRA_CROSS},  {490, 565, 1, HYDRA_DOWN},
      {540, 543, 1, HYDRA_CROSS},  {490, 493, 2, HYDRA_CROSS},   {500, 600, 2, HYDRA_UP},    {575, 578, 2, HYDRA_CROSS},
      {600, 603, 1, HYDRA_START},  {612, 615, 0, HYDRA_SQUARE},  {624, 627, 0, HYDRA_CROSS}, {640, 643, 0, HYDRA_START},
      {650, 690, 0, HYDRA_DOWN},   {665, 668, 0, HYDRA_CROSS},   {725, 728, 1, HYDRA_START}, {752, 755, 1, HYDRA_CROSS},
      {757, 800, 0, HYDRA_DOWN},   {772, 775, 0, HYDRA_CROSS},  {740, 790, 2, HYDRA_DOWN},    {770, 773, 2, HYDRA_CROSS}, {815, 818, 0, HYDRA_CROSS},
      {840, 843, 0, HYDRA_START},  {852, 855, 0, HYDRA_SELECT},  {857, 860, 0, HYDRA_SELECT},  {870, 873, 0, HYDRA_CIRCLE}, {900, 905, 0, HYDRA_SELECT},
  };
  const int n = (int)frames;
  if (index > 2 || (index == 2 && n >= 56 && n < 480) || (index == 1 && n >= 690 && n < 715)) return 0;
  for (unsigned i = 0; i < sizeof script / sizeof script[0]; i++) {
    const hydra_input *s = &script[i];
    if (s->pad != index || n < s->from || n >= s->to) continue;
    if (s->button < 0)
      pad->axis[1] = -32767;
    else
      pad->buttons |= 1u << s->button;
  }
  return 1;
}

/* rt_nx_host_running's result: the game ends by itself; this only ends a run in which it did not. */
static inline int hydra_script_running(uint32_t frames) {
  return frames < HYDRA_FRAMES + 60;
}

/* Whether to print frame `frame`: the title (1, 18), three people (50), two again and 1 ROUND (60), HOW TO PLAY for pad 1 on NORMAL
 * (85), and on EASY (120), the closed curtain with the round's name (130), the curtain (190), play (360, 430, 450, 510), a note eaten
 * (555), play (585), pause (606), MUSIC OFF (620), play (645, 675), a pad out (705), play (735), pad 0 eats a note that swaps heads
 * (780), the swap (805, 818), WHO PLAYS? (860), the title (885). */
static inline int hydra_checkpoint(uint32_t frame) {
  static const uint16_t frames[] = {1,   18,  50,  60,  85,  120, 130, 190, 360, 430, 450, 510, 555,
                                    585, 606, 620, 645, 675, 705, 735, 780, 805, 818, 860, 885};
  for (unsigned i = 0; i < sizeof frames / sizeof frames[0]; i++)
    if (frames[i] == frame) return 1;
  return 0;
}

/* The second run of main.c, which starts with what the first one saved: MUSIC OFF. Until the first press nothing may sound, after MUSIC
 * ON the menus' tune must.
 * - 10: START; 18: MUSIC ON; 26: NORMAL; 34: START, HOW TO PLAY; 42: Cross starts a round; 70: pause; 78 and 82: SELECT; 86: START, and a
 *   round at once: this rule was shown. */
#define HYDRA_KEPT_FRAMES 120u
#define HYDRA_KEPT_PRESS 10u
#define HYDRA_KEPT_ON 24u

static inline int hydra_kept_pad(uint32_t frames, int index, rt_sdl_pad *pad) {
  static const struct { uint16_t from, button; } script[] = {
      {HYDRA_KEPT_PRESS, HYDRA_START}, {18, HYDRA_SQUARE}, {26, HYDRA_RIGHT}, {34, HYDRA_START}, {42, HYDRA_CROSS},
      {70, HYDRA_START}, {78, HYDRA_SELECT}, {82, HYDRA_SELECT}, {86, HYDRA_START}};
  for (unsigned i = 0; i < sizeof script / sizeof script[0]; i++)
    if (index == 0 && frames >= script[i].from && frames < script[i].from + 3u) pad->buttons |= 1u << script[i].button;
  return index == 0;
}

#endif
