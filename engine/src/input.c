/* Controller input; see engine/include/engine/input.h. Portable C11, integers only.
 * Byte order: plain integers in the machine's own order. */
#include "engine/input.h"

#include <stddef.h>

int16_t input_stick(uint8_t raw) {
  if (raw >= 153) return (int16_t)(((int32_t)raw - 152) * 1000 / 103);
  if (raw <= 103) return (int16_t)(-((104 - (int32_t)raw) * 1000 / 104));
  return 0;
}

void input_update(struct input_player *p, int connected, uint16_t buttons, uint8_t lx, uint8_t ly, uint8_t rx,
                  uint8_t ry) {
  if (p == NULL) return;
  if (!connected) {
    p->connected = 0;
    p->held = 0;
    p->pressed = 0;
    p->released = 0;
    p->lx = p->ly = p->rx = p->ry = 0;
    return;
  }
  const uint16_t old = p->held;
  p->connected = 1;
  p->pressed = (uint16_t)(buttons & ~old);
  p->released = (uint16_t)(old & ~buttons);
  p->held = buttons;
  p->pending_pressed = (uint16_t)(p->pending_pressed | p->pressed);
  p->pending_released = (uint16_t)(p->pending_released | p->released);
  p->lx = input_stick(lx);
  p->ly = input_stick(ly);
  p->rx = input_stick(rx);
  p->ry = input_stick(ry);
}

uint16_t input_from_pad(uint8_t d1, uint8_t d2) {
  /* Bit i of d1, then bit i of d2, to its INPUT_* bit. */
  static const uint16_t from_d1[8] = {INPUT_SELECT, INPUT_L3, INPUT_R3, INPUT_START,
                                      INPUT_UP,     INPUT_RIGHT, INPUT_DOWN, INPUT_LEFT};
  static const uint16_t from_d2[8] = {INPUT_L2,       INPUT_R2,     INPUT_L1,    INPUT_R1,
                                      INPUT_TRIANGLE, INPUT_CIRCLE, INPUT_CROSS, INPUT_SQUARE};
  uint16_t b = 0;
  for (int i = 0; i < 8; i++) {
    if (d1 & (1u << i)) b = (uint16_t)(b | from_d1[i]);
    if (d2 & (1u << i)) b = (uint16_t)(b | from_d2[i]);
  }
  return b;
}

void input_take(struct input_player *p, uint16_t *pressed, uint16_t *released) {
  if (p == NULL) return;
  if (pressed != NULL) *pressed = p->pending_pressed;
  if (released != NULL) *released = p->pending_released;
  p->pending_pressed = 0;
  p->pending_released = 0;
}
