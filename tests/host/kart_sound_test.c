/* Host test for game/kart/src/sound.c and music.c: what is heard, how loud, and the hashes of the samples.
 * The rules are checked in the mixer's settings and in the samples it renders; loudness in modelled races, whose players
 * are the scripts of tests/kart/models.h. Whether it sounds good only a person can tell.
 * tests/big-endian/kart_sound.c includes this file and makes only the hashes. The replay's sound hash is also the one that
 * the replay program prints in RPCS3 (tests/ps3-emulator/kart_frames.expected).
 * Integers decide everything. Prints the hashes, one line for each failure, and a summary; exits 0 only when all pass. */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../../engine/src/mixer.c"
#include "../../game/kart/src/bot.c"
#include "../../game/kart/src/kart.c"
#include "../../game/kart/src/music.c"
#include "../../game/kart/src/race.c"
#include "../../game/kart/src/replay.c"
#include "../../game/kart/src/sound.c"
#include "../../game/kart/src/track.c"
#include "../../game/kart/src/trig_table.c"
#include "../kart/replay1_hash.h"

static const struct replay_event replay1[] = {
#include "../kart/replay1.h"
};

#define TICK_FRAMES (RATE / KART_TICK_HZ)

static int failures, checks;
static struct mixer mixer;
static struct kart_sound sound;
static struct track track;
static struct race race;
static struct bots bots;
static float out[2 * TICK_FRAMES];

static void expect(int ok, const char *what) {
  checks++;
  if (ok) return;
  failures++;
  printf("FAIL %s\n", what);
}

/* A new race on which with players against normal rivals, its sounds from the beginning. */
static void begin(int which, int players, uint32_t seed) {
  track_init(&track, which);
  race_init(&race, &track, RACE_MAX_KARTS);
  bots_init(&bots, &track, BOTS_NORMAL, seed);
  mixer_init(&mixer);
  for (int t = 0; t < TRACKS; t++) rewind_tune(&sound, t);
  sound.music_on = 1;
  sound.tune_gain = 0;
  kart_sound_race(&sound, &race, which, players);
}

/* --- The hashes: FNV-1a over values, never memory images, so that they are the same on both byte orders. */

#define FNV_PRIME 0x100000001b3ull

static uint64_t hash_samples(const int16_t *s, uint32_t n) {
  uint64_t h = RACE_HASH_START;
  for (uint32_t i = 0; i < n; i++) h = (h ^ (uint16_t)s[i]) * FNV_PRIME;
  return h;
}

static uint64_t hash_floats(uint64_t h, const float *f, uint32_t n) {
  for (uint32_t i = 0; i < n; i++) {
    uint32_t v;
    memcpy(&v, &f[i], 4);
    h = (h ^ v) * FNV_PRIME;
  }
  return h;
}

/* 25 s of a race in which other bots drive the players' karts. */
static void hash_race(int which, int players) {
  static struct bots hands;
  uint64_t h = RACE_HASH_START;
  begin(which, players, 5);
  bots_init(&hands, &track, BOTS_NORMAL, 1005);
  for (int t = 0; t < 1500; t++) {
    struct kart_input in[RACE_MAX_KARTS];
    bots_drive(&hands, &race, 0, in);
    bots_drive(&bots, &race, players, in);
    race_step(&race, in);
    kart_sound_tick(&sound, &race, players);
    mixer_render(&mixer, out, TICK_FRAMES);
    h = hash_floats(h, out, 2 * TICK_FRAMES);
  }
  printf("race on %s, %d players: %016" PRIx64 "\n", track_names[which], players, h);
}

/* As the replay program plays it: 8 ticks a frame, 14 blocks of 256 frames ahead at first and then 3 a frame. */
static void hash_replay(void) {
  struct replay p;
  uint64_t h = RACE_HASH_START;
  begin(TRACK_HAYFIELD, RACE_MAX_KARTS, 0);
  replay_start(&p, replay1, (int32_t)(sizeof replay1 / sizeof replay1[0]));
  for (int blocks = 14; race.state != RACE_OVER; blocks = 3) {
    for (int k = 0; k < 8 && race.state != RACE_OVER; k++) {
      race_step(&race, replay_inputs(&p, race.tick));
      kart_sound_tick(&sound, &race, RACE_MAX_KARTS);
    }
    for (int b = 0; b < blocks; b++) {
      mixer_render(&mixer, out, 256);
      h = hash_floats(h, out, 2 * 256);
    }
  }
  printf("replay: %016" PRIx64 ", %u sounds finished\n", h, (unsigned)mixer.finished);
  expect(race_hash(&race) == KART_REPLAY1_HASH && race.tick == KART_REPLAY1_TICKS, "the race does not know of its sounds");
}

