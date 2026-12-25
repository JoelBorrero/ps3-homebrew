/* What the race sounds like; see ../include/kart/sound.h. Portable C11, integers only: products that can pass 32 bits in
 * int64_t, negative values divided and never shifted. The owner approved the sound by ear (052).
 * Byte order: plain integers in the machine's own order. */
#include "../include/kart/sound.h"

#include <stddef.h>
#include <string.h>

#include "../include/kart/fixed.h"
#include "../include/kart/trig.h"

#define RATE KART_SOUND_RATE
#define PEAK 16000 /* of every wave made here; synth_blip's too */
#define ENGINE_SAMPLES 2048 /* four firings: 93.75 Hz at MIXER_STEP_ONE */
#define NOISE_SAMPLES 16384
#define THUMP_SAMPLES (RATE * 14 / 100)
#define BEEP_SAMPLES (RATE * 12 / 100)   /* 0.12 s at 660 Hz: 3, 2, 1 */
#define GO_SAMPLES (RATE * 35 / 100)     /* 0.35 s at 1320 Hz */
#define LAP_SAMPLES (RATE * 10 / 100)    /* 0.1 s rising 990 to 1480 Hz */
#define FINISH_SAMPLES (RATE * 50 / 100) /* 0.5 s, two notes together: 523 and 659 Hz */

#define MUSIC_GAIN 84
#define MUSIC_STEP (MIXER_STEP_ONE / 2) /* tunes have half the mixer's rate */
#define DUCK_TICKS 45
#define BEND 6           /* percent that a full bend takes from an engine's tone */
#define HEARD KART_Q(45) /* a rival is silent from this distance */
#define APART_TICKS 20   /* a touch sounds after more than this many ticks without one */
#define APART_MAX 1000

/* Gains by the number of players. With them all sounds at once stay below full scale (tests/host/kart_sound_test.c). */
static const int own_gain[RACE_MAX_KARTS + 1] = {0, 140, 98, 56, 56};
static const int rival_gain[RACE_MAX_KARTS + 1] = {0, 48, 34, 28, 0};
static const int ground_gain[RACE_MAX_KARTS + 1] = {0, 56, 36, 20, 20};
static const int event_gain[RACE_MAX_KARTS + 1] = {0, 256, 180, 125, 125};
static const int thump_gain[RACE_MAX_KARTS + 1] = {0, 110, 80, 60, 60};

/* Each kart's pitch in thousandths: at top speed the notes D, A, E and C, which belong to both tunes' keys. */
static const int32_t kart_pitch[RACE_MAX_KARTS] = {1000, 749, 1122, 891};

static int16_t engine_wave[ENGINE_SAMPLES], noise_wave[NOISE_SAMPLES], thump[THUMP_SAMPLES];
static int16_t beep[BEEP_SAMPLES], go[GO_SAMPLES], lap[LAP_SAMPLES], finish[FINISH_SAMPLES];
static int16_t music[TRACKS][KART_MUSIC_MAX];
static uint32_t music_samples[TRACKS];

/* The next of a fixed row of numbers, 0 to 65535. */
static uint32_t next_random(uint32_t *seed) {
  *seed = *seed * 1664525u + 1013904223u;
  return *seed >> 16;
}

static void make_engine(void) {
  static int32_t v[ENGINE_SAMPLES];
  uint32_t seed = 7;
  int32_t top = 1;
  memset(v, 0, sizeof v);
  for (int h = 1; h <= 96; h++) {
    /* Every fourth harmonic is the firing's own; the others make one firing unlike the next. */
    int32_t amplitude, turn;
    if (h % 4 == 0) {
      amplitude = 4000 / (h / 4 + 1);
      turn = h * h * 3;
    } else {
      amplitude = (int32_t)(next_random(&seed) % 700) / (h / 6 + 1);
      turn = (int32_t)(next_random(&seed) & 1023u);
    }
    for (int i = 0; i < ENGINE_SAMPLES; i++) v[i] += kart_sin_table[(h * i / 2 + turn) & 1023] / 1024 * amplitude;
  }
  for (int i = 0; i < ENGINE_SAMPLES; i++)
    if (kart_abs(v[i]) > top) top = kart_abs(v[i]);
  for (int i = 0; i < ENGINE_SAMPLES; i++) engine_wave[i] = kart_sound_soften((int32_t)((int64_t)v[i] * 40000 / top), 8000);
}

