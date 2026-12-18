/* Fixed-step accounting; see engine/include/engine/fixedstep.h. Portable C11, integers only.
 * Byte order: plain integers in the machine's own order. */
#include "engine/fixedstep.h"

#include <stddef.h>

#define STEP_COST 1000000u /* microseconds times hz in one step */

int fixedstep_init(struct fixedstep *f, uint32_t hz, uint32_t max_steps) {
  if (f == NULL || hz < 1 || hz > 1000 || max_steps < 1 || max_steps > 100) return -1;
  f->hz = hz;
  f->max_steps = max_steps;
  f->started = 0;
  f->last_us = 0;
  f->acc = 0;
  f->dropped = 0;
  return 0;
}

int fixedstep_advance(struct fixedstep *f, uint64_t now_us) {
  if (f == NULL) return 0;
  if (!f->started) {
    f->started = 1;
    f->last_us = now_us;
    return 0;
  }
  uint64_t dt = now_us > f->last_us ? now_us - f->last_us : 0;
  f->last_us = now_us;
  if (dt > FIXEDSTEP_MAX_GAP_US) dt = FIXEDSTEP_MAX_GAP_US;
  /* acc < 10^6 before, dt * hz <= 10^7 * 1000: far below 2^64. */
  f->acc += dt * f->hz;
  uint64_t steps = f->acc / STEP_COST;
  f->acc -= steps * STEP_COST;
  if (steps > f->max_steps) {
    f->dropped += steps - f->max_steps;
    steps = f->max_steps;
  }
  return (int)steps;
}

int fixedstep_alpha(const struct fixedstep *f) {
  if (f == NULL) return 0;
  return (int)(f->acc * 1000u / STEP_COST);
}
