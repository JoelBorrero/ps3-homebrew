/* The tunes, one for each track, written for this project as tables of notes; see ../include/kart/sound.h. Each has 32 bars
 * of 16 steps: a melody, a bass, a broken chord and drums, mixed into one row of samples at 24,000 Hz when the program
 * starts. Portable C11, integers only. The tables decide every sample: a new note is a new hash in the sound tests.
 * Byte order: plain integers in the machine's own order. */
#include <string.h>

#include "../include/kart/sound.h"
#include "../include/kart/trig.h"

#define MUSIC_RATE (KART_SOUND_RATE / 2)
#define BARS (KART_MUSIC_STEPS / 16)
#define CALM_BAR 24 /* from this bar on hardly any melody and fewer drums, to rest the ear */
#define REST 0

/* A note of the melody, or a REST: a MIDI number (60 is the C in the middle of a piano) and its length in steps. */
struct tune_note {
  uint8_t note, steps;
};

struct tune {
  uint16_t step_samples;     /* the samples of a step */
  uint8_t late;              /* percent of a step that every second one's hat waits */
  const struct tune_note *melody;
  uint8_t chord[BARS][4];    /* the bass note, then three notes of the broken chord */
  uint8_t bass[8];           /* for each two steps of a bar: 0 rest, 1 the bass note, 2 an octave higher, 3 a fifth higher */
  uint16_t kick, snare, hat; /* bit n: on step n */
};

/* One line for each bar. */
#define HAYFIELD_1_TO_6 \
  {71, 3}, {74, 3}, {79, 2}, {76, 4}, {74, 4}, \
  {71, 3}, {67, 3}, {69, 2}, {71, 6}, {REST, 2}, \
  {72, 3}, {76, 3}, {79, 2}, {81, 4}, {79, 4}, \
  {78, 3}, {76, 3}, {74, 2}, {69, 6}, {REST, 2}, \
  {71, 2}, {71, 1}, {REST, 1}, {74, 2}, {79, 4}, {78, 2}, {76, 4}, \
  {74, 3}, {78, 3}, {83, 2}, {81, 4}, {78, 4}

static const struct tune_note hayfield[] = {
  HAYFIELD_1_TO_6,
  {79, 3}, {76, 3}, {72, 2}, {76, 4}, {74, 2}, {72, 2},
  {74, 6}, {69, 2}, {72, 2}, {69, 2}, {66, 4},
  HAYFIELD_1_TO_6,
  {76, 3}, {79, 3}, {76, 2}, {74, 3}, {72, 3}, {69, 2},
  {69, 3}, {66, 3}, {67, 8}, {REST, 2},
  {76, 6}, {79, 2}, {78, 4}, {76, 4},
  {72, 6}, {76, 2}, {74, 4}, {72, 4},
  {71, 6}, {74, 2}, {79, 8},
  {81, 4}, {78, 4}, {74, 6}, {REST, 2},
  {76, 6}, {79, 2}, {83, 4}, {81, 4},
  {84, 4}, {81, 4}, {76, 4}, {81, 4},
  {79, 3}, {76, 3}, {72, 2}, {76, 3}, {79, 3}, {76, 2},
  {78, 8}, {74, 4}, {69, 4},
  {REST, 96},
  {67, 2}, {REST, 2}, {69, 2}, {REST, 2}, {71, 2}, {REST, 6},
  {74, 2}, {REST, 2}, {72, 2}, {REST, 2}, {69, 4}, {REST, 4},
};

#define QUARRY_1_TO_6 \
  {69, 4}, {72, 2}, {74, 2}, {76, 6}, {REST, 2}, \
  {79, 3}, {76, 3}, {74, 2}, {72, 2}, {74, 2}, {69, 4}, \
  {69, 4}, {72, 2}, {77, 2}, {76, 4}, {72, 4}, \
  {74, 3}, {71, 3}, {67, 2}, {71, 6}, {REST, 2}, \
  {69, 2}, {76, 4}, {74, 2}, {72, 4}, {74, 2}, {76, 2}, \
  {79, 6}, {76, 2}, {72, 4}, {76, 4}