/* Noise without its highest and lowest tones, for the ground. */
static void make_noise(void) {
  static int16_t raw[NOISE_SAMPLES];
  uint32_t seed = 11;
  int32_t low = 0, slow = 0;
  for (int i = 0; i < NOISE_SAMPLES; i++) raw[i] = (int16_t)((int32_t)(next_random(&seed) & 0x7fffu) - 16384);
  for (int i = 0; i < 2 * NOISE_SAMPLES; i++) { /* twice round, so that the end meets the start */
    low += (raw[i % NOISE_SAMPLES] - low) / 4;
    slow += (low - slow) / 64;
    noise_wave[i % NOISE_SAMPLES] = (int16_t)kart_clamp((low - slow) * 2, -PEAK, PEAK);
  }
}

/* A contact: a tone that falls from 240 towards 70 Hz, with a short burst of noise. */
static void make_thump(void) {
  uint32_t seed = 3, phase = 0;
  int32_t low = 0;
  for (int32_t i = 0; i < THUMP_SAMPLES; i++) {
    phase += (70u + 170u * 900u / (900u + (uint32_t)i)) * 89478u; /* 2^32 / RATE */
    low += ((int32_t)(next_random(&seed) & 0x7fffu) - 16384 - low) / 6;
    const int32_t tone = kart_sin_table[phase >> 22] / 6 * ((THUMP_SAMPLES - i) / 4) / (THUMP_SAMPLES / 4);
    const int32_t hit = i < 1400 ? low * (1400 - i) / 1400 : 0;
    thump[i] = (int16_t)kart_clamp(tone + hit, -PEAK, PEAK);
  }
}

static void make_finish(void) {
  static int16_t high[FINISH_SAMPLES];
  synth_blip(finish, FINISH_SAMPLES, RATE, 523, 523);
  synth_blip(high, FINISH_SAMPLES, RATE, 659, 659);
  for (int i = 0; i < FINISH_SAMPLES; i++) finish[i] = (int16_t)((finish[i] + high[i]) / 2);
}

/* The chosen track's tune at gain when the music is on, the other one silent. Each has its own loop, so that a change of
 * track does not click. */
static void set_tune(struct kart_sound *s, int gain) {
  s->tune_gain = gain;
  for (int t = 0; t < TRACKS; t++)
    mixer_loop_set(s->mixer, KART_LOOP_MUSIC + t, MUSIC_STEP, t == s->track && s->music_on ? gain : 0, 0);
}

static void rewind_tune(struct kart_sound *s, int t) {
  mixer_loop_start(s->mixer, KART_LOOP_MUSIC + t, music[t], music_samples[t], MUSIC_STEP);
}

/* Engines and ground fall silent and keep their pitch. */
static void silence_karts(struct kart_sound *s) {
  for (int i = 0; i < KART_LOOP_MUSIC; i++) mixer_loop_set(s->mixer, i, s->mixer->loops[i].to_step, 0, 0);
}

void kart_sound_init(struct kart_sound *s, struct mixer *m) {
  memset(s, 0, sizeof *s);
  s->mixer = m;
  s->players = 1;
  s->music_on = 1;
  make_engine();
  make_noise();
  make_thump();
  make_finish();
  synth_blip(beep, BEEP_SAMPLES, RATE, 660, 660);
  synth_blip(go, GO_SAMPLES, RATE, 1320, 1320);
  synth_blip(lap, LAP_SAMPLES, RATE, 990, 1480);
  for (int t = 0; t < TRACKS; t++) {
    music_samples[t] = kart_music_make(t, music[t]);
    rewind_tune(s, t);
  }
}

