/* xlat_capture_match's game (tickets 053 and 059), a script written for this project, as ../xlat_capture/script.h:
 *
 * - 20: pad 0 opens the match menu with START; 40: pad 1 joins as player 2; 50 to 80: the third stage, Desert; 90 to 100: one
 *   more player, the computer; 110: pad 0 is pulled out for good, so the computer plays red's two players; 130 to 160: CPU
 *   from EASY to HARD, upstream's computer; 170: one more to the right, which must do nothing and make no sound.
 * - 199: pad 1 starts the match with START, and then stands still: red wins a round, a round and the match. The computer
 *   players start from the number of the picture; from this one they need fewer pictures than from most others.
 * - 4440: START goes on to the match menu, with its tune. The winner's screen takes no press for its first 180 frames.
 * - then the platform asks the program to quit. */
#ifndef XLAT_CAPTURE_MATCH_SCRIPT_H
#define XLAT_CAPTURE_MATCH_SCRIPT_H

#include <stdint.h>

/* The frames the game shows. */
#define CAPTURE_FRAMES 4500u

static inline int capture_script_pad(uint32_t frames, int index, rt_sdl_pad *pad) {
  enum { SQUARE = 3, START = 10, RIGHT = 14, DOWN = 15 };
  static const struct { uint16_t from; uint8_t pad, button; } script[] = {
      {20, 0, START}, {40, 1, SQUARE}, {50, 1, RIGHT}, {70, 1, RIGHT}, {80, 1, DOWN}, {90, 1, RIGHT}, {130, 1, DOWN},
      {140, 1, DOWN}, {150, 1, RIGHT}, {160, 1, RIGHT}, {170, 1, RIGHT}, {199, 1, START},
      {4440, 1, START},
  };
  if (index > 1 || (index == 0 && frames >= 110)) return 0;
  for (unsigned i = 0; i < sizeof script / sizeof script[0]; i++)
    if (script[i].pad == index && frames >= script[i].from && frames < script[i].from + 4u)
      pad->buttons |= 1u << script[i].button;
  return 1;
}

/* rt_nx_host_running's result. */
static inline int capture_script_running(uint32_t frames) {
  return frames < CAPTURE_FRAMES;
}

/* Every file comes as from a slow disk, that long and 50 ns a byte (20 MB/s): the sound must not have a gap, not even at the
 * stage changes. */
#define CAPTURE_SLOW_NS UINT64_C(30000000)

/* Whether frame `frame` is drawn in full: the menu, where the stage's layer is made, and 20 frames up to each checkpoint. The
 * canvases with the sky are made again every 4 frames, so the checkpoints' pictures are as if all were drawn. */
#define CAPTURE_DRAWN
static inline int capture_checkpoint(uint32_t frame);
static inline int capture_drawn(uint32_t frame) {
  if (frame <= 220) return 1;
  for (uint32_t i = 0; i <= 20; i++)
    if (capture_checkpoint(frame + i)) return 1;
  return 0;
}

/* Whether to print frame `frame`: the match menu (120), a won round (1600), the second round (2200), the won match (4240) and
 * the match menu. */
static inline int capture_checkpoint(uint32_t frame) {
  return frame == 120 || frame == 1600 || frame == 2200 || frame == 4240 || frame == CAPTURE_FRAMES;
}

#endif
