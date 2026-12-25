/* Big-endian test for engine/src/mixer.c: on the PS3's byte order the blips, a mix and the loops give the same values as on
 * the host (the checksums of tests/host/mixer_test.c, taken over int16_t values and float bit patterns, never
 * memory images), and an output float in memory is big-endian, the order the audio port reads. Prints what it
 * checks; exits 0 only when all pass. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../../engine/src/mixer.c"

/* The same fixed values as tests/host/mixer_test.c. */
#define BLIP_X_SUM 0xd0a78d72u
#define BLIP_O_SUM 0x10551cbfu
#define MIX_SUM 0x0ec758f8u
#define LOOP_SUM 0x4d86a967u

static int failures;

static void check(int ok, const char *what, uint32_t got) {
  printf("%s %s: %08x\n", ok ? "ok  " : "FAIL", what, (unsigned)got);
  if (!ok) failures++;
}

static uint32_t fnv_byte(uint32_t h, uint32_t b) { return (h ^ (b & 0xffu)) * 16777619u; }

static uint32_t sum_samples(const int16_t *s, uint32_t n) {
  uint32_t h = 2166136261u;
  for (uint32_t i = 0; i < n; i++) {
    const uint32_t v = (uint16_t)s[i];
    h = fnv_byte(fnv_byte(h, v), v >> 8);
  }
  return h;
}

static int16_t blip_x[7200], blip_o[12000];

/* As mix_sum in tests/host/mixer_test.c. */
static uint32_t mix_sum(void) {
  static float block[2 * 256];
  struct mixer m;
  uint32_t h = 2166136261u;
  mixer_init(&m);
  mixer_play(&m, blip_x, 7200, 160, -192);
  for (int b = 0; b < 200 && (b < 10 || m.finished < 2); b++) {
    if (b == 10) mixer_play(&m, blip_o, 12000, 160, 192);
    mixer_render(&m, block, 256);
    for (uint32_t i = 0; i < 2 * 256; i++) {
      uint32_t v;
      memcpy(&v, &block[i], 4);
      for (int k = 0; k < 4; k++) h = fnv_byte(h, v >> (8 * k));
    }
  }
  return h;
}

static int16_t triangle[200];

/* Three loops that change pitch, gain and pan in the middle of a glide, and a blip. As loop_sum in tests/host/mixer_test.c. */
static uint32_t loop_sum(void) {
  static float block[2 * 256];
  struct mixer m;
  uint32_t h = 2166136261u;
  mixer_init(&m);
  mixer_play(&m, blip_x, 7200, 160, -192);
  mixer_loop_start(&m, 0, triangle, 200, 65536);
  mixer_loop_start(&m, 4, blip_o, 12000, 30000);
  mixer_loop_start(&m, 9, blip_x, 7200, 262144);
  for (int b = 0; b < 120; b++) {
    mixer_loop_set(&m, 0, 40000 + 1777 * b, (b * 37) % 257, (b * 71) % 513 - 256);
    if (b % 3 == 0) mixer_loop_set(&m, 4, 90000 - 501 * b, (b * 11) % 200, 77);
    if (b % 7 == 0) mixer_loop_set(&m, 9, 262144 - 999 * b, b % 2 != 0 ? 0 : 91, -33);
    mixer_render(&m, block, 256);
    for (uint32_t i = 0; i < 2 * 256; i++) {
      uint32_t v;
      memcpy(&v, &block[i], 4);
      for (int k = 0; k < 4; k++) h = fnv_byte(h, v >> (8 * k));
    }
  }
  return h;
}

int main(void) {
  synth_blip(blip_x, 7200, 48000, 880, 440);
  synth_blip(blip_o, 12000, 48000, 220, 110);
  check(blip_x[0] == 16000 && (blip_x[7199] == 2 || blip_x[7199] == -2),
        "high blip first sample 16000, last +-2",
        (uint32_t)(uint16_t)blip_x[0]);
  uint32_t h = sum_samples(blip_x, 7200);
  check(h == BLIP_X_SUM, "high blip checksum", h);
  h = sum_samples(blip_o, 12000);
  check(h == BLIP_O_SUM, "low blip checksum", h);
  h = mix_sum();
  check(h == MIX_SUM, "mix checksum", h);
  for (int i = 0; i < 200; i++) triangle[i] = (int16_t)(160 * (i < 50 ? i : i < 150 ? 100 - i : i - 200));
  h = loop_sum();
  check(h == LOOP_SUM, "loops checksum", h);

  /* One sample of 16,384 at gain 256, pan -256: left is 16384 * 256 / 2^23 = 0.5, in memory 3f 00 00 00. */
  static const int16_t half[1] = {16384};
  static const unsigned char want[4] = {0x3f, 0x00, 0x00, 0x00};
  float out[2];
  unsigned char got[4];
  struct mixer m;
  mixer_init(&m);
  mixer_play(&m, half, 1, 256, -256);
  mixer_render(&m, out, 1);
  memcpy(got, &out[0], 4);
  check(memcmp(got, want, 4) == 0 && out[1] == 0.0f, "0.5f in memory, first bytes first",
        (uint32_t)got[0] << 24 | (uint32_t)got[1] << 16 | (uint32_t)got[2] << 8 | got[3]);

  printf("mixer_bytes: %s\n", failures ? "FAILED" : "all checks passed");
  return failures ? 1 : 0;
}
