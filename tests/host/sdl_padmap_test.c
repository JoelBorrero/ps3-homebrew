/* Host test for ticket 037's PS3 pad conversion (apps/sdlrender/source/padmap.h): every button, and the sticks' ends,
 * centre and dead zone. The expected values were worked out by hand from docs/sdlrender.md, "Pads and time", and
 * engine/include/engine/input.h. Prints what it checks; exits 0 only when every check passes. */
#include <stdio.h>

#include "../../engine/src/input.c"
#include "../../translator/runtime/guest.h"
#include "../../apps/sdlrender/source/padmap.h"

static int failures;

static void expect(int ok, const char *what) {
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) failures++;
}

static rt_sdl_pad convert(padmap_raw raw) {
  rt_sdl_pad pad = {0xffffffffu, {1, 1, 1, 1}}; /* all of it must be written */
  padmap_convert(&raw, &pad);
  return pad;
}

int main(void) {
  /* PSL1GHT's two button bytes, bit 0 to 7 of the first, then of the second, and the joystick button of each. */
  static const struct {
    const char *name;
    uint8_t d1, d2;
    int button;
  } buttons[16] = {
      {"SELECT is -, button 11", 0x01, 0, 11},      {"L3 is the left stick, button 4", 0x02, 0, 4},
      {"R3 is the right stick, button 5", 0x04, 0, 5}, {"START is +, button 10", 0x08, 0, 10},
      {"up is button 13", 0x10, 0, 13},             {"right is button 14", 0x20, 0, 14},
      {"down is button 15", 0x40, 0, 15},           {"left is button 12", 0x80, 0, 12},
      {"L2 is ZL, button 8", 0, 0x01, 8},           {"R2 is ZR, button 9", 0, 0x02, 9},
      {"L1 is L, button 6", 0, 0x04, 6},            {"R1 is R, button 7", 0, 0x08, 7},
      {"Triangle is X, button 2", 0, 0x10, 2},      {"Circle is A, button 0", 0, 0x20, 0},
      {"Cross is B, button 1", 0, 0x40, 1},         {"Square is Y, button 3", 0, 0x80, 3},
  };
  for (int i = 0; i < 16; i++) {
    padmap_raw raw = PADMAP_REST;
    raw.d1 = buttons[i].d1;
    raw.d2 = buttons[i].d2;
    const rt_sdl_pad pad = convert(raw);
    expect(pad.buttons == 1u << buttons[i].button && !pad.axis[0] && !pad.axis[1] && !pad.axis[2] && !pad.axis[3],
           buttons[i].name);
  }
  expect(convert(PADMAP_REST).buttons == 0, "a pad at rest: no button");
  expect(convert((padmap_raw){0xff, 0xff, 128, 128, 128, 128}).buttons == 0xffff, "all buttons at once");

  /* input_stick: 0 to -1000, 255 to 1000, 104 to 152 to 0. 103: -(1 * 1000 / 104) = -9, and -9 * 32767 / 1000 = -294;
   * 153: 1 * 1000 / 103 = 9, so 294; 64: -(40 * 1000 / 104) = -384, -12582; 200: 48 * 1000 / 103 = 466, 15269. */
  expect(padmap_axis(0) == -32767 && padmap_axis(255) == 32767, "a stick's ends: -32767 and 32767");
  int zero = 1;
  for (int raw = 104; raw <= 152; raw++) zero &= padmap_axis((uint8_t)raw) == 0;
  expect(zero, "the dead zone, 104 to 152, with the centre: 0");
  expect(padmap_axis(103) == -294 && padmap_axis(153) == 294, "just outside it: -294 and 294");
  expect(padmap_axis(64) == -12582 && padmap_axis(200) == 15269, "in between: 64 is -12582, 200 is 15269");
  const rt_sdl_pad pad = convert((padmap_raw){0, 0, 0, 255, 200, 64});
  expect(pad.axis[0] == -32767 && pad.axis[1] == 32767 && pad.axis[2] == 15269 && pad.axis[3] == -12582 && !pad.buttons,
         "axes 0 to 3 are left x, left y, right x, right y; down stays positive");
  return failures ? 1 : 0;
}
