/* The computer's drivers; see ../include/kart/bot.h. Portable C11, integers only (Q16.16, products in int64_t, no
 * shift of a negative value).
 * Byte order: plain integers in the machine's own order. */
#include "../include/kart/bot.h"

#include "../include/kart/fixed.h"
#include "../include/kart/trig.h"

#define BOT_DECIDE_EVERY 4               /* ticks between two decisions of a kart; each kart has its own tick */
#define BOT_EDGE KART_Q(5)               /* the farthest from the centre line a kart aims (the asphalt ends at 6) */
#define BOT_ROOM (KART_ONE * 26 / 10)    /* the space kept from another kart's middle (they touch at 2) */
#define BOT_TIGHTEN 200                  /* passes that pull the line tight */
#define BOT_LAP_SWING (KART_ONE * 5 / 2) /* the part of the pace that changes once a lap, units per second */
#define BOT_SECTIONS 8                   /* parts of a lap, each with its own offset and pace */

/* Tenths of a unit to Q16.16. */
#define TENTHS(n) (KART_ONE * (n) / 10)

/* What makes a level. The seed deals the three paces, each with its share of the line, to the karts. */
struct bot_level {
  int32_t pace[3];  /* units per second: above it the kart lifts the throttle (KART_TOP_SPEED is 30) */
  int32_t share[3]; /* percent of the short way round that it follows; the rest of the way to the centre line */
  int32_t swing;    /* how much the pace changes from section to section, either way */
  int32_t offset;   /* how far beside its line it aims, either way, new in every section */
  int32_t ahead;    /* how far ahead along the lap it aims */
};

/* Tune the rivals here, and only here. docs/kart.md has the times these give, and what to record again. */
static const struct bot_level bot_levels[BOTS_LEVELS] = {
    {{TENTHS(245), TENTHS(225), TENTHS(200)}, {40, 20, 0}, TENTHS(20), TENTHS(20), KART_Q(11)},
    {{TENTHS(285), TENTHS(272), TENTHS(260)}, {70, 45, 20}, TENTHS(20), TENTHS(15), KART_Q(12)},
    {{TENTHS(305), TENTHS(298), TENTHS(290)}, {95, 80, 60}, TENTHS(15), TENTHS(10), KART_Q(12)},
};

/* What a call of bot_noise is for, so that the numbers do not depend on each other. */
enum { NOISE_PACE = 1, NOISE_OFFSET = 2, NOISE_LAP = 3 };

/* A number from -1 to 1 (Q16.16) that looks random but depends only on its arguments. Unsigned, so it wraps the same
 * way on every machine. */
static int32_t bot_noise(uint32_t seed, uint32_t kart, uint32_t part, uint32_t what) {
  uint32_t h = seed * 0x9e3779b1u ^ kart * 0x85ebca77u ^ part * 0xc2b2ae3du ^ what * 0x27d4eb2fu;
  h ^= h >> 15;
  h *= 0x2c1b3c6du;
  h ^= h >> 12;
  h *= 0x297a2d39u;
  h ^= h >> 15;
  return (int32_t)(h % (2u * KART_ONE + 1u)) - KART_ONE;
}

int bots_init(struct bots *b, const struct track *t, int level, uint32_t seed) {
  if (level < 0 || level >= BOTS_LEVELS) return -1;
  b->level = level;
  b->seed = seed;
  for (int i = 0; i < RACE_MAX_KARTS; i++) {
    b->held[i].throttle = 0;
    b->held[i].brake = 0;
    b->held[i].steer = 0;
  }
  for (int i = 0; i < TRACK_POINTS; i++) b->line[i] = 0;
  /* Pull the line tight, as a string round the inside of the bends: each point moves sideways onto the straight line
   * between its two neighbours, but never past BOT_EDGE. */
  for (int n = 0; n < BOT_TIGHTEN; n++) {
    for (int i = 0; i < TRACK_POINTS; i++) {
      const int p = (i + TRACK_POINTS - 1) % TRACK_POINTS, q = (i + 1) % TRACK_POINTS;
      const int64_t ax = (int64_t)t->px[p] - kart_mul(b->line[p], t->dirz[p]);
      const int64_t az = (int64_t)t->pz[p] + kart_mul(b->line[p], t->dirx[p]);
      const int64_t dx = (int64_t)t->px[q] - kart_mul(b->line[q], t->dirz[q]) - ax;
      const int64_t dz = (int64_t)t->pz[q] + kart_mul(b->line[q], t->dirx[q]) - az;
      /* The offset s along the normal (-dirz, dirx) with (point + s * normal - a) x d = 0. */
      const int64_t above = ((t->px[i] - ax) * dz - (t->pz[i] - az) * dx) / KART_ONE;
      const int64_t below = (-(int64_t)t->dirz[i] * dz - (int64_t)t->dirx[i] * dx) / KART_ONE;
      if (below == 0) continue;
      int64_t s = -above * KART_ONE / below;
      if (s > BOT_EDGE) s = BOT_EDGE;
      if (s < -BOT_EDGE) s = -BOT_EDGE;
      b->line[i] = (int32_t)s;
    }
  }
  return 0;
}

/* The short way round at distance d along the lap: units right of the centre line. */
static int32_t line_at(const struct bots *b, const struct track *t, int32_t d) {
  d %= t->length;
  if (d < 0) d += t->length;
  int s = TRACK_POINTS - 1;
  while (s > 0 && t->cum[s] > d) s--;
  const int32_t from = b->line[s], to = b->line[(s + 1) % TRACK_POINTS];
  return from + (int32_t)((int64_t)(to - from) * (d - t->cum[s]) / t->len[s]);
}

