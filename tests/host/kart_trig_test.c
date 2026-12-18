/* Host test for the kart race's sine table (game/kart/src/trig_table.c, written by tools/kart-trig.py): every entry
 * is within 1 unit (1/65536) of sin(2 pi i / 1024) * 65536 from the C library, and kart_sin and kart_cos read it as
 * game/kart/include/kart/trig.h says (exact values at the quarter turns, cos a quarter turn on). Prints one line per
 * failure and a summary; exits 0 only when every check passes. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>

#include "../../game/kart/src/trig_table.c"

static int failures, checks;

static void expect(int ok, const char *what, int i) {
  checks++;
  if (!ok) {
    failures++;
    printf("FAIL %s (%d)\n", what, i);
  }
}

int main(void) {
  const double two_pi = 6.283185307179586476925286766559;
  for (int i = 0; i < KART_TRIG_SIZE; i++) {
    const double want = sin(two_pi * i / KART_TRIG_SIZE) * 65536.0;
    expect(fabs((double)kart_sin_table[i] - want) <= 1.0, "table entry within 1 unit of sin", i);
    expect(kart_sin_table[i] >= -65536 && kart_sin_table[i] <= 65536, "table entry within -1 .. 1", i);
  }
  for (int a = 0; a < 65536; a += 37) {
    expect(kart_sin((uint16_t)a) == kart_sin_table[a / 64], "kart_sin reads entry a / 64", a);
    expect(kart_cos((uint16_t)a) == kart_sin_table[((a + 16384) % 65536) / 64], "kart_cos is a quarter turn on", a);
  }
  expect(kart_sin(0) == 0 && kart_cos(0) == 65536, "angle 0", 0);
  expect(kart_sin(16384) == 65536 && kart_cos(16384) == 0, "a quarter turn", 16384);
  expect(kart_sin(32768) == 0 && kart_cos(32768) == -65536, "a half turn", 32768);
  expect(kart_sin(49152) == -65536 && kart_cos(49152) == 0, "three quarters", 49152);
  printf("kart_trig: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
