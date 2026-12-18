/* Host test for engine/src/mixer.c: synth_blip's shape and fixed checksums, the mixer's gains, pan, clamping, voice
 * allocation and finishing, rendering 0 frames, and the audio ring's block arithmetic (the wrap, a full ring, an
 * underrun, the app's simulated read index). The checksums are the same in tests/big-endian/mixer_bytes.c, so both
 * byte orders give the same samples and floats. Prints one line per failure and a summary; exits 0 only when every
 * check passes. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../../engine/src/mixer.c"

/* Fixed values, also in tests/big-endian/mixer_bytes.c. */
#define BLIP_X_SUM 0xd0a78d72u /* 7,200 samples, 880 to 440 Hz at 48,000 Hz */
#define BLIP_O_SUM 0x10551cbfu /* 12,000 samples, 220 to 110 Hz */
#define MIX_SUM 0x0ec758f8u    /* both blips, see mix_sum */

static int failures, checks;

static void expect(int ok, const char *what) {
  checks++;
  if (!ok) {
    failures++;
    printf("FAIL %s\n", what);
  }
}

/* FNV-1a over values, never memory images: each int16_t as its low then high byte, each output float's bit pattern
 * (read into a uint32_t) as its four bytes from the lowest. */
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

/* The app's sounds mixed: X on the left at 160 with pan -192, O 10 blocks (53 ms) later at 160 with pan 192, rendered in blocks
 * of 256 frames until both finish (57 blocks, 14,592 frames: O starts at block 10 and lasts 46.9 blocks). */
static uint32_t mix_sum(uint32_t *frames_out, uint32_t *finished) {
  static float block[2 * 256];
  struct mixer m;
  uint32_t h = 2166136261u, frames = 0;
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
    frames += 256;
  }
  *frames_out = frames;
  *finished = m.finished;
  return h;
}

static void blips(void) {
  synth_blip(blip_x, 7200, 48000, 880, 440);
  synth_blip(blip_o, 12000, 48000, 220, 110);
  expect(blip_x[0] == SYNTH_BLIP_AMPLITUDE && blip_o[0] == SYNTH_BLIP_AMPLITUDE, "a blip starts at +amplitude");
  int within = 1, fades = 1;
  unsigned flips = 0;
  for (uint32_t i = 0; i < 7200; i++) {
    const int32_t a = blip_x[i] < 0 ? -blip_x[i] : blip_x[i];
    if (a > SYNTH_BLIP_AMPLITUDE || a != SYNTH_BLIP_AMPLITUDE * (int32_t)(7200 - i) / 7200) within = 0;
    if (i > 0 && a > (blip_x[i - 1] < 0 ? -blip_x[i - 1] : blip_x[i - 1])) fades = 0;
    if (i > 0 && (blip_x[i] < 0) != (blip_x[i - 1] < 0)) flips++;
  }
  expect(within && fades, "the high blip's amplitude fades linearly from 16,000");
  /* 880 to 440 Hz over 0.15 s: 99 cycles, about 198 sign changes. */
  checks++;
  if (flips < 196 || flips > 199) {
    failures++;
    printf("FAIL the high blip changes sign %u times, not about 198\n", flips);
  }
  int16_t again[7200];
  synth_blip(again, 7200, 48000, 880, 440);
  expect(memcmp(again, blip_x, sizeof again) == 0, "synth_blip gives the same samples twice");
  /* Above half the rate is taken as half the rate: alternate samples. */
  int16_t hi[4];
  synth_blip(hi, 4, 8, 100, 100);
  expect(hi[0] > 0 && hi[1] < 0 && hi[2] > 0 && hi[3] < 0, "a frequency above rate / 2 is taken as rate / 2");
  synth_blip(NULL, 4, 8, 1, 1);
  synth_blip(hi, 4, 0, 1, 1);
  expect(1, "synth_blip with NULL or rate 0 returns");

  const uint32_t sx = sum_samples(blip_x, 7200), so = sum_samples(blip_o, 12000);
  printf("blip sums %08x %08x\n", (unsigned)sx, (unsigned)so);
  expect(sx == BLIP_X_SUM, "the high blip's checksum");
  expect(so == BLIP_O_SUM, "the low blip's checksum");
}

