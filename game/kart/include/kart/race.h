/* The race (game/kart/src/race.c): a 3-second countdown, racing, each kart finishing after 3 laps, and the race
 * over when every kart has finished or 60 s after the first finisher. Portable C11, integers only; one race_step is
 * one tick at 60 ticks a second, and the same inputs always give the same state, bit for bit, on every machine.
 * Laps: the lap is cut into 4 quarters by distance along the centre line. A kart passes checkpoint q (1 to 3) when it
 * moves forwards from quarter q - 1 into quarter q with checkpoints 1 to q - 1 already passed; a lap counts when it
 * moves from the last quarter into the first with all 3 passed, and then the checkpoints start again. Crossing the
 * line backwards counts and undoes nothing. The grid is behind the line with every checkpoint marked passed, so the
 * first crossing starts lap 1; the fourth counted crossing ends lap 3 and the kart's race. A kart is tracked by a
 * local search (its last segment and 2 either side); when it is off that window's asphalt but on another segment's
 * (after a cut across the grass), the tracker moves there without marking a checkpoint or counting a lap.
 * Positions: finished karts first, in the order they finished; then by progress, then by index.
 * Byte order: plain integers in the machine's own order; race_hash (replay.c) writes them out in a fixed order. */
#ifndef KART_RACE_H
#define KART_RACE_H

#include <stdint.h>

#include "kart.h"
#include "track.h"

#define RACE_MAX_KARTS 4
#define RACE_LAPS 3
#define RACE_COUNTDOWN_TICKS 180   /* 3 s */
#define RACE_OVER_AFTER_TICKS 3600 /* the race ends 60 s after the first finisher at the latest */

enum { RACE_COUNTDOWN = 0, RACE_RACING = 1, RACE_OVER = 2 };

/* What happened in the last race_step, one bit each (the program plays sounds from them). */
#define RACE_EV_BEEP (1u << 0)               /* the countdown shows 3, 2 or 1 */
#define RACE_EV_GO (1u << 1)                 /* the countdown ended */
#define RACE_EV_OVER (1u << 2)               /* the race is over */
#define RACE_EV_LAP(i) (1u << (4 + (i)))     /* kart i's lap counted (and it did not finish) */
#define RACE_EV_FINISH(i) (1u << (8 + (i)))  /* kart i finished */

/* Every field is an int32_t or uint32_t (race_hash writes them one by one). */
struct race {
  const struct track *track;
  int32_t karts_count;
  int32_t state;
  int32_t tick;         /* race_step calls since race_init */
  int32_t countdown;    /* ticks left in the countdown */
  int32_t timer;        /* ticks since GO; stops when the race is over */
  int32_t first_finish; /* the timer when the first kart finished, -1 before */
  int32_t finishers;
  uint32_t contacts;    /* kart-to-kart contacts so far */
  uint32_t events;      /* RACE_EV_* bits of the last race_step */
  struct kart karts[RACE_MAX_KARTS];
};

/* A race of n karts (1 to 4) on t, on the grid: 2 by 2 behind the line, facing forwards, kart 0 front left. Returns
 * 0, or -1 for n out of range. */
int race_init(struct race *r, const struct track *t, int n);

/* One tick. inputs[i] drives kart i (a finished kart gets no input). During the countdown nothing moves. */
void race_step(struct race *r, const struct kart_input inputs[RACE_MAX_KARTS]);

/* Finds kart i on the track again (from its last segment), then updates its quarter, checkpoints, lap, progress
 * and on_track (on any segment's asphalt, the whole track). race_step calls it for every kart after moving them; tests call it after placing a kart by hand. */
void race_update_progress(struct race *r, int i);

/* Sets every kart's place from finish order and progress. */
void race_update_places(struct race *r);

/* The countdown number to show: 3, 2 or 1 during the countdown, 0 after. */
int race_countdown_number(const struct race *r);

#endif