void kart_sound_select(struct kart_sound *s, int track) {
  silence_karts(s);
  s->track = track;
  set_tune(s, MUSIC_GAIN);
}

void kart_sound_race(struct kart_sound *s, const struct race *r, int track, int players) {
  s->track = track;
  s->players = players;
  s->duck = 0;
  s->contacts = r->contacts;
  for (int i = 0; i < RACE_MAX_KARTS; i++) {
    s->strain[i] = 0;
    s->heading[i] = r->karts[i].heading;
    s->speed[i] = 0;
    for (int j = 0; j < RACE_MAX_KARTS; j++) s->apart[i][j] = APART_MAX;
    mixer_loop_start(s->mixer, KART_LOOP_ENGINE + i, engine_wave, ENGINE_SAMPLES, MIXER_STEP_ONE / 2);
    mixer_loop_start(s->mixer, KART_LOOP_GROUND + i, noise_wave, NOISE_SAMPLES, MIXER_STEP_ONE / 2);
  }
  set_tune(s, 0);
}

void kart_sound_pause(struct kart_sound *s, int paused) {
  if (paused) silence_karts(s);
  if (s->tune_gain > 0) set_tune(s, paused ? MUSIC_GAIN / 3 : MUSIC_GAIN);
}

void kart_sound_music(struct kart_sound *s, int on) {
  s->music_on = on;
  set_tune(s, s->tune_gain);
}

int kart_sound_press(int on, int players, const int pressed[RACE_MAX_KARTS]) {
  for (int p = 0; p < players; p++)
    if (pressed[p]) on = !on;
  return on;
}

/* The side of the screen that player p's view is on. */
static int pan_of(int players, int p) {
  if (players <= 1) return 0;
  if (players == 2) return p == 0 ? -128 : 128;
  return p % 2 == 0 ? -192 : 192;
}

static int32_t distance(const struct kart *a, const struct kart *b) {
  const int64_t dx = (int64_t)b->x - a->x, dz = (int64_t)b->z - a->z;
  return (int32_t)kart_isqrt((uint64_t)(dx * dx + dz * dz));
}

/* The gain and pan of rival k's engine as the nearest player hears it: from its side of that kart, quieter with the
 * distance. */
static void hear_rival(const struct kart_sound *s, const struct race *r, const struct kart *k, int *gain, int *pan) {
  int near = 0;
  int32_t d = distance(k, &r->karts[0]);
  for (int p = 1; p < s->players; p++) {
    const int32_t e = distance(k, &r->karts[p]);
    if (e < d) {
      d = e;
      near = p;
    }
  }
  const struct kart *me = &r->karts[near];
  const uint16_t h = (uint16_t)me->heading;
  const int64_t side = ((int64_t)(k->z - me->z) * kart_cos(h) - (int64_t)(k->x - me->x) * kart_sin(h)) / KART_ONE;
  const int32_t left = kart_clamp(HEARD - d, 0, HEARD) / (HEARD / KART_ONE); /* 1 beside the player, 0 from HEARD on, Q16.16 */
  *gain = (int)((int64_t)rival_gain[s->players] * left / KART_ONE * left / KART_ONE);
  *pan = (int)(side * 160 / (d + KART_Q(4)));
  if (s->players > 1) *pan = pan_of(s->players, near) * 3 / 4 + *pan / 4;
}