static void hashes(void) {
  printf("engine %016" PRIx64 "\n", hash_samples(engine_wave, ENGINE_SAMPLES));
  printf("ground %016" PRIx64 "\n", hash_samples(noise_wave, NOISE_SAMPLES));
  printf("thump %016" PRIx64 "\n", hash_samples(thump, THUMP_SAMPLES));
  printf("finish %016" PRIx64 "\n", hash_samples(finish, FINISH_SAMPLES));
  for (int t = 0; t < TRACKS; t++) printf("tune of %s %016" PRIx64 "\n", track_names[t], hash_samples(music[t], music_samples[t]));
  hash_race(TRACK_HAYFIELD, 1);
  hash_race(TRACK_COPPER_QUARRY, 4);
  hash_replay();
}

#ifndef KART_SOUND_ONLY_HASHES

#include "../kart/models.h"

static struct model_hands hands[RACE_MAX_KARTS];

static int32_t absolute(int32_t v) { return v < 0 ? -v : v; }

static int32_t peak_of(const int16_t *s, uint32_t n) {
  int32_t peak = 0;
  for (uint32_t i = 0; i < n; i++)
    if (absolute(s[i]) > peak) peak = absolute(s[i]);
  return peak;
}

/* Where loop n's gain is going, both sides. */
static int32_t gain_of(int n) { return mixer.loops[n].to_left + mixer.loops[n].to_right; }

static int karts_silent(void) {
  for (int i = 0; i < KART_LOOP_MUSIC; i++)
    if (gain_of(i) != 0 || mixer.loops[i].left != 0 || mixer.loops[i].right != 0) return 0;
  return 1;
}

static int tunes_silent(void) {
  for (int t = 0; t < TRACKS; t++)
    if (gain_of(KART_LOOP_MUSIC + t) != 0 || mixer.loops[KART_LOOP_MUSIC + t].left != 0) return 0;
  return 1;
}

static int all_zero(void) {
  for (int i = 0; i < 2 * TICK_FRAMES; i++)
    if (out[i] != 0.0f) return 0;
  return 1;
}

static void render_ticks(int n) {
  for (int i = 0; i < n; i++) mixer_render(&mixer, out, TICK_FRAMES);
}

/* A tick in which models drive the players' karts and nothing is rendered. */
static void model_tick(const int *who, int players, uint32_t seed) {
  struct kart_input in[RACE_MAX_KARTS];
  for (int p = 0; p < players; p++) in[p] = model_input(&models[who[p]], &hands[p], &bots, &race, p, seed);
  bots_drive(&bots, &race, players, in);
  race_step(&race, in);
  kart_sound_tick(&sound, &race, players);
}

static void waves(void) {
  expect(peak_of(engine_wave, ENGINE_SAMPLES) == PEAK && peak_of(noise_wave, NOISE_SAMPLES) <= PEAK &&
             peak_of(thump, THUMP_SAMPLES) <= PEAK && peak_of(finish, FINISH_SAMPLES) <= PEAK && peak_of(beep, BEEP_SAMPLES) <= PEAK,
         "no wave is higher than its peak");
  expect(absolute(engine_wave[0] - engine_wave[ENGINE_SAMPLES - 1]) < PEAK / 8 && absolute(noise_wave[0] - noise_wave[NOISE_SAMPLES - 1]) < PEAK / 2,
         "the engine's and the ground's end meets the start");
  for (int t = 0; t < TRACKS; t++) {
    int at = 0, inside = 1;
    for (const struct tune_note *n = tunes[t].melody; at < KART_MUSIC_STEPS; at += n->steps, n++)
      if (n->steps == 0 || (n->note != REST && at / 16 != (at + n->steps - 1) / 16)) inside = 0;
    expect(at == KART_MUSIC_STEPS && inside, "a melody fills 32 bars and no note crosses a bar");
    expect(music_samples[t] <= KART_MUSIC_MAX && music_samples[t] == (uint32_t)KART_MUSIC_STEPS * tunes[t].step_samples, "a tune fits its room");
    expect(absolute(music[t][music_samples[t] - 1]) < 64, "a tune ends near zero");
  }
}