static void mixing(void) {
  static int16_t ones[16], tops[16], bottoms[16], quiet[16];
  float out[2 * 16];
  struct mixer m;
  for (int i = 0; i < 16; i++) {
    ones[i] = 1000;
    tops[i] = 32767;
    bottoms[i] = -32768;
    quiet[i] = 0;
  }

  /* Gains and pan. */
  mixer_init(&m);
  expect(mixer_play(&m, ones, 1, 256, 0) == 0, "the first voice is 0");
  mixer_render(&m, out, 1);
  expect(out[0] == 128000.0f / 8388608.0f && out[1] == 128000.0f / 8388608.0f, "gain 256, pan 0: half each side");
  expect(m.finished == 1 && m.voices[0].samples == NULL, "a voice is freed when its last sample is mixed");
  mixer_play(&m, ones, 1, 160, -192);
  mixer_render(&m, out, 1);
  expect(out[0] == 140000.0f / 8388608.0f && out[1] == 20000.0f / 8388608.0f, "gain 160, pan -192: 140 and 20");
  mixer_play(&m, ones, 1, 256, 256);
  mixer_render(&m, out, 1);
  expect(out[0] == 0.0f && out[1] == 256000.0f / 8388608.0f, "pan 256 is all right");

  /* Clamping: 8 voices at full scale. */
  mixer_init(&m);
  for (int i = 0; i < 8; i++) mixer_play(&m, tops, 2, 256, -256);
  mixer_render(&m, out, 2);
  expect(out[0] == 32767.0f / 32768.0f && out[1] == 0.0f, "8 voices at +full scale clamp at 32767 / 32768");
  for (int i = 0; i < 8; i++) mixer_play(&m, bottoms, 2, 256, 256);
  mixer_render(&m, out, 2);
  expect(out[0] == 0.0f && out[1] == -1.0f && out[3] == -1.0f, "8 voices at -full scale clamp at exactly -1.0");
  for (int i = 0; i < 8; i++) mixer_play(&m, tops, 1, 256, 0);
  mixer_render(&m, out, 1);
  expect(out[0] == 32767.0f / 32768.0f && out[1] == 32767.0f / 32768.0f, "8 voices at gain 1 pan 0 clamp too");

  /* Allocation: 8 voices, no stealing; NULL and out-of-range values refused. */
  mixer_init(&m);
  int ok = 1;
  for (int i = 0; i < 8; i++)
    if (mixer_play(&m, quiet, 16, 256, 0) != i) ok = 0;
  expect(ok, "voices 0 to 7 are given in order");
  expect(mixer_play(&m, quiet, 16, 256, 0) == -1, "a ninth voice is refused, none stolen");
  expect(mixer_play(&m, NULL, 1, 256, 0) == -1 && mixer_play(NULL, quiet, 1, 256, 0) == -1, "NULL is refused");
  mixer_init(&m);
  expect(mixer_play(&m, quiet, 1, 257, 0) == -1 && mixer_play(&m, quiet, 1, -1, 0) == -1 &&
             mixer_play(&m, quiet, 1, 0, 257) == -1 && mixer_play(&m, quiet, 1, 0, -257) == -1,
         "gain and pan out of range are refused");

  /* Rendering 0 frames writes nothing and plays nothing. */
  mixer_init(&m);
  mixer_play(&m, ones, 4, 256, 0);
  out[0] = 42.0f;
  mixer_render(&m, out, 0);
  expect(out[0] == 42.0f && m.voices[0].pos == 0 && m.finished == 0, "rendering 0 frames writes nothing");

  /* A voice of length 0 finishes at the first render without writing; a 3-sample voice after 3 frames. */
  mixer_init(&m);
  const int v = mixer_play(&m, ones, 0, 256, 0);
  out[0] = 42.0f;
  mixer_render(&m, out, 0);
  expect(v == 0 && m.finished == 1 && m.voices[0].samples == NULL && out[0] == 42.0f,
         "a voice of length 0 finishes at once without writing");
  mixer_play(&m, ones, 3, 256, 0);
  mixer_render(&m, out, 2);
  expect(m.finished == 1 && m.voices[0].samples != NULL, "a 3-sample voice is busy after 2 frames");
  mixer_render(&m, out, 4);
  expect(m.finished == 2 && m.voices[0].samples == NULL && out[0] != 0.0f && out[2] == 0.0f && out[3] == 0.0f,
         "it finishes on its third sample and silence follows");

  /* Gain 0 still runs the voice to its end. */
  mixer_init(&m);
  mixer_play(&m, tops, 16, 0, 0);
  mixer_render(&m, out, 16);
  ok = m.finished == 1;
  for (int i = 0; i < 32; i++)
    if (out[i] != 0.0f) ok = 0;
  expect(ok, "gain 0 is silent and still finishes");

  uint32_t frames = 0, finished = 0;
  const uint32_t h = mix_sum(&frames, &finished);
  printf("mix sum %08x over %u frames\n", (unsigned)h, (unsigned)frames);
  expect(finished == 2 && frames == 57u * 256u, "both blips finish in 57 blocks");
  expect(h == MIX_SUM, "the mix checksum");
}