/* How far right of the centre line k is. */
static int32_t side_of(const struct track *t, const struct kart *k) {
  const int64_t rx = (int64_t)k->x - t->px[k->seg], rz = (int64_t)k->z - t->pz[k->seg];
  return (int32_t)((rz * t->dirx[k->seg] - rx * t->dirz[k->seg]) / KART_ONE);
}

/* k's speed in the direction of the track (negative for a kart that drives the wrong way). */
static int32_t speed_along(const struct track *t, const struct kart *k) {
  const uint16_t h = (uint16_t)k->heading;
  return kart_mul(k->speed, kart_mul(kart_cos(h), t->dirx[k->seg]) + kart_mul(kart_sin(h), t->dirz[k->seg]));
}

/* How far j is ahead of k along the lap, the short way: from minus half a lap to half a lap. */
static int32_t gap_to(const struct track *t, const struct kart *k, const struct kart *j) {
  int32_t gap = j->dist - k->dist;
  if (gap > t->length / 2) gap -= t->length;
  if (gap < -t->length / 2) gap += t->length;
  return gap;
}

/* The side to aim for: want, or beside a kart that is near. Near is from 2 units behind to 4 ahead, and as much
 * farther as kart i gains in one second. Of want and the two sides of every near kart the cheapest is taken: close to
 * want, close to where the kart is now, on the road, and not where another near kart is. */
static int32_t free_side(const struct race *r, int i, int32_t want) {
  const struct track *t = r->track;
  const struct kart *k = &r->karts[i];
  const int32_t here = side_of(t, k), speed = speed_along(t, k);
  int32_t taken[RACE_MAX_KARTS], sides[1 + 2 * RACE_MAX_KARTS];
  int n = 0, count = 0;
  sides[count++] = want;
  for (int j = 0; j < r->karts_count; j++) {
    if (j == i) continue;
    const struct kart *o = &r->karts[j];
    const int32_t gap = gap_to(t, k, o);
    int32_t gain = speed - speed_along(t, o);
    if (gain < 0) gain = 0;
    if (gap < -KART_Q(2) || gap > KART_Q(4) + gain) continue;
    taken[n] = side_of(t, o);
    sides[count++] = taken[n] - BOT_ROOM;
    sides[count++] = taken[n] + BOT_ROOM;
    n++;
  }
  int64_t best_cost = -1;
  int32_t best = want;
  for (int a = 0; a < count; a++) {
    int64_t cost = (int64_t)kart_abs(sides[a] - want) + kart_abs(sides[a] - here);
    if (kart_abs(sides[a]) > BOT_EDGE) cost += KART_Q(100);
    for (int j = 0; j < n; j++)
      if (kart_abs(sides[a] - taken[j]) < BOT_ROOM) cost += KART_Q(40);
    if (best_cost < 0 || cost < best_cost) {
      best_cost = cost;
      best = sides[a];
    }
  }
  return kart_clamp(best, -BOT_EDGE, BOT_EDGE);
}

static struct kart_input decide(const struct bots *b, const struct race *r, int i) {
  const struct track *t = r->track;
  const struct kart *k = &r->karts[i];
  const struct bot_level *l = &bot_levels[b->level];
  const uint32_t kart = (uint32_t)i, lap = (uint32_t)k->lap;
  const uint32_t section = lap * BOT_SECTIONS + (uint32_t)((int64_t)k->dist * BOT_SECTIONS / t->length);
  /* Three neighbouring karts always get three different paces; the seed gives all 6 ways round. */
  const uint32_t deal = (kart * (1 + b->seed / 3 % 2) + b->seed % 3) % 3;

  const int32_t pace = l->pace[deal] + kart_mul(bot_noise(b->seed, kart, section, NOISE_PACE), l->swing) +
                       kart_mul(bot_noise(b->seed, kart, lap, NOISE_LAP), BOT_LAP_SWING);
  const int32_t aim = k->dist + l->ahead;
  const int32_t want = line_at(b, t, aim) * l->share[deal] / 100 +
                       kart_mul(bot_noise(b->seed, kart, section, NOISE_OFFSET), l->offset);

  /* Steer by the sine of the angle to the point ahead, times 4. */
  int32_t tx, tz;
  track_point_at(t, aim, free_side(r, i, kart_clamp(want, -BOT_EDGE, BOT_EDGE)), &tx, &tz);
  const int64_t vx = (int64_t)tx - k->x, vz = (int64_t)tz - k->z;
  const int64_t hx = kart_cos((uint16_t)k->heading), hz = kart_sin((uint16_t)k->heading);
  const int64_t len = kart_isqrt((uint64_t)(vx * vx + vz * vz));
  const int64_t sine = len > 0 ? (hx * vz - hz * vx) / len : 0;
  int64_t steer = sine * 127 * 4 / KART_ONE;
  if (steer > 127) steer = 127;
  if (steer < -128) steer = -128;

  struct kart_input in;
  in.throttle = k->speed > pace ? 0 : 1;
  in.brake = 0;
  in.steer = (int8_t)steer;
  return in;
}

void bots_drive(struct bots *b, const struct race *r, int first, struct kart_input inputs[RACE_MAX_KARTS]) {
  for (int i = first; i < r->karts_count; i++) {
    if (r->tick % BOT_DECIDE_EVERY == i % BOT_DECIDE_EVERY) b->held[i] = decide(b, r, i);
    inputs[i] = b->held[i];
  }
}
