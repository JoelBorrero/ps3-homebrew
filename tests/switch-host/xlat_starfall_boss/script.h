/* xlat_starfall_boss's game (ticket 040), a script written for this project, as ../xlat_starfall/script.h but on pad 0
 * only and on the host only. Included after guest.h (rt_sdl_pad). Buttons are the Switch's, by position: B is the PS3's
 * Cross, L is L1, ZL is L2, + START and - SELECT; L and ZL work in the developer build only.
 *
 * - 10: START; 20: L1, to the boss wave; 30: L2, invulnerable.
 * - 40 to 2100: fires, while the ship follows the boss in two positions. Phase 2 starts at about 850, phase 3 at about
 *   1430; the boss is beaten at about 2050.
 * - 2100: L2 again: the next wave hits the ship three times. It dies at 2656; START in the pause that follows (2690)
 *   does nothing.
 * - about 2730: GAME OVER, a new high score, the fanfare and then the funeral march. 2760: SELECT does nothing here.
 * - 2860: START, back to the title. 2890: SELECT quits.
 *
 * The second game (041, starfall_title_only) shows the title 60 times, and SELECT quits. */
#ifndef XLAT_STARFALL_BOSS_SCRIPT_H
#define XLAT_STARFALL_BOSS_SCRIPT_H

#include <stdint.h>

#define STARFALL_TITLE 60 /* the title's frame that is compared */

static int starfall_title_only; /* whether this process plays the second game */

static inline int starfall_script_pad(uint32_t frames, int index, rt_sdl_pad *pad) {
  enum { B = 1, L = 6, ZL = 8, PLUS = 10, MINUS = 11, UP = 13, DOWN = 15 };
  static const struct {
    int16_t from, to;
    int8_t button;
  } script[] = {
      {10, 15, PLUS},     {20, 25, L},        {30, 35, ZL},       {40, 2100, B},      {180, 196, DOWN},
      {438, 458, UP},     {591, 611, DOWN},   {815, 835, UP},     {918, 938, DOWN},   {1083, 1103, UP},
      {1186, 1206, DOWN}, {1351, 1371, UP},   {1442, 1462, DOWN}, {1556, 1576, UP},   {1628, 1648, DOWN},
      {1742, 1762, UP},   {1814, 1834, DOWN}, {1928, 1948, UP},   {2000, 2020, DOWN}, {2100, 2105, ZL},
      {2690, 2695, PLUS}, {2760, 2765, MINUS}, {2860, 2865, PLUS}, {2890, 2895, MINUS},
  };
  const int n = (int)frames;
  if (index != 0) return 0;
  if (starfall_title_only) {
    if (n >= STARFALL_TITLE && n < STARFALL_TITLE + 5) pad->buttons = 1u << MINUS;
    return 1;
  }
  for (unsigned i = 0; i < sizeof script / sizeof script[0]; i++)
    if (n >= script[i].from && n < script[i].to) pad->buttons |= 1u << script[i].button;
  return 1;
}

/* rt_nx_host_running's result: the script quits with SELECT; this only ends a game that did not. */
static inline int starfall_script_running(uint32_t frames) {
  return frames < 3000;
}

static inline int starfall_checkpoint(uint32_t frame) {
  static const uint16_t frames[] = {60, 260, 700, 1000, 1700, 2075, 2110, 2130, 2400, 2675, 2700, 2740, 2850, 2880};
  for (unsigned i = 0; i < sizeof frames / sizeof frames[0]; i++)
    if (frames[i] == frame) return 1;
  return 0;
}

#endif
