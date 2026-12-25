/* What the race sounds like (game/kart/src/sound.c) and its tunes (music.c): engines, the ground, contacts, the countdown,
 * laps and finishes, all made in code when the program starts, and played by the engine's mixer. It reads struct race and
 * never writes it, so the race and its hashes do not know of it.
 * Every function but kart_sound_init and kart_sound_press uses the mixer: a program whose mixer is read in another thread
 * locks it around each call. None prints or waits.
 * Portable C11, integers only; the same race gives the same samples on every machine.
 * Byte order: plain integers in the machine's own order. */
#ifndef KART_SOUND_H
#define KART_SOUND_H

#include <stdint.h>

#include "engine/mixer.h"
#include "race.h"

#define KART_SOUND_RATE 48000

/* The mixer's loops: an engine for each kart, the ground under each player's kart, a tune for each track. */
enum { KART_LOOP_ENGINE = 0, KART_LOOP_GROUND = RACE_MAX_KARTS, KART_LOOP_MUSIC = 2 * RACE_MAX_KARTS };

struct kart_sound {
  struct mixer *mixer;
  int players;                  /* 1 to RACE_MAX_KARTS */
  int track;                    /* whose tune and ground are heard */
  int music_on;                 /* the players' choice */
  int tune_gain;                /* the tune's gain when the music is on; 0 from the race's start to GO */
  int32_t duck;                 /* ticks left of the tune at half, after a lap or a finish */
  uint32_t contacts;            /* race.contacts after the last tick */
  int32_t strain[RACE_MAX_KARTS];  /* how hard each engine works: 256 gains speed, 128 holds it */
  int32_t heading[RACE_MAX_KARTS], speed[RACE_MAX_KARTS]; /* after the last tick */
  int32_t apart[RACE_MAX_KARTS][RACE_MAX_KARTS]; /* ticks since karts i and j (i < j) touched, at most 1000 */
};

/* Makes every wave and both tunes, once (some tenths of a second), and sets s up on m, which mixer_init has set up. The
 * music is on. The waves are shared: one struct kart_sound at a time. */
void kart_sound_init(struct kart_sound *s, struct mixer *m);

/* Each frame of the select: engines silent, the chosen track's tune. */
void kart_sound_select(struct kart_sound *s, int track);

/* After race_init: a new race on track. The tune is silent until GO. */
void kart_sound_race(struct kart_sound *s, const struct race *r, int track, int players);

/* After every race_step. Karts 0 to players - 1 are the players'; the number may grow in the countdown. */
void kart_sound_tick(struct kart_sound *s, const struct race *r, int players);

/* The race stops (paused 1) or goes on: engines silent, the tune at a third. A tune that was silent stays so. */
void kart_sound_pause(struct kart_sound *s, int paused);

/* Turns the music on or off. */
void kart_sound_music(struct kart_sound *s, int on);

/* One frame of the select: whether the music is on after it. Each player who has pressed the button changes it. It
 * changes nothing in the race, so players who are ready may do so too. */
int kart_sound_press(int on, int players, const int pressed[RACE_MAX_KARTS]);

/* The tunes: 32 bars of 16 steps, mono, at half the mixer's rate. */
#define KART_MUSIC_STEPS (32 * 16)
#define KART_MUSIC_MAX (KART_MUSIC_STEPS * 3200) /* samples of the longest */

/* Writes the tune of a track to out, which has room for KART_MUSIC_MAX, and returns its length. */
uint32_t kart_music_make(int track, int16_t *out);

/* v louder without a higher peak: past knee, either way, only a quarter counts. */
static inline int16_t kart_sound_soften(int32_t v, int32_t knee) {
  if (v > knee) v = knee + (v - knee) / 4;
  if (v < -knee) v = -knee + (v + knee) / 4;
  return (int16_t)v;
}

#endif