static void engines(void) {
  begin(TRACK_HAYFIELD, 1, 1);
  race.state = RACE_RACING;
  int rises = 1;
  int32_t last[RACE_MAX_KARTS] = {0};
  for (int v = 0; v <= KART_TOP_SPEED; v++) {
    for (int i = 0; i < RACE_MAX_KARTS; i++) race.karts[i].speed = KART_Q(v);
    kart_sound_tick(&sound, &race, 1);
    for (int i = 0; i < RACE_MAX_KARTS; i++) {
      if (mixer.loops[i].to_step <= last[i] || mixer.loops[i].to_step > MIXER_STEP_MAX) rises = 0;
      last[i] = mixer.loops[i].to_step;
    }
  }
  expect(rises, "every engine's tone rises with the speed");

  /* Rival 1 to the right of the player, who faces +x; the others far away. */
  for (int i = 0; i < RACE_MAX_KARTS; i++) {
    race.karts[i].x = i < 2 ? 0 : KART_Q(300);
    race.karts[i].z = race.karts[i].heading = 0;
  }
  int quieter = 1, right = 1, silent = 1;
  int32_t before = INT32_MAX;
  for (int d = 3; d <= 60; d++) {
    race.karts[1].z = KART_Q(d);
    sound.strain[1] = 128;
    kart_sound_tick(&sound, &race, 1);
    const int32_t gain = gain_of(1);
    if (gain - 2 > before) quieter = 0; /* 2: both sides are rounded */
    if (d >= 45 && gain != 0) silent = 0;
    if (d <= 30 && mixer.loops[1].to_right <= mixer.loops[1].to_left) right = 0;
    if (d == 3) expect(gain > 0, "a rival beside the player is heard");
    before = gain;
  }
  expect(quieter, "a rival is quieter further away");
  expect(silent, "a rival is silent from 45 units");
  expect(right, "a rival on the right is heard on the right");
  race.karts[1].z = -KART_Q(10);
  kart_sound_tick(&sound, &race, 1);
  expect(mixer.loops[1].to_left > mixer.loops[1].to_right, "a rival on the left is heard on the left");
  race.karts[0].heading = 32768;
  kart_sound_tick(&sound, &race, 1);
  expect(mixer.loops[1].to_right > mixer.loops[1].to_left, "and on the right when the player has turned round");

  /* Two players: each on the side of its view, the rival on that of the nearest player. */
  race.karts[0].heading = 0;
  race.karts[1].z = KART_Q(100);
  race.karts[2].x = 0;
  race.karts[2].z = KART_Q(98);
  race.karts[3].x = 0;
  race.karts[3].z = KART_Q(2);
  kart_sound_tick(&sound, &race, 2);
  expect(mixer.loops[0].to_left > mixer.loops[0].to_right && mixer.loops[1].to_left < mixer.loops[1].to_right, "a player's engine is on the side of its view");
  expect(mixer.loops[3].to_left > mixer.loops[3].to_right && mixer.loops[2].to_left < mixer.loops[2].to_right, "a rival is on the side of the nearest player");

  /* The ground: only off the asphalt, only while moving, only for players. */
  for (int i = 0; i < RACE_MAX_KARTS; i++) race.karts[i].on_track = 0;
  kart_sound_tick(&sound, &race, 1);
  expect(gain_of(KART_LOOP_GROUND) > 0 && gain_of(KART_LOOP_GROUND + 1) == 0, "the ground is heard under a player's kart, not under a rival's");
  const int32_t grass = mixer.loops[KART_LOOP_GROUND].to_step;
  sound.track = TRACK_COPPER_QUARRY;
  kart_sound_tick(&sound, &race, 1);
  expect(mixer.loops[KART_LOOP_GROUND].to_step > grass, "sand is higher than grass");
  race.karts[0].speed = 0;
  kart_sound_tick(&sound, &race, 1);
  expect(gain_of(KART_LOOP_GROUND) == 0, "not when it stands still");
  race.karts[0].speed = KART_Q(8);
  race.karts[0].on_track = 1;
  kart_sound_tick(&sound, &race, 1);
  expect(gain_of(KART_LOOP_GROUND) == 0, "nor on the asphalt");
}