static void set_kart(struct kart_sound *s, const struct race *r, int i) {
  const struct kart *k = &r->karts[i];
  const int32_t v = kart_abs(k->speed), more = v - kart_abs(s->speed[i]);
  /* The engine is loud while the kart gains speed, and settles at a steady speed: a race is mostly that. */
  const int32_t strain = more > 0 ? 256 : more < 0 ? 80 : v == 0 ? 90 : 128;
  s->strain[i] += kart_clamp(strain - s->strain[i], -2, 10);
  int32_t turn = k->heading - s->heading[i];
  if (turn > 32768) turn -= 65536;
  if (turn < -32768) turn += 65536;
  turn = kart_abs(turn);
  if (turn > KART_TURN_PER_TICK) turn = KART_TURN_PER_TICK;
  s->heading[i] = k->heading;
  s->speed[i] = k->speed;

  /* 52 Hz standing still to 146.8 Hz at top speed. */
  int32_t step = 36350 + (int32_t)((int64_t)v * 66270 / KART_Q(KART_TOP_SPEED));
  step -= (int32_t)((int64_t)step * turn / KART_TURN_PER_TICK * BEND / 100);
  step = step / 1000 * kart_pitch[i];
  int gain = own_gain[s->players], pan = pan_of(s->players, i) * 3 / 4;
  if (i >= s->players) hear_rival(s, r, k, &gain, &pan);
  mixer_loop_set(s->mixer, KART_LOOP_ENGINE + i, step, gain * s->strain[i] / 256, pan);

  if (i < s->players) {
    /* Off the asphalt, grass or sand: louder up to 8 units/s, higher with the speed. */
    const int32_t rough = k->on_track ? 0 : v / KART_ONE;
    const int32_t base = s->track == TRACK_HAYFIELD ? 26000 : 52000;
    mixer_loop_set(s->mixer, KART_LOOP_GROUND + i, base + base / KART_TOP_SPEED * rough,
                   ground_gain[s->players] * (rough > 8 ? 8 : rough) / 8, pan);
  }
}

/* A thump when a player's kart touches another. race.contacts says that karts touched in this tick, not which: those that
 * are not further apart than contact leaves them, and 1/16 unit. A third kart that pushes a pair apart in the same tick
 * can hide it. */
static void hear_contacts(struct kart_sound *s, const struct race *r) {
  const int32_t close = KART_Q(KART_CONTACT_RADIUS) + KART_ONE / 16;
  const int touched = r->contacts != s->contacts;
  int player = -1; /* the first one concerned */
  s->contacts = r->contacts;
  for (int i = 0; i < r->karts_count; i++)
    for (int j = i + 1; j < r->karts_count; j++) {
      if (s->apart[i][j] < APART_MAX) s->apart[i][j]++;
      if (!touched || distance(&r->karts[i], &r->karts[j]) >= close) continue;
      if (i < s->players && s->apart[i][j] > APART_TICKS && player < 0) player = i;
      s->apart[i][j] = 0;
    }
  if (player < 0) return;
  for (int v = 0; v < MIXER_VOICES; v++)
    if (s->mixer->voices[v].samples == thump) return; /* one at a time */
  mixer_play(s->mixer, thump, THUMP_SAMPLES, thump_gain[s->players], pan_of(s->players, player));
}

void kart_sound_tick(struct kart_sound *s, const struct race *r, int players) {
  const uint32_t ev = r->events;
  s->players = players;
  if (ev & RACE_EV_BEEP) mixer_play(s->mixer, beep, BEEP_SAMPLES, MIXER_GAIN_ONE, 0);
  if (ev & RACE_EV_GO) {
    mixer_play(s->mixer, go, GO_SAMPLES, MIXER_GAIN_ONE, 0);
    rewind_tune(s, s->track);
  }
  for (int p = 0; p < players; p++) {
    if (!(ev & (RACE_EV_LAP(p) | RACE_EV_FINISH(p)))) continue;
    if (ev & RACE_EV_LAP(p)) mixer_play(s->mixer, lap, LAP_SAMPLES, event_gain[players], pan_of(players, p));
    else mixer_play(s->mixer, finish, FINISH_SAMPLES, event_gain[players], pan_of(players, p));
    s->duck = DUCK_TICKS;
  }
  if (r->state == RACE_RACING) set_tune(s, s->duck > 0 ? MUSIC_GAIN / 2 : MUSIC_GAIN);
  if (s->duck > 0) s->duck--;
  for (int i = 0; i < r->karts_count; i++) set_kart(s, r, i);
  hear_contacts(s, r);
  if (r->state == RACE_OVER) {
    silence_karts(s);
    set_tune(s, MUSIC_GAIN);
  }
}
