/* The race; see ../include/kart/race.h. Portable C11, integers only.
 * Byte order: plain integers in the machine's own order. */
#include "../include/kart/race.h"

#include "../include/kart/fixed.h"
#include "../include/kart/trig.h"

#define GRID_FRONT 4 /* units behind the line: the front row */
#define GRID_BACK 9  /* the back row */
#define GRID_SIDE KART_ONE * 5 / 2 /* 2.5 units either side of the centre line, Q16.16 */

/* The table angle (a multiple of 64) whose direction is closest to (dx, dz), a unit vector in Q16.16. */
static int32_t heading_of(int32_t dx, int32_t dz) {
  int64_t best = 0;
  int32_t best_a = 0;
  for (int32_t a = 0; a < 65536; a += 64) {
    const int64_t dot = (int64_t)dx * kart_cos((uint16_t)a) + (int64_t)dz * kart_sin((uint16_t)a);
    if (a == 0 || dot > best) {
      best = dot;
      best_a = a;
    }
  }
  return best_a;
}

int race_init(struct race *r, const struct track *t, int n) {
  if (n < 1 || n > RACE_MAX_KARTS) return -1;
  r->track = t;
  r->karts_count = n;
  r->state = RACE_COUNTDOWN;
  r->tick = 0;
  r->countdown = RACE_COUNTDOWN_TICKS;
  r->timer = 0;
  r->first_finish = -1;
  r->finishers = 0;
  r->contacts = 0;
  r->events = 0;
  const int last = TRACK_POINTS - 1;
  const int32_t heading = heading_of(t->dirx[last], t->dirz[last]);
  for (int i = 0; i < RACE_MAX_KARTS; i++) {
    struct kart *k = &r->karts[i];
    const int32_t back = KART_Q(i < 2 ? GRID_FRONT : GRID_BACK);
    const int32_t side = i % 2 == 0 ? -(GRID_SIDE) : GRID_SIDE;
    track_point_at(t, t->length - back, side, &k->x, &k->z);
    k->speed = 0;
    k->heading = heading;
    k->on_track = 1;
    k->seg = last;
    k->dist = 0;
    k->quarter = 3;
    k->checkpoint = 3; /* all passed: the first crossing starts lap 1 */
    k->lap = 0;
    k->progress = 0;
    k->finished = 0;
    k->finish_time = 0;
    k->place = i + 1;
  }
  for (int i = 0; i < n; i++) race_update_progress(r, i);
  race_update_places(r);
  r->events = 0;
  return 0;
}

void race_update_progress(struct race *r, int i) {
  const struct track *t = r->track;
  struct kart *k = &r->karts[i];
  struct track_pos p;
  track_locate(t, k->x, k->z, k->seg, &p);
  /* Off the asphalt of the tracker's window but on the asphalt of another segment (after a cut across the grass):
   * move the tracker there, without marking a checkpoint or counting a lap, so a cut earns nothing but the kart is
   * not slowed on the road. Segments that share no point are more than TRACK_WIDTH + TRACK_MARGIN apart, so a kart
   * on the asphalt belongs to one place on the track. */
  int resync = 0;
  if (!p.on_track) {
    int32_t s;
    if (track_on_asphalt(t, k->x, k->z, &s)) {
      track_locate(t, k->x, k->z, s, &p);
      resync = 1;
    }
  }
  k->seg = p.seg;
  k->dist = p.dist;
  k->on_track = p.on_track;
  int32_t q = (int32_t)((int64_t)p.dist * 4 / t->length);
  if (q > 3) q = 3;
  const int32_t old = k->quarter;
  if (resync) {
    /* Moved by the resync: the quarter only. */
  } else if (old == 3 && q == 0) {
    if (k->checkpoint == 3 && !k->finished) {
      k->lap++;
      k->checkpoint = 0;
      if (k->lap > RACE_LAPS) {
        k->finished = 1;
        k->finish_time = r->timer;
        r->finishers++;
        if (r->first_finish < 0) r->first_finish = r->timer;
        r->events |= RACE_EV_FINISH(i);
      } else if (k->lap > 1) {
        r->events |= RACE_EV_LAP(i);
      }
    }
  } else if (q == old + 1 && k->checkpoint == old) {
    k->checkpoint = q;
  }
  k->quarter = q;
  /* Behind the line: in a quarter whose checkpoint was not reached since the last counted lap, which only a kart
   * that went backwards over the line (or a kart on the grid going backwards) can be. */
  const int64_t since = q > k->checkpoint ? (int64_t)p.dist - t->length : (int64_t)p.dist;
  k->progress = (int32_t)((int64_t)(k->lap - 1) * t->length + since);
}

/* 1 when kart a ranks ahead of kart b (a < b by index). */
static int ahead(const struct kart *a, const struct kart *b) {
  if (a->finished != b->finished) return a->finished;
  if (a->finished) {
    if (a->finish_time != b->finish_time) return a->finish_time < b->finish_time;
  }
  if (a->progress != b->progress) return a->progress > b->progress;
  return 1; /* the lower index */
}

void race_update_places(struct race *r) {
  for (int i = 0; i < r->karts_count; i++) {
    int place = 1;
    for (int j = 0; j < r->karts_count; j++) {
      if (j == i) continue;
      if (j < i ? ahead(&r->karts[j], &r->karts[i]) : !ahead(&r->karts[i], &r->karts[j])) place++;
    }
    r->karts[i].place = place;
  }
}

int race_countdown_number(const struct race *r) {
  if (r->state != RACE_COUNTDOWN) return 0;
  return (r->countdown + 59) / 60;
}

void race_step(struct race *r, const struct kart_input inputs[RACE_MAX_KARTS]) {
  r->events = 0;
  if (r->state == RACE_OVER) return;
  r->tick++;
  if (r->state == RACE_COUNTDOWN) {
    if (r->countdown % 60 == 0) r->events |= RACE_EV_BEEP;
    r->countdown--;
    if (r->countdown <= 0) {
      r->countdown = 0;
      r->state = RACE_RACING;
      r->events |= RACE_EV_GO;
    }
    return;
  }
  r->timer++;
  static const struct kart_input none = {0, 0, 0};
  for (int i = 0; i < r->karts_count; i++) {
    struct kart *k = &r->karts[i];
    kart_step(k, k->finished ? &none : &inputs[i], r->track);
  }
  for (int i = 0; i < r->karts_count; i++)
    for (int j = i + 1; j < r->karts_count; j++)
      r->contacts += (uint32_t)kart_contact(&r->karts[i], &r->karts[j], r->track);
  for (int i = 0; i < r->karts_count; i++) race_update_progress(r, i);
  race_update_places(r);
  if (r->finishers == r->karts_count ||
      (r->first_finish >= 0 && r->timer - r->first_finish >= RACE_OVER_AFTER_TICKS)) {
    r->state = RACE_OVER;
    r->events |= RACE_EV_OVER;
  }
}