/* Every sound that can play at once, each at its highest point: a lap or a finish for each player, one thump, all loops. */
static void never_clips(void) {
  const int64_t tune = peak_of(music[0], music_samples[0]) > peak_of(music[1], music_samples[1]) ? peak_of(music[0], music_samples[0])
                                                                                                  : peak_of(music[1], music_samples[1]);
  for (int players = 1; players <= RACE_MAX_KARTS; players++) {
    int64_t most = 0;
    for (int side = -1; side <= 1; side += 2) {
      int64_t sum = tune * MUSIC_GAIN * 256;
      for (int p = 0; p < players; p++) {
        const int pan = side * pan_of(players, p);
        sum += (int64_t)PEAK * (own_gain[players] + ground_gain[players]) * (256 + pan * 3 / 4) + (int64_t)PEAK * event_gain[players] * (256 + pan);
      }
      const int rival_pan = players == 1 ? 160 : pan_of(players, 1) * 3 / 4 + 40;
      sum += (int64_t)(RACE_MAX_KARTS - players) * PEAK * rival_gain[players] * (256 + rival_pan);
      sum += (int64_t)PEAK * thump_gain[players] * (256 + pan_of(players, 1) * (players > 1));
      if (sum > most) most = sum;
    }
    const int64_t full = (int64_t)32767 * 256 * 512;
    printf("%d players, everything at once: %d %% of full scale\n", players, (int)(most * 100 / full));
    expect(most <= full, "nothing can clip");
  }
  expect(4 * GO_SAMPLES < RATE * 4 && MIXER_VOICES >= RACE_MAX_KARTS + 1, "a finish for each player and a thump have a voice");
}

/* Karts far apart, the race running. */
static void apart(int players) {
  begin(TRACK_HAYFIELD, players, 1);
  race.state = RACE_RACING;
  for (int i = 0; i < RACE_MAX_KARTS; i++) {
    race.karts[i].x = KART_Q(60 * i);
    race.karts[i].z = 0;
  }
}

/* A tick in which karts a and b touch (a < b), or none when a < 0. Returns 1 when a thump starts. */
static int touch(int a, int b, int players) {
  const int32_t x = b >= 0 ? race.karts[b].x : 0;
  if (a >= 0) {
    race.karts[b].x = race.karts[a].x + KART_Q(KART_CONTACT_RADIUS);
    race.contacts++;
  }
  int was = 0, is = 0;
  for (int v = 0; v < MIXER_VOICES; v++) was += mixer.voices[v].samples == thump;
  kart_sound_tick(&sound, &race, players);
  for (int v = 0; v < MIXER_VOICES; v++) is += mixer.voices[v].samples == thump;
  if (a >= 0) race.karts[b].x = x;
  render_ticks(1);
  return is > was;
}

static int thumps_after(int ticks) {
  apart(1);
  int n = touch(0, 1, 1);
  for (int i = 1; i < ticks; i++) n += touch(-1, -1, 1);
  return n + touch(0, 1, 1);
}

static void contacts(void) {
  expect(thumps_after(10) == 1, "two touches 10 ticks apart are one thump");
  expect(thumps_after(30) == 2, "two touches 30 ticks apart are two");
  apart(2);
  expect(touch(2, 3, 2) == 0, "rivals that touch are not heard");
  apart(2);
  touch(1, 2, 2);
  expect(mixer.voices[0].right > mixer.voices[0].left, "a thump is on the side of the player's view");
  /* Both players touch a rival in one tick: the first one's side. */
  apart(2);
  race.karts[2].x = KART_Q(KART_CONTACT_RADIUS);
  race.karts[3].x = race.karts[1].x + KART_Q(KART_CONTACT_RADIUS);
  race.contacts += 2;
  kart_sound_tick(&sound, &race, 2);
  expect(mixer.voices[0].samples == thump && mixer.voices[0].left > mixer.voices[0].right && mixer.voices[1].samples == NULL,
         "two contacts in a tick are one thump, on the first player's side");
  apart(1);
  touch(0, 1, 1);
  expect(touch(0, 2, 1) == 0, "one thump at a time");
}

