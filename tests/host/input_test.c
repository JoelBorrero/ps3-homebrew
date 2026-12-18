/* Host test for engine/src/input.c: the stick mapping at the dead-zone edges and the ends, every bit of
 * input_from_pad, button edges, a pad pulled out and plugged in with a button held, and the pending masks a
 * fixed-step loop takes (a press read on a frame that runs no logic step reaches the next step). Prints one line
 * per failure and a summary; exits 0 only when every check passes. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../../engine/src/input.c"

static int failures, checks;

static void expect(int ok, const char *what) {
  checks++;
  if (!ok) {
    failures++;
    printf("FAIL %s\n", what);
  }
}

static void sticks(void) {
  static const struct {
    uint8_t raw;
    int16_t want;
  } cases[] = {{0, -1000}, {1, -990}, {103, -9}, {104, 0}, {128, 0}, {152, 0}, {153, 9}, {254, 990}, {255, 1000}};
  for (size_t i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    const int16_t got = input_stick(cases[i].raw);
    checks++;
    if (got != cases[i].want) {
      failures++;
      printf("FAIL input_stick(%u) is %d, not %d\n", (unsigned)cases[i].raw, got, cases[i].want);
    }
  }
  /* Monotonic over the whole range, and 0 exactly on 104 to 152. */
  int ok = 1;
  for (int raw = 1; raw < 256; raw++) {
    if (input_stick((uint8_t)raw) < input_stick((uint8_t)(raw - 1))) ok = 0;
    if ((raw >= 104 && raw <= 152) != (input_stick((uint8_t)raw) == 0)) ok = 0;
  }
  expect(ok, "input_stick rises with raw and is 0 exactly on 104 to 152");
}

static void pad_bits(void) {
  static const uint16_t d1[8] = {INPUT_SELECT, INPUT_L3, INPUT_R3, INPUT_START,
                                 INPUT_UP,     INPUT_RIGHT, INPUT_DOWN, INPUT_LEFT};
  static const uint16_t d2[8] = {INPUT_L2,       INPUT_R2,     INPUT_L1,    INPUT_R1,
                                 INPUT_TRIANGLE, INPUT_CIRCLE, INPUT_CROSS, INPUT_SQUARE};
  for (int i = 0; i < 8; i++) {
    checks += 2;
    if (input_from_pad((uint8_t)(1u << i), 0) != d1[i]) {
      failures++;
      printf("FAIL input_from_pad: bit %d of button[2] gives %04x, not %04x\n", i,
             (unsigned)input_from_pad((uint8_t)(1u << i), 0), (unsigned)d1[i]);
    }
    if (input_from_pad(0, (uint8_t)(1u << i)) != d2[i]) {
      failures++;
      printf("FAIL input_from_pad: bit %d of button[3] gives %04x, not %04x\n", i,
             (unsigned)input_from_pad(0, (uint8_t)(1u << i)), (unsigned)d2[i]);
    }
  }
  expect(input_from_pad(0, 0) == 0, "input_from_pad(0, 0) is 0");
  expect(input_from_pad(0xff, 0xff) == 0xffff, "input_from_pad(0xff, 0xff) is every button");
  /* PSL1GHT's PAD_CTRL_* values, written out. */
  expect(input_from_pad(1u << 7, 0) == INPUT_LEFT && input_from_pad(1u << 4, 0) == INPUT_UP &&
             input_from_pad(0, 1u << 6) == INPUT_CROSS && input_from_pad(0, 1u << 5) == INPUT_CIRCLE,
         "PAD_CTRL_LEFT, UP, CROSS and CIRCLE map to their buttons");
}

