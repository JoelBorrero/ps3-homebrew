/* xlat_starfall's game (ticket 040), a script written for this project: the pads, the frames whose hash is printed and
 * the end. It depends only on how many frames SDL_RenderPresent has shown, never on a clock or on how often a pad is
 * read. Shared by tests/switch-host/xlat_starfall/main.c and apps/sdlrender's test build of Starfall
 * (tests/switch-ps3-emulator/starfall_frames), so x86-64 and the PS3 play the same game. Included after guest.h
 * (rt_sdl_pad). Buttons are the Switch's, by position (apps/sdlrender/source/padmap.h): B is the PS3's Cross, A Circle,
 * + START.
 *
 * - 60: pad 1 starts the game with START.
 * - 90 on: pad 0 fires with Cross; pad 1 holds Circle from 240, so the ship goes on firing while pad 0 lets go (260 to
 *   280), and pad 0 goes on when pad 1 lets go (330).
 * - 95 to 160: up (pad 0's D-pad), down (pad 1's stick), right (pad 0's D-pad), left (pad 1's stick).
 * - 285: pad 0 pauses; 310: pad 1 resumes.
 * - about 220 and 400: two enemies are shot. 480: down again, into the third's way, which hits the ship at 668.
 * - the platform asks the program to quit after 779 frames; the game shows one more. */
#ifndef XLAT_STARFALL_SCRIPT_H
#define XLAT_STARFALL_SCRIPT_H

#include <stdint.h>

/* The frames the game shows. */
#define STARFALL_FRAMES 780u

/* One button or stick held from frame `from` until before frame `to`. axis is -1 for a button. */
typedef struct {
  int16_t from, to;
  int8_t pad, button, axis;
  int16_t value;
} starfall_input;

/* Pad `index` is always plugged in for 0 and 1. *pad is all 0 before. */
static inline int starfall_script_pad(uint32_t frames, int index, rt_sdl_pad *pad) {
  enum { A = 0, B = 1, PLUS = 10, UP = 13, RIGHT = 14, DOWN = 15 };
  static const starfall_input script[] = {
      {60, 65, 1, PLUS, -1, 0},       {90, 260, 0, B, -1, 0},     {95, 110, 0, UP, -1, 0},
      {110, 133, 1, 0, 1, 32767},     {140, 150, 0, RIGHT, -1, 0}, {150, 160, 1, 0, 0, -32767},
      {240, 330, 1, A, -1, 0},        {280, 400, 0, B, -1, 0},    {285, 290, 0, PLUS, -1, 0},
      {310, 315, 1, PLUS, -1, 0},     {480, 494, 0, DOWN, -1, 0},
  };
  const int n = (int)frames;
  for (unsigned i = 0; i < sizeof script / sizeof script[0]; i++) {
    const starfall_input *s = &script[i];
    if (s->pad != index || n < s->from || n >= s->to) continue;
    if (s->axis >= 0)
      pad->axis[s->axis] = s->value;
    else
      pad->buttons |= 1u << s->button;
  }
  return index == 0 || index == 1;
}

/* rt_nx_host_running's result. */
static inline int starfall_script_running(uint32_t frames) {
  return frames < STARFALL_FRAMES - 1;
}

/* Whether to print frame `frame`: the title (1, 60), up (105), right (145), a hit enemy's explosion (225, 404), paused
 * (300), the screen shake (669, down and right; 671, up and left), after it (740) and the last. */
static inline int starfall_checkpoint(uint32_t frame) {
  static const uint16_t frames[] = {1, 60, 105, 145, 225, 300, 404, 669, 671, 740, STARFALL_FRAMES};
  for (unsigned i = 0; i < sizeof frames / sizeof frames[0]; i++)
    if (frames[i] == frame) return 1;
  return 0;
}

#endif