static void tune_and_pause(void) {
  static const int one[RACE_MAX_KARTS] = {0, 1, 0, 0}, two[RACE_MAX_KARTS] = {1, 0, 1, 0}, none[RACE_MAX_KARTS] = {0};
  static const int good[RACE_MAX_KARTS] = {MODEL_GOOD};
  expect(kart_sound_press(1, 2, one) == 0 && kart_sound_press(0, 2, one) == 1, "Square turns the music off and on");
  expect(kart_sound_press(1, 3, two) == 1 && kart_sound_press(0, 3, two) == 0, "two in one frame change it twice");
  expect(kart_sound_press(1, 4, none) == 1 && kart_sound_press(0, 4, none) == 0, "nobody pressed: no change");
  expect(kart_sound_press(1, 1, one) == 1, "a pad that is no player changes nothing");

  /* The select: the chosen track's tune, and only that. */
  begin(TRACK_HAYFIELD, 1, 1);
  kart_sound_select(&sound, TRACK_HAYFIELD);
  render_ticks(60);
  expect(gain_of(KART_LOOP_MUSIC) > 0 && gain_of(KART_LOOP_MUSIC + 1) == 0 && !all_zero(), "the select plays the first track's tune");
  kart_sound_select(&sound, TRACK_COPPER_QUARRY);
  render_ticks(2);
  expect(mixer.loops[KART_LOOP_MUSIC].left == 0 && mixer.loops[KART_LOOP_MUSIC + 1].left > 0, "and the second's when it is chosen");
  kart_sound_music(&sound, 0);
  render_ticks(3);
  expect(tunes_silent() && all_zero(), "music off is silent in the select");
  kart_sound_music(&sound, 1);
  render_ticks(2);
  expect(mixer.loops[KART_LOOP_MUSIC + 1].left > 0, "and on again it plays");

  /* The countdown, with a pause in it: no tune until GO, then from its first sample. */
  memset(hands, 0, sizeof hands);
  race_init(&race, &track, RACE_MAX_KARTS);
  kart_sound_race(&sound, &race, TRACK_HAYFIELD, 1);
  kart_sound_select(&sound, TRACK_HAYFIELD);
  render_ticks(30);
  kart_sound_race(&sound, &race, TRACK_HAYFIELD, 1);
  int quiet = 1, started = 0;
  while (race.state == RACE_COUNTDOWN) {
    if (race.tick == 60 || race.tick == 90) {
      kart_sound_pause(&sound, race.tick == 60);
      if (gain_of(KART_LOOP_MUSIC) != 0) quiet = 0;
      render_ticks(20);
      if (race.tick == 60 && !karts_silent()) quiet = 0;
    }
    model_tick(good, 1, 1);
    if (race.events & RACE_EV_GO) started = mixer.loops[KART_LOOP_MUSIC].pos == 0 && gain_of(KART_LOOP_MUSIC) > 0;
    else if (gain_of(KART_LOOP_MUSIC) != 0) quiet = 0;
    render_ticks(1);
  }
  expect(quiet, "no tune in the countdown, also after a pause");
  expect(started, "the tune starts from its beginning at GO");

  /* A pause in the race. */
  while (race.timer < 300) {
    model_tick(good, 1, 1);
    render_ticks(1);
  }
  const int32_t full = gain_of(KART_LOOP_MUSIC);
  expect(mixer.loops[0].left > 0, "an engine runs in the race");
  kart_sound_pause(&sound, 1);
  render_ticks(60);
  expect(karts_silent(), "a pause silences the karts");
  expect(gain_of(KART_LOOP_MUSIC) == full / 3 && !all_zero(), "and leaves the tune at a third");
  kart_sound_pause(&sound, 0);
  expect(gain_of(KART_LOOP_MUSIC) == full, "which is full again after it");

  /* After a lap the tune is at half for 45 ticks, and so after a finish. */
  int laps = 0, halves = 1, half = 0;
  while (race.state != RACE_OVER) {
    model_tick(good, 1, 1);
    if (race.events & (RACE_EV_LAP(0) | RACE_EV_FINISH(0))) {
      laps++;
      half = 45;
    }
    if (race.state == RACE_RACING && gain_of(KART_LOOP_MUSIC) != (half > 0 ? full / 2 : full)) halves = 0;
    if (half > 0) half--;
  }
  expect(laps == 3 && halves, "the tune is at half for 45 ticks after each lap and the finish, and only then");

  /* After RACE OVER the karts are silent; with the music off everything is. */
  for (int i = 0; i < 90; i++) {
    model_tick(good, 1, 1);
    render_ticks(1);
  }
  expect(karts_silent() && !all_zero(), "after the race only the tune plays");
  kart_sound_music(&sound, 0);
  for (int i = 0; i < 30; i++) {
    model_tick(good, 1, 1);
    render_ticks(1);
  }
  expect(tunes_silent() && all_zero(), "and nothing with the music off");
  begin(TRACK_HAYFIELD, 1, 1);
  kart_sound_music(&sound, 0);
  quiet = 1;
  while (race.timer < 600) {
    model_tick(good, 1, 1);
    render_ticks(1);
    if (!tunes_silent()) quiet = 0;
  }
  expect(quiet, "music off is silent in the race");
}