static const struct tune_note quarry[] = {
  QUARRY_1_TO_6,
  {77, 3}, {76, 3}, {74, 2}, {77, 2}, {81, 2}, {77, 4},
  {76, 6}, {74, 2}, {71, 4}, {68, 4},
  QUARRY_1_TO_6,
  {74, 3}, {77, 3}, {76, 2}, {74, 4}, {71, 4},
  {69, 10}, {REST, 6},
  {72, 8}, {69, 4}, {72, 4},
  {74, 8}, {71, 4}, {74, 4},
  {76, 4}, {79, 4}, {83, 6}, {REST, 2},
  {81, 6}, {79, 2}, {76, 8},
  {77, 4}, {81, 4}, {79, 4}, {77, 4},
  {74, 3}, {79, 3}, {74, 2}, {71, 8},
  {76, 3}, {79, 3}, {84, 2}, {79, 8},
  {80, 4}, {76, 4}, {74, 4}, {71, 4},
  {REST, 96},
  {69, 2}, {REST, 2}, {72, 2}, {REST, 2}, {77, 4}, {REST, 4},
  {76, 4}, {REST, 2}, {74, 2}, {71, 4}, {REST, 4},
};

#define CHORD_G {43, 67, 71, 74}
#define CHORD_EM {40, 64, 67, 71}
#define CHORD_C {36, 64, 67, 72}
#define CHORD_D {38, 62, 66, 69}
#define CHORD_BM {47, 62, 66, 71}
#define CHORD_AM {45, 64, 69, 72}
#define CHORD_F {41, 65, 69, 72}
#define CHORD_DM {38, 65, 69, 74}
#define CHORD_E {40, 64, 68, 71}

static const struct tune tunes[TRACKS] = {
  /* G major, 136 beats a minute */
  {2640, 0, hayfield,
   {CHORD_G, CHORD_EM, CHORD_C, CHORD_D, CHORD_G, CHORD_BM, CHORD_C, CHORD_D,
    CHORD_G, CHORD_EM, CHORD_C, CHORD_D, CHORD_G, CHORD_BM, CHORD_C, CHORD_G,
    CHORD_EM, CHORD_C, CHORD_G, CHORD_D, CHORD_EM, CHORD_AM, CHORD_C, CHORD_D,
    CHORD_C, CHORD_D, CHORD_BM, CHORD_EM, CHORD_AM, CHORD_D, CHORD_G, CHORD_D},
   {1, 0, 2, 1, 0, 1, 3, 2}, 0x0141, 0x1010, 0x4444},
  /* A minor, 112 beats a minute */
  {3200, 18, quarry,
   {CHORD_AM, CHORD_AM, CHORD_F, CHORD_G, CHORD_AM, CHORD_C, CHORD_DM, CHORD_E,
    CHORD_AM, CHORD_AM, CHORD_F, CHORD_G, CHORD_AM, CHORD_C, CHORD_DM, CHORD_AM,
    CHORD_F, CHORD_G, CHORD_EM, CHORD_AM, CHORD_F, CHORD_G, CHORD_C, CHORD_E,
    CHORD_AM, CHORD_G, CHORD_F, CHORD_E, CHORD_AM, CHORD_G, CHORD_F, CHORD_E},
   {1, 1, 0, 1, 2, 0, 3, 0}, 0x0409, 0x1010, 0x5555},
};

/* What MIDI notes 60 to 71 add to a 32-bit phase (2^32 a turn) each sample at MUSIC_RATE. */
static const uint32_t note_step[12] = {46819719u, 49603764u, 52553357u, 55678342u, 58989149u, 62496826u,
                                       66213081u, 70150316u, 74321671u, 78741067u, 83423255u, 88383859u};

/* One turn of a wave made of n harmonics, whose highest point is peak. */
#define WAVE_SAMPLES 1024
static void make_wave(int16_t w[WAVE_SAMPLES], const int32_t *amplitudes, int n, int32_t peak) {
  int32_t v[WAVE_SAMPLES], top = 1;
  for (int i = 0; i < WAVE_SAMPLES; i++) {
    v[i] = 0;
    for (int h = 1; h <= n; h++) v[i] += kart_sin_table[(h * i) & (KART_TRIG_SIZE - 1)] / 256 * amplitudes[h - 1];
    if (v[i] > top) top = v[i];
    if (-v[i] > top) top = -v[i];
  }
  for (int i = 0; i < WAVE_SAMPLES; i++) w[i] = (int16_t)((int64_t)v[i] * peak / top);
}

/* Adds a note of n samples to out. It loses decay parts in 65536 of its level every 64 samples; it starts over 4 ms and ends
 * over 10 ms, so it does not click. With vibrato a long note trembles after 0.15 s. */
static void add_note(int16_t *out, uint32_t n, int note, const int16_t w[WAVE_SAMPLES], int32_t decay, int vibrato) {
  const uint32_t step = note >= 60 ? note_step[note % 12] << (note / 12 - 5) : note_step[note % 12] >> (5 - note / 12);
  uint32_t phase = 0, bent = step;
  int32_t level = 65536;
  for (uint32_t i = 0; i < n; i++) {
    if (i % 64 == 0) {
      level -= (int32_t)((int64_t)level * decay / 65536);
      if (vibrato && i > 3600) bent = step + (uint32_t)((int64_t)step * kart_sin((uint16_t)(i * 15)) / 65536 / 220);
    }
    int32_t s = w[phase >> 22] * (level / 4) / 16384;
    if (i < 96) s = s * (int32_t)i / 96;
    if (n - i < 240) s = s * (int32_t)(n - i) / 240;
    out[i] = (int16_t)(out[i] + s);
    phase += bent;
  }
}