static void ring(void) {
  struct audio_ring r;
  unsigned out[AUDIO_RING_MAX_BLOCKS];
  expect(audio_ring_init(&r, 12, 4) == -1 && audio_ring_init(&r, 64, 4) == -1 && audio_ring_init(&r, 1, 0) == -1,
         "blocks not a power of two from 2 to 32 are refused");
  expect(audio_ring_init(&r, 16, 0) == -1 && audio_ring_init(&r, 16, 15) == -1 && audio_ring_init(&r, 2, 1) == -1,
         "lead outside 1 to blocks - 2 is refused");
  expect(audio_ring_init(NULL, 16, 14) == -1 && audio_ring_init(&r, 4, 2) == 0, "NULL refused, 4 blocks lead 2 taken");

  audio_ring_init(&r, 16, 14);
  unsigned n = audio_ring_due(&r, 0, out);
  int ok = n == 14;
  for (unsigned i = 0; i < n; i++)
    if (out[i] != i + 1) ok = 0;
  expect(ok && r.next == 15 && r.underruns == 0, "reading block 0: blocks 1 to 14 are due");
  expect(audio_ring_due(&r, 0, out) == 0 && r.underruns == 0, "a full ring has nothing due and is no underrun");
  n = audio_ring_due(&r, 3, out);
  expect(n == 3 && out[0] == 15 && out[1] == 0 && out[2] == 1 && r.next == 2, "reading block 3: 15, 0 and 1 (wrap)");
  expect(audio_ring_due(&r, 19, out) == 0, "read is taken modulo the blocks");
  n = audio_ring_due(&r, 5, out);
  expect(n == 2 && out[0] == 2 && out[1] == 3 && r.underruns == 0, "reading block 5: 2 and 3");

  /* The reader reaches block 4, the next one to write: an underrun; writing restarts at read + 1. */
  n = audio_ring_due(&r, 4, out);
  ok = n == 14 && r.underruns == 1 && out[0] == 5 && out[13] == 2 && r.next == 3;
  expect(ok, "the reader on the next block to write is an underrun: 5 to 2 are written");
  n = audio_ring_due(&r, 4, out);
  expect(n == 0 && r.underruns == 1, "after the underrun the ring is full again");

  /* The test build's simulated reader: 3 blocks a frame, 1,000 frames, never an underrun, never block read. */
  audio_ring_init(&r, 16, 14);
  ok = 1;
  for (unsigned f = 0; f < 1000; f++) {
    const unsigned read = (3 * f) % 16;
    n = audio_ring_due(&r, read, out);
    if (n != (f == 0 ? 14u : 3u)) ok = 0;
    for (unsigned i = 0; i < n; i++)
      if (out[i] == read) ok = 0;
  }
  expect(ok && r.underruns == 0, "3 blocks a frame: 3 due each frame, no underrun");
  /* A reader 15 blocks on at once (frames too slow) overtakes. */
  n = audio_ring_due(&r, (3 * 999 + 15) % 16, out);
  expect(r.underruns == 1 && n == 14, "a reader 15 blocks on overtakes");
  expect(audio_ring_due(NULL, 0, out) == 0 && audio_ring_due(&r, 0, NULL) == 0, "NULL gives 0");
}

int main(void) {
  blips();
  mixing();
  ring();
  printf("mixer_test: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
