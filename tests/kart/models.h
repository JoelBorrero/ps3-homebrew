/* Players made of code, for the rivals' tests (tests/host/kart_bot_test.c) and the level table (tests/kart/levels.c).
 * Two kinds: models that imitate a person who races, and odd players who do anything else. Included after
 * game/kart/src/{bot,kart,race,track,trig_table}.c, whose static functions it uses. Integers only, no clock, no other
 * randomness than bot_noise with the seed given.
 * A model decides only every few ticks, its thumb is late, it follows its own share of the short way round and
 * wanders beside it. It knows where the kart will be when its input arrives, as a person learns to. With slips it
 * keeps its last input for a moment, now and then. These are guesses, not measured people: their order can be
 * trusted more than their seconds. One person is measured: a first race on HAYFIELD took 76.5 s, the beginner's 76.7.
 * Byte order: plain integers in the machine's own order. */
#ifndef KART_TEST_MODELS_H
#define KART_TEST_MODELS_H

struct model {
  const char *name;
  int share;       /* percent of the short way round */
  int late;        /* ticks from a decision to the kart, below MODEL_QUEUE */
  int every;       /* ticks between decisions */
  int stick;       /* 1: a stick; 0: a D-pad, all or nothing */
  int ahead;       /* units ahead that it aims */
  int pace;        /* units per second above which it lets go of the throttle */
  int wander;      /* units beside its line, new 12 times a lap */
  int slip;        /* ticks that a slip lasts, 0 for none */
  int slip_every;  /* one slip in every so many ticks */
};

enum { MODEL_EXPERT, MODEL_GOOD, MODEL_CASUAL, MODEL_BEGINNER, MODEL_SLIPS, MODEL_MANY_SLIPS, MODELS };

static const struct model models[MODELS] = {
    {"expert", 80, 12, 3, 1, 13, 31, 1, 0, 0},
    {"good", 40, 14, 5, 0, 12, 31, 2, 0, 0},
    {"casual", 20, 15, 8, 0, 12, 28, 3, 0, 0},
    {"beginner", 0, 20, 12, 0, 11, 24, 5, 0, 0},
    {"beginner, slips of 0.5 s every 8 s", 0, 20, 12, 0, 11, 24, 5, 30, 480},
    {"beginner, slips of 0.75 s every 5 s", 0, 20, 12, 0, 11, 24, 5, 45, 300},
};

#define MODEL_QUEUE 32
#define MODEL_DEAD (KART_ONE * 12 / 100) /* the sine below which a D-pad is left alone */

struct model_hands {
  struct kart_input queue[MODEL_QUEUE], now;
};

/* Full throttle, steering k towards (x, z). */
static inline struct kart_input steer_to(const struct kart *k, int32_t x, int32_t z, int stick) {
  struct kart_input in = {1, 0, 0};
  const int64_t vx = (int64_t)x - k->x, vz = (int64_t)z - k->z;
  const int64_t hx = kart_cos((uint16_t)k->heading), hz = kart_sin((uint16_t)k->heading);
  const int64_t len = kart_isqrt((uint64_t)(vx * vx + vz * vz));
  const int64_t sine = len > 0 ? (hx * vz - hz * vx) / len : 0;
  if (hx * vx + hz * vz < 0) in.steer = sine < 0 ? -128 : 127;
  else if (stick) in.steer = (int8_t)kart_clamp((int32_t)(sine * 127 * 4 / KART_ONE), -128, 127);
  else in.steer = sine > MODEL_DEAD ? 127 : sine < -MODEL_DEAD ? -128 : 0;
  return in;
}

/* The model's input for kart i on this tick; h starts as zeros. b lends its line only. */
static inline struct kart_input model_input(const struct model *m, struct model_hands *h, const struct bots *b,
                                            const struct race *r, int i, uint32_t seed) {
  const struct track *t = r->track;
  int slips = 0;
  if (m->slip > 0) {
    const int32_t window = r->tick / m->slip_every, in_window = r->tick % m->slip_every;
    const int32_t start = kart_mul(kart_abs(bot_noise(seed + 7, (uint32_t)i, (uint32_t)window, 6)), m->slip_every - m->slip);
    slips = in_window >= start && in_window < start + m->slip;
  }
  if (r->tick % m->every == 0 && !slips) {
    struct kart k = r->karts[i];
    for (int d = m->late; d > 0; d--) {
      struct track_pos p;
      kart_step(&k, &h->queue[(r->tick + MODEL_QUEUE - d) % MODEL_QUEUE], t);
      track_locate(t, k.x, k.z, k.seg, &p);
      k.seg = p.seg;
      k.dist = p.dist;
      k.on_track = p.on_track;
    }
    const int32_t aim = k.dist + KART_Q(m->ahead);
    const uint32_t part = (uint32_t)k.lap * 12 + (uint32_t)((int64_t)k.dist * 12 / t->length);
    int32_t x, z;
    track_point_at(t, aim, kart_clamp(line_at(b, t, aim) * m->share / 100 + bot_noise(seed + 99, (uint32_t)i, part, 5) * m->wander,
                                      -KART_Q(6), KART_Q(6)), &x, &z);
    h->now = steer_to(&k, x, z, m->stick);
    if (k.speed > KART_Q(m->pace)) h->now.throttle = 0;
  }
  h->queue[r->tick % MODEL_QUEUE] = h->now;
  return h->queue[(r->tick + MODEL_QUEUE - m->late) % MODEL_QUEUE];
}

/* Players who do not race. */
enum { ODD_STILL, ODD_REVERSE, ODD_WRONG_WAY, ODD_PARK, ODD_HUNT, ODDS };
static const char *const odd_names[ODDS] = {"stand still", "reverse", "drive the wrong way", "park on the road", "drive at rivals"};

/* The input of kart i, an odd player, in a race whose rivals are karts first to karts_count - 1. */
static inline struct kart_input odd_input(int odd, const struct race *r, int i, int first) {
  const struct track *t = r->track;
  const struct kart *k = &r->karts[i];
  struct kart_input in = {0, 0, 0};
  int32_t x, z;
  if (odd == ODD_REVERSE) {
    in.brake = 1;
  } else if (odd == ODD_WRONG_WAY) {
    track_point_at(t, k->dist - KART_Q(10), 0, &x, &z);
    in = steer_to(k, x, z, 1);
  } else if (odd == ODD_PARK) {
    /* Side by side across the road, 150 units after the line. */
    const int32_t there = KART_Q(150);
    if (k->lap >= 1 && k->dist >= there) {
      in.brake = k->speed > 0;
    } else {
      track_point_at(t, k->dist + KART_Q(9), KART_Q(3 * i - 3), &x, &z);
      in = steer_to(k, x, z, 1);
    }
  } else if (odd == ODD_HUNT) {
    /* At the nearest rival that still races. */
    int64_t best = -1;
    int prey = first;
    for (int j = first; j < r->karts_count; j++) {
      const int64_t dx = (int64_t)r->karts[j].x - k->x, dz = (int64_t)r->karts[j].z - k->z;
      if (r->karts[j].finished || (best >= 0 && dx * dx + dz * dz >= best)) continue;
      best = dx * dx + dz * dz;
      prey = j;
    }
    in = steer_to(k, r->karts[prey].x, r->karts[prey].z, 1);
  }
  return in;
}

#endif