static void edges(void) {
  struct input_player p;
  memset(&p, 0, sizeof p);
  input_update(&p, 1, 0, 128, 128, 128, 128);
  expect(p.connected == 1 && p.held == 0 && p.pressed == 0 && p.released == 0, "a connected pad at rest has no edges");
  expect(p.lx == 0 && p.ly == 0 && p.rx == 0 && p.ry == 0, "sticks at 128 are 0");
  input_update(&p, 1, INPUT_CROSS | INPUT_UP, 0, 255, 128, 200);
  expect(p.held == (INPUT_CROSS | INPUT_UP) && p.pressed == (INPUT_CROSS | INPUT_UP) && p.released == 0,
         "pressing X and UP gives their presses");
  expect(p.lx == -1000 && p.ly == 1000 && p.rx == 0 && p.ry == input_stick(200), "the sticks are stored per axis");
  input_update(&p, 1, INPUT_CROSS | INPUT_UP, 128, 128, 128, 128);
  expect(p.pressed == 0 && p.released == 0, "holding gives no edges");
  input_update(&p, 1, INPUT_CROSS | INPUT_CIRCLE, 128, 128, 128, 128);
  expect(p.pressed == INPUT_CIRCLE && p.released == INPUT_UP && p.held == (INPUT_CROSS | INPUT_CIRCLE),
         "a press and a release in the same update");

  /* Pulled out with X held: no release, nothing held, sticks 0. */
  input_update(&p, 1, INPUT_CROSS, 0, 0, 0, 0);
  input_update(&p, 0, INPUT_CROSS, 0, 0, 0, 0);
  expect(p.connected == 0 && p.held == 0 && p.pressed == 0 && p.released == 0, "a pad pulled out fires no release");
  expect(p.lx == 0 && p.ly == 0 && p.rx == 0 && p.ry == 0, "a pad pulled out has its sticks at 0");
  input_update(&p, 0, 0, 0, 0, 0, 0);
  expect(p.held == 0 && p.pressed == 0 && p.released == 0, "a pad not connected makes no edges");
  /* Plugged in with X held: X's press. */
  input_update(&p, 1, INPUT_CROSS, 128, 128, 128, 128);
  expect(p.connected == 1 && p.pressed == INPUT_CROSS && p.released == 0, "a pad plugged in with X held fires X's press");

  input_update(NULL, 1, INPUT_CROSS, 0, 0, 0, 0); /* must not crash */
  expect(1, "input_update(NULL) returns");
}

static void pending(void) {
  struct input_player p;
  uint16_t pressed = 0xffff, released = 0xffff;
  memset(&p, 0, sizeof p);
  input_update(&p, 1, 0, 128, 128, 128, 128);
  input_take(&p, &pressed, &released);
  expect(pressed == 0 && released == 0, "nothing pending at rest");

  /* Frame 1 runs no logic step: X is pressed. Frame 2: X is released, then a step runs and takes both edges. */
  input_update(&p, 1, INPUT_CROSS, 128, 128, 128, 128);
  input_update(&p, 1, 0, 128, 128, 128, 128);
  expect(p.pressed == 0 && p.released == INPUT_CROSS, "frame 2's own edges are only the release");
  input_take(&p, &pressed, &released);
  expect(pressed == INPUT_CROSS && released == INPUT_CROSS,
         "a press on a frame that ran no step reaches the next step, with the release");
  input_take(&p, &pressed, &released);
  expect(pressed == 0 && released == 0, "taking clears the pending masks (a second step that frame sees nothing)");

  /* Pending edges survive a disconnect until taken. */
  input_update(&p, 1, INPUT_START, 128, 128, 128, 128);
  input_update(&p, 0, 0, 128, 128, 128, 128);
  input_take(&p, &pressed, NULL);
  expect(pressed == INPUT_START, "a press taken after the pad was pulled out is still handed over");
  input_take(&p, NULL, &released);
  expect(released == 0, "input_take clears the mask it was not asked for");
  input_take(NULL, &pressed, &released); /* must not crash */
}

int main(void) {
  sticks();
  pad_bits();
  edges();
  pending();
  printf("input_test: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
