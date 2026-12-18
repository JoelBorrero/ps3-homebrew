/* Fixed-step game logic: how many logic steps of 1/hz seconds to run for the time that has passed
 * (engine/src/fixedstep.c). Portable C11, integers only, so it never drifts: at 60 Hz, 10 seconds are exactly 600
 * steps at any frame rate.
 * Byte order: plain integers in the machine's own order; nothing here leaves the machine. */
#ifndef ENGINE_FIXEDSTEP_H
#define ENGINE_FIXEDSTEP_H

#include <stdint.h>

/* The longest gap counted between two calls of fixedstep_advance, in microseconds (10 s). */
#define FIXEDSTEP_MAX_GAP_US 10000000u

struct fixedstep {
  uint32_t hz, max_steps;
  int started;
  uint64_t last_us;
  /* Time not yet run, in microseconds times hz: one step costs 1,000,000. Always below 1,000,000 between calls. */
  uint64_t acc;
  /* Whole steps dropped because more than max_steps were due at once. */
  uint64_t dropped;
};

/* Sets up f for hz steps per second (1 to 1000) and at most max_steps steps per call (1 to 100). Returns 0, or -1
 * (f unchanged) when f is NULL or a value is out of range. */
int fixedstep_init(struct fixedstep *f, uint32_t hz, uint32_t max_steps);

/* The number of logic steps to run now, at time now_us (microseconds from any fixed point). The first call only
 * records the time and returns 0. A clock that went backwards counts as no time (and the new time is kept); a gap
 * longer than FIXEDSTEP_MAX_GAP_US counts as that long. More than max_steps due runs max_steps and drops the rest of
 * the backlog in whole steps (the fraction of a step is kept), adding them to f->dropped. Returns 0 when f is NULL. */
int fixedstep_advance(struct fixedstep *f, uint64_t now_us);

/* How far the time is towards the next step, in thousandths (0 to 999), for drawing between steps. */
int fixedstep_alpha(const struct fixedstep *f);

#endif