/* Adds a drum of n samples to out: a kick, a sine that falls from 150 towards 45 Hz; a snare, noise over 190 Hz; or a hat,
 * only what changes fast in the noise. */
enum { KICK, SNARE, HAT };
#define PHASE_OF_HZ 178957u /* 2^32 / MUSIC_RATE */
static void add_drum(int16_t *out, uint32_t n, int drum, uint32_t *seed) {
  static const int32_t fades[3] = {48, 34, 14};
  uint32_t phase = 0;
  int32_t level = 65536, last = 0;
  for (uint32_t i = 0; i < n; i++) {
    *seed = *seed * 1664525u + 1013904223u;
    const int32_t noise = (int32_t)(*seed >> 17) - 16384;
    int32_t s;
    if (drum == KICK) {
      phase += (45u + 105u * 600u / (600u + i)) * PHASE_OF_HZ;
      s = kart_sin_table[phase >> 22] / 9;
    } else if (drum == SNARE) {
      last += (noise - last) / 2;
      s = last / 3 + kart_sin_table[phase >> 22] / 32;
      phase += 190u * PHASE_OF_HZ;
    } else {
      s = (noise - last) / 14;
      last = noise;
    }
    if (i % 32 == 0) level -= level / fades[drum];
    s = s * (level / 4) / 16384;
    if (n - i < 128) s = s * (int32_t)(n - i) / 128;
    out[i] = (int16_t)(out[i] + s);
  }
}

uint32_t kart_music_make(int track, int16_t *out) {
  static const int32_t melody_harmonics[10] = {100, 45, 38, 18, 16, 9, 8, 4, 4, 2}, bass_harmonics[6] = {100, 40, 24, 10, 6, 3},
                       chord_harmonics[8] = {100, 20, 30, 6, 12, 2, 5, 1};
  static const int bass_up[4] = {0, 0, 12, 7};
  static const uint8_t chord_order[8] = {1, 2, 3, 2, 1, 3, 2, 3};
  int16_t melody_wave[WAVE_SAMPLES], bass_wave[WAVE_SAMPLES], chord_wave[WAVE_SAMPLES];
  const struct tune *t = &tunes[track];
  const uint32_t step = t->step_samples, total = step * KART_MUSIC_STEPS;
  uint32_t seed = 52;
  make_wave(melody_wave, melody_harmonics, 10, 7000);
  make_wave(bass_wave, bass_harmonics, 6, 8000);
  make_wave(chord_wave, chord_harmonics, 8, 3200);
  memset(out, 0, total * sizeof out[0]);
  uint32_t at = 0;
  for (const struct tune_note *n = t->melody; at < KART_MUSIC_STEPS; at += n->steps, n++)
    if (n->note != REST) add_note(out + at * step, n->steps * step - step / 8, n->note, melody_wave, 260, 1);
  for (uint32_t bar = 0; bar < BARS; bar++) {
    int16_t *const b = out + bar * 16 * step;
    const uint8_t *chord = t->chord[bar];
    const int calm = bar >= CALM_BAR;
    for (uint32_t e = 0; e < 8; e++) {
      if (t->bass[e] != 0) add_note(b + 2 * e * step, 2 * step - step / 4, chord[0] + bass_up[t->bass[e]], bass_wave, 500, 0);
      add_note(b + 2 * e * step, 2 * step, chord[chord_order[e]] + (calm ? 12 : 0), chord_wave, 1300, 0);
    }
    for (uint32_t i = 0; i < 16; i++) {
      const uint32_t bit = 1u << i, late = i % 2 != 0 ? step * t->late / 100 : 0;
      if (t->kick & bit) add_drum(b + i * step, 2 * step, KICK, &seed);
      if ((t->snare & bit) && (!calm || bar >= CALM_BAR + 4)) add_drum(b + i * step, 2 * step, SNARE, &seed);
      if ((t->hat & bit) || (bar % 4 == 3 && i == 15)) add_drum(b + i * step + late, step - late, HAT, &seed);
    }
  }
  /* The parts together stay within 16 bits (their peak is 23,140); then twice as loud, softly. */
  for (uint32_t i = 0; i < total; i++) out[i] = kart_sound_soften(out[i] * 2, 12000);
  return total;
}