/* Player 1 on the grass or sand, so that its ground is heard and not only its engine, and then a second without a tick. */
static void drive_off(int which) {
  begin(which, 1, 1);
  race.state = RACE_RACING;
  race.karts[0].on_track = 0;
  race.karts[0].speed = KART_Q(8);
  kart_sound_tick(&sound, &race, 1);
  render_ticks(60);
}

static void ground_stops(void) {
  for (int t = 0; t < TRACKS; t++) {
    drive_off(t);
    const int32_t slow = mixer.loops[KART_LOOP_GROUND].to_step;
    race.karts[0].speed = KART_Q(20);
    kart_sound_tick(&sound, &race, 1);
    expect(mixer.loops[KART_LOOP_GROUND].to_step > slow, "the ground's tone rises with the speed");
  }

  drive_off(TRACK_HAYFIELD);
  expect(mixer.loops[0].left > 0 && mixer.loops[KART_LOOP_GROUND].left > 0, "engine and ground are heard on the grass");
  kart_sound_pause(&sound, 1);
  render_ticks(60);
  expect(karts_silent(), "a pause on the grass silences both");

  drive_off(TRACK_HAYFIELD);
  kart_sound_select(&sound, TRACK_HAYFIELD);
  render_ticks(60);
  expect(karts_silent(), "and so does the select");

  drive_off(TRACK_HAYFIELD);
  race.state = RACE_OVER;
  kart_sound_tick(&sound, &race, 1);
  render_ticks(60);
  expect(karts_silent(), "and the end of the race");
}

/* The share of the whole seconds of a race in which the tone changes by less than 1 %, for a lone player on both tracks. */
static void no_drone(void) {
  static const int who[3] = {MODEL_GOOD, MODEL_CASUAL, MODEL_BEGINNER};
  int most = 0;
  for (int n = 0; n < 3 * TRACKS * 4; n++) {
    int seconds = 0, same = 0, ticks = 0;
    int32_t low = 0, high = 0;
    begin(n / 3 % TRACKS, 1, 1 + (uint32_t)(n / 6));
    memset(hands, 0, sizeof hands);
    while (race.state != RACE_OVER && !race.karts[0].finished) {
      model_tick(&who[n % 3], 1, 1 + (uint32_t)(n / 6));
      if (race.karts[0].lap < 1) continue;
      const int32_t tone = mixer.loops[0].to_step;
      if (ticks == 0 || tone < low) low = tone;
      if (ticks == 0 || tone > high) high = tone;
      if (++ticks < KART_TICK_HZ) continue;
      ticks = 0;
      seconds++;
      same += high - low < high / 100;
    }
    if (seconds == 0 || same * 100 / seconds > most) most = seconds == 0 ? 100 : same * 100 / seconds;
    memset(mixer.voices, 0, sizeof mixer.voices); /* nothing was rendered */
  }
  printf("seconds with a flat tone: at most %d %%\n", most);
  expect(most <= 15, "at most 15 % of a race has a flat tone");
}

/* The energy of one side of out, in whole numbers. */
static int64_t energy(int side) {
  int64_t sum = 0;
  for (int i = side; i < 2 * TICK_FRAMES; i += 2) {
    const int64_t v = (int64_t)(out[i] * 8388608.0f) / 256;
    sum += v * v;
  }
  return sum;
}

