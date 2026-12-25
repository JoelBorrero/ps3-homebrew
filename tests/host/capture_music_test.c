/* Host test for ticket 056's ports/capture/adpcm.h, the form of Capture the Flag's tunes: codes with known samples, which were
 * worked out by hand from the IMA ADPCM rules, the limits at both ends, the end of a tune and its start again, and what is not
 * a tune. Prints what it checks; exits 0 only when every check passes. */
#include <stdio.h>

#include "../../ports/capture/adpcm.h"

static int failures;

static void expect(int ok, const char *what)
{
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  failures += !ok;
}

/* The same, for what is no line of its own: prints only what is wrong. */
static void also(int ok, const char *what)
{
  if (!ok)
    expect(0, what);
}

/* FNV-1a over numbers, each as 4 bytes, the lowest first. */
static uint32_t mix(uint32_t h, int v)
{
  for (int i = 0; i < 32; i += 8)
    h = (h ^ ((uint32_t)v >> i & 255)) * 16777619u;
  return h;
}

int main(void)
{
  Adpcm a = {0};
  /* From sample 0 and step 7: code 7 adds 7/8 + 7 + 3 + 1 = 11 and goes 8 steps up, to 16. Code 15 there takes 2 + 16 + 8 + 4 = 30
   * away, and goes on to step 34. Code 0 adds 4 and goes one down, to 31. Code 8 takes 3 away. */
  expect(adpcm_decode(&a, 7) == 11 && adpcm_step(a.index) == 16, "7: 0 to 11, step 7 to 16");
  expect(adpcm_decode(&a, 15) == -19 && adpcm_step(a.index) == 34, "15: 11 to -19, step 16 to 34");
  expect(adpcm_decode(&a, 0) == -15 && adpcm_step(a.index) == 31, "0: -19 to -15, step 34 to 31");
  expect(adpcm_decode(&a, 8) == -18 && adpcm_step(a.index) == 28, "8: -15 to -18, step 31 to 28");
  /* Again from the start: code 5 adds 0 + 7 + 1 and goes 4 steps up, to 11; code 6 there adds 1 + 11 + 5 and goes 6 up, to 19. */
  a = (Adpcm){0};
  also(adpcm_decode(&a, 5) == 8 && adpcm_step(a.index) == 11, "5: 0 to 8, step 7 to 11");
  also(adpcm_decode(&a, 6) == 25 && adpcm_step(a.index) == 19, "6: 8 to 25, step 11 to 19");

  a = (Adpcm){0};
  for (int i = 0; i < 40; i++)
    adpcm_decode(&a, 7);
  expect(a.value == 32767 && a.index == 88, "code 7 again and again stops at 32767, step 32767");
  for (int i = 0; i < 40; i++)
    adpcm_decode(&a, 15);
  expect(a.value == -32768 && a.index == 88, "code 15 again and again stops at -32768");
  for (int i = 0; i < 100; i++)
    adpcm_decode(&a, 0);
  expect(a.index == 0 && adpcm_step(a.index) == 7, "code 0 again and again stops at step 7");

  uint32_t h = 2166136261u;
  for (int i = 0; i < 89; i++)
    h = mix(h, adpcm_step(i));
  printf("the 89 steps: %08x\n", (unsigned)h);

  /* 6 samples: the codes 7 15 0 8 4 3. */
  uint8_t file[11] = {'M', 'U', 'S', 'C', 6, 0, 0, 0, 0xf7, 0x80, 0x34};
  int first[6], same = 1;
  expect(adpcm_open(&a, file, sizeof file) && a.count == 6, "a file of 6 samples");
  for (int i = 0; i < 6; i++)
    first[i] = adpcm_next(&a);
  printf("its samples: %d %d %d %d %d %d\n", first[0], first[1], first[2], first[3], first[4], first[5]);
  expect(first[0] == 11 && first[1] == -19 && first[2] == -15 && first[3] == -18, "the low half of a byte comes first");
  for (int n = 0; n < 3; n++)
    for (int i = 0; i < 6; i++)
      same &= adpcm_next(&a) == first[i];
  expect(same, "after the end it starts again, three times the same");
  adpcm_next(&a);
  adpcm_rewind(&a);
  expect(adpcm_next(&a) == first[0], "back to the start from the middle");

  expect(!adpcm_open(&a, file, 10), "a byte is missing: not a tune");
  expect(!adpcm_open(&a, file, 7) && !adpcm_open(&a, file, 0), "a cut head: not a tune");
  uint8_t longer[12] = {0};
  memcpy(longer, file, sizeof file);
  also(!adpcm_open(&a, longer, sizeof longer), "a byte too many: not a tune");
  for (int i = 5; i < 8; i++) {
    file[i] = 1;
    also(!adpcm_open(&a, file, sizeof file), "a length with a 1 in an upper byte: not a tune");
    file[i] = 0;
  }
  file[4] = 0;
  expect(!adpcm_open(&a, file, 8), "no samples: not a tune");
  file[4] = 5;
  expect(!adpcm_open(&a, file, sizeof file) && !adpcm_open(&a, file, 10), "an odd number of samples: not a tune");
  file[4] = 6;
  file[0] = 'm';
  expect(!adpcm_open(&a, file, sizeof file), "another name: not a tune");
  return failures != 0;
}
