/* Controller input: button edges, pending presses for a fixed-step loop, and analog sticks (engine/src/input.c).
 * Portable C11, integers only. The PS3 back end (engine/ps3/extra/pad.c) feeds it the pad's raw values.
 * Byte order: plain integers in the machine's own order; the pad's two button bytes are taken as values. */
#ifndef ENGINE_INPUT_H
#define ENGINE_INPUT_H

#include <stdint.h>

#define INPUT_PLAYERS 4

/* One bit per button in struct input_player's masks. */
#define INPUT_UP (1u << 0)
#define INPUT_DOWN (1u << 1)
#define INPUT_LEFT (1u << 2)
#define INPUT_RIGHT (1u << 3)
#define INPUT_CROSS (1u << 4)
#define INPUT_CIRCLE (1u << 5)
#define INPUT_SQUARE (1u << 6)
#define INPUT_TRIANGLE (1u << 7)
#define INPUT_L1 (1u << 8)
#define INPUT_R1 (1u << 9)
#define INPUT_L2 (1u << 10)
#define INPUT_R2 (1u << 11)
#define INPUT_L3 (1u << 12)
#define INPUT_R3 (1u << 13)
#define INPUT_START (1u << 14)
#define INPUT_SELECT (1u << 15)
#define INPUT_BUTTONS 16

/* One player's pad. held: the buttons down at the last update; pressed and released: that update's edges;
 * pending_pressed and pending_released: every edge since the last input_take. Sticks are -1000 to 1000 (x right,
 * y down positive, as the pad reports them), 0 in the dead zone. Zero it (or {0}) before the first update. */
struct input_player {
  int connected;
  uint16_t held, pressed, released;
  int16_t lx, ly, rx, ry;
  uint16_t pending_pressed, pending_released;
};

/* Takes one sample of a pad: buttons is a mask of INPUT_* bits, the sticks are the pad's raw 0 to 255 (128 is the
 * centre). Sets pressed = buttons & ~old held and released = old held & ~buttons, ORs them into the pending masks,
 * and stores the sticks through input_stick. A pad that is not connected (connected == 0) has held 0 and sticks 0
 * and makes no edges at all: pulled out with a button held, it fires no release; plugged in with a button held, it
 * fires the press at its first connected update. Does nothing when p is NULL. */
void input_update(struct input_player *p, int connected, uint16_t buttons, uint8_t lx, uint8_t ly, uint8_t rx,
                  uint8_t ry);

/* A raw stick value (0 to 255, centre 128) to -1000 to 1000: 104 to 152 is 0 (the dead zone); raw >= 153 gives
 * (raw - 152) * 1000 / 103, raw <= 103 gives -((104 - raw) * 1000 / 104), C integer division. 0 gives -1000,
 * 255 gives 1000. */
int16_t input_stick(uint8_t raw);

/* PSL1GHT's two digital button bytes to INPUT_* bits: d1 is the low byte of padData.button[2] (bit 0 SELECT, then
 * L3, R3, START, UP, RIGHT, DOWN, bit 7 LEFT), d2 the low byte of button[3] (bit 0 L2, then R2, L1, R1, TRIANGLE,
 * CIRCLE, CROSS, bit 7 SQUARE). */
uint16_t input_from_pad(uint8_t d1, uint8_t d2);

/* Hands over the pending edges (every press and release since the last call) and clears them. The logic step that
 * runs first after a frame's update calls it, so a press read on a frame that runs no step reaches the next step.
 * pressed or released may be NULL (that mask is still cleared). */
void input_take(struct input_player *p, uint16_t *pressed, uint16_t *released);

#endif
