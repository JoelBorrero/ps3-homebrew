/* Sine and cosine for the kart race from a committed table (game/kart/src/trig_table.c, written by
 * tools/kart-trig.py and checked against sin by tests/host/kart_trig_test.c). Angles are uint16_t, 65536 units per
 * turn; values are Q16.16 (-65536 to 65536). Integers only.
 * Byte order: plain integers in the machine's own order. */
#ifndef KART_TRIG_H
#define KART_TRIG_H

#include <stdint.h>

#define KART_TRIG_SIZE 1024 /* table entries per turn: entry i is round(sin(2 pi i / 1024) * 65536) */
#define KART_QUARTER_TURN 16384

extern const int32_t kart_sin_table[KART_TRIG_SIZE];

/* The table entry at or below angle a (a / 64). */
static inline int32_t kart_sin(uint16_t a) {
  return kart_sin_table[a >> 6];
}

static inline int32_t kart_cos(uint16_t a) {
  return kart_sin((uint16_t)(a + KART_QUARTER_TURN));
}

#endif