/* Whole races: every sound of the countdown, a lap or a finish against everything else in its first tick, in the ear that
 * hears it best; nothing clamped; every contact found, and thumps only for the players'. */
static void loudness(void) {
  static const int who[RACE_MAX_KARTS] = {MODEL_CASUAL, MODEL_GOOD, MODEL_BEGINNER, MODEL_EXPERT};
  int32_t weakest[RACE_MAX_KARTS + 1] = {INT32_MAX, INT32_MAX, INT32_MAX, INT32_MAX, INT32_MAX};
  int events = 0, too_quiet = 0, missed = 0, wrong = 0, thumps = 0, most_at_once = 0;
  int32_t top = 0;
  for (int players = 1; players <= RACE_MAX_KARTS; players++) { /* the tracks in turn */
    const uint32_t seed = 1;
    begin((players - 1) % TRACKS, players, seed);
    memset(hands, 0, sizeof hands);
    while (race.state != RACE_OVER) {
      const uint32_t before = race.contacts;
      int voices = 0, now = 0;
      for (int v = 0; v < MIXER_VOICES; v++) voices += mixer.voices[v].samples == thump;
      model_tick(who, players, seed);
      for (int v = 0; v < MIXER_VOICES; v++) now += mixer.voices[v].samples == thump;
      if (now > most_at_once) most_at_once = now;
      thumps += now > voices;
      if (race.contacts != before) {
        int any = 0, players_own = 0;
        for (int i = 0; i < RACE_MAX_KARTS; i++)
          for (int j = i + 1; j < RACE_MAX_KARTS; j++)
            if (sound.apart[i][j] == 0) {
              any = 1;
              if (i < players) players_own = 1;
            }
        missed += !any;
        wrong += now > voices && !players_own;
      } else {
        wrong += now > voices;
      }
      int event = (race.events & (RACE_EV_BEEP | RACE_EV_GO)) != 0;
      for (int p = 0; p < players; p++) event |= (race.events & (RACE_EV_LAP(p) | RACE_EV_FINISH(p))) != 0;
      if (event) {
        struct mixer rest = mixer, alone = mixer;
        int64_t e[2], b[2];
        memset(rest.voices, 0, sizeof rest.voices);
        memset(alone.loops, 0, sizeof alone.loops);
        mixer_render(&rest, out, TICK_FRAMES);
        b[0] = energy(0);
        b[1] = energy(1);
        mixer_render(&alone, out, TICK_FRAMES);
        e[0] = energy(0);
        e[1] = energy(1);
        const int side = e[1] > e[0];
        events++;
        const int32_t ratio = (int32_t)(e[side] * 1000 / (b[side] + 1));
        if (ratio < weakest[players]) weakest[players] = ratio;
        too_quiet += ratio < (players <= 2 ? 3162 : 2512); /* 5 dB, and 4 dB with the quieter sounds of 3 and 4 players */
      }
      mixer_render(&mixer, out, TICK_FRAMES);
      for (int i = 0; i < 2 * TICK_FRAMES; i++) {
        const int32_t v = absolute((int32_t)(out[i] * 32768.0f));
        if (v > top) top = v;
      }
    }
  }
  printf("4 races: %d events, %d thumps, highest sample %d %% of full scale\n", events, thumps, (int)(top * 100 / 32768));
  printf("weakest event with 1 to 4 players: %d, %d, %d, %d thousandths of the rest's energy\n", (int)weakest[1], (int)weakest[2],
         (int)weakest[3], (int)weakest[4]);
  expect(events > 40 && too_quiet == 0, "the countdown, a lap and a finish are clearly above the rest");
  expect(missed == 0, "every contact is found");
  expect(wrong == 0, "a thump is only for a player's contact");
  expect(thumps > 2 && most_at_once == 1, "thumps are heard, one at a time");
}

#endif

int main(void) {
  kart_sound_init(&sound, &mixer);
  mixer_init(&mixer);
  hashes();
#ifndef KART_SOUND_ONLY_HASHES
  waves();
  engines();
  never_clips();
  contacts();
  tune_and_pause();
  ground_stops();
  no_drone();
  loudness();
#endif
  printf("kart_sound_test: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
