/* One kart; see ../include/kart/kart.h. Portable C11, integers only (Q16.16, products in int64_t, no shift of a
 * negative value).
 * Byte order: plain integers in the machine's own order. */
#include "../include/kart/kart.h"

#include "../include/kart/fixed.h"
#include "../include/kart/trig.h"

/* A rate in units per second squared to a change of speed per tick, Q16.16. */
#define PER_TICK(units) (KART_Q(units) / KART_TICK_HZ)

static void clamp_world(struct kart *k, const struct track *t) {
  k->x = kart_clamp(k->x, t->min_x, t->max_x);
  k->z = kart_clamp(k->z, t->min_z, t->max_z);
}

/* Moves v towards 0 by step, never past it. */
static int32_t towards_zero(int32_t v, int32_t step) {
  if (v > 0) return v > step ? v - step : 0;
  if (v < 0) return v < -step ? v + step : 0;
  return 0;
}

void kart_step(struct kart *k, const struct kart_input *in, const struct track *t) {
  int32_t v = k->speed;
  if (in->brake) {
    if (v > 0) {
      v -= PER_TICK(KART_BRAKE);
      if (v < 0) v = 0;
    } else {
      v -= PER_TICK(KART_REVERSE_ACCEL);
      if (v < -KART_Q(KART_REVERSE_TOP)) v = -KART_Q(KART_REVERSE_TOP);
    }
  } else if (in->throttle) {
    if (v < 0) {
      v += PER_TICK(KART_BRAKE);
      if (v > 0) v = 0;
    } else {
      v += PER_TICK(KART_ACCEL);
      if (v > KART_Q(KART_TOP_SPEED)) v = KART_Q(KART_TOP_SPEED);
    }
  } else {
    v = towards_zero(v, PER_TICK(KART_COAST));
  }
  if (!k->on_track) {
    /* The grass: anything faster than KART_GRASS_TOP either way slows down hard. */
    if (v > KART_Q(KART_GRASS_TOP)) {
      v -= PER_TICK(KART_GRASS_DECEL);
      if (v < KART_Q(KART_GRASS_TOP)) v = KART_Q(KART_GRASS_TOP);
    } else if (v < -KART_Q(KART_GRASS_TOP)) {
      v += PER_TICK(KART_GRASS_DECEL);
      if (v > -KART_Q(KART_GRASS_TOP)) v = -KART_Q(KART_GRASS_TOP);
    }
  }
  k->speed = v;

  /* Steering: full rate at KART_TURN_FULL_SPEED and above, less below, none standing still; reversed backwards. */
  const int64_t full = KART_Q(KART_TURN_FULL_SPEED);
  int64_t s = kart_abs(v);
  if (s > full) s = full;
  int64_t turn = (int64_t)in->steer * KART_TURN_PER_TICK * s / (127 * full);
  if (v < 0) turn = -turn;
  k->heading = (int32_t)(((int64_t)k->heading + turn + 65536) % 65536);

  /* Position: speed along the heading, one tick's worth. */
  const uint16_t h = (uint16_t)k->heading;
  k->x += kart_mul(v, kart_cos(h)) / KART_TICK_HZ;
  k->z += kart_mul(v, kart_sin(h)) / KART_TICK_HZ;
  clamp_world(k, t);
}

int kart_contact(struct kart *a, struct kart *b, const struct track *t) {
  const int64_t dx = (int64_t)b->x - a->x, dz = (int64_t)b->z - a->z;
  const int64_t r = KART_Q(KART_CONTACT_RADIUS);
  if (dx >= r || dx <= -r || dz >= r || dz <= -r) return 0;
  const int64_t d2 = dx * dx + dz * dz;
  if (d2 >= r * r) return 0;
  const int64_t d = kart_isqrt((uint64_t)d2);
  int64_t ux = KART_ONE, uz = 0; /* the same point: push along +x */
  if (d > 0) {
    ux = dx * KART_ONE / d;
    uz = dz * KART_ONE / d;
  }
  const int64_t overlap = r - d, half = overlap / 2, rest = overlap - half;
  a->x -= (int32_t)(ux * half / KART_ONE);
  a->z -= (int32_t)(uz * half / KART_ONE);
  b->x += (int32_t)(ux * rest / KART_ONE);
  b->z += (int32_t)(uz * rest / KART_ONE);
  clamp_world(a, t);
  clamp_world(b, t);
  return 1;
}
