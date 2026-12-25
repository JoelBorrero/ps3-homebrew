/* Host test that no cut across the grass or the sand is faster than the road, on every track. A scripted driver without
 * mistakes drives a flying lap on the short way round. Then, for each cut, it drives that lap again: at one place it
 * leaves for another one further along the lap, in a straight line, and drives on from there. All places are 10 units
 * apart and a cut has no greatest length; cuts that save less than 20 units of road are left out. Cuts over the finish
 * line are left out too: a cut ends in the lap it starts in. A cut that the race does not count costs a whole lap more,
 * so only counted ones can be fast. Some do count: from point 9 to 14 on COPPER QUARRY, over the first tight part, the
 * kart's tracker finds each next segment, so the checkpoint is marked; it costs time all the same. A cut may gain
 * 0.1 s: the driver follows its line a little better or worse from lap to lap.
 * Integers only; exits 0 only when all pass. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../../game/kart/src/bot.c"
#include "../../game/kart/src/kart.c"
#include "../../game/kart/src/race.c"
#include "../../game/kart/src/track.c"
#include "../../game/kart/src/trig_table.c"

#include "../kart/models.h"

#define PLACES 10            /* units between two places */
#define MAX_PLACES 100       /* room for a lap of 1,000 units */
#define SAVES 20             /* units of road that a cut saves at least */
#define NOISE 6              /* ticks that a cut may gain */
#define LATE 60              /* ticks behind the lap on the road: a cut so late is given up */
#define SHARE 80             /* percent of the short way round that the driver follows */
#define GIVE_UP 6000         /* ticks */

static struct track track;
static struct bots bots; /* lends its line */

/* Where the driver wants to be at distance d along the lap. */
static void line_point(int32_t d, int32_t *x, int32_t *z) {
  track_point_at(&track, d, line_at(&bots, &track, d) * SHARE / 100, x, z);
}

static int64_t distance2(int64_t ax, int64_t az, int64_t bx, int64_t bz) {
  return (ax - bx) * (ax - bx) + (az - bz) * (az - bz);
}

/* One tick: kart 0 drives towards (x, z). */
static void drive_to(struct race *r, int32_t x, int32_t z) {
  struct kart_input in[RACE_MAX_KARTS] = {{0, 0, 0}};
  in[0] = steer_to(&r->karts[0], x, z, 1);
  race_step(r, in);
}

/* The ticks of the second lap on the road, or GIVE_UP: the driver aims ahead units along the road. at[n] becomes the
 * race when the kart passes place n of that lap, for the cuts to start from, and *start the timer when the lap began.
 * */
static int32_t road_lap(int ahead, struct race at[MAX_PLACES], int32_t *start) {
  static struct race r;
  int n = 0;
  race_init(&r, &track, 1);
  r.state = RACE_RACING;
  while (r.timer < GIVE_UP) {
    const struct kart *k = &r.karts[0];
    int32_t x, z;
    while (k->lap == 2 && n < MAX_PLACES && k->dist >= KART_Q(PLACES) * n) at[n++] = r;
    line_point(k->dist + KART_Q(ahead), &x, &z);
    drive_to(&r, x, z);
    if (!(r.events & RACE_EV_LAP(0))) continue;
    if (k->lap == 3) return r.timer - *start;
    *start = r.timer;
  }
  return GIVE_UP;
}

/* The lap that leaves the road at place from and goes straight to place to, then on along the road: the timer when it
 * counts, or GIVE_UP as soon as it is more than LATE ticks behind the lap on the road, whose races at[] holds. The
 * driver is there within 3 units, or when it is on the asphalt just before or after it. */
static int32_t cut_lap(const struct race at[MAX_PLACES], int ahead, int from, int to) {
  struct race r = at[from];
  const struct kart *k = &r.karts[0];
  const int32_t there = KART_Q(PLACES) * to;
  int cutting = 1;
  while (r.timer <= at[cutting ? to : k->dist / KART_Q(PLACES)].timer + LATE) {
    int32_t x, z;
    line_point(there, &x, &z);
    if (distance2(k->x, k->z, x, z) < (int64_t)KART_Q(3) * KART_Q(3) ||
        (k->on_track && k->dist >= there - KART_Q(3) && k->dist < there + KART_Q(30)))
      cutting = 0;
    if (!cutting) line_point(k->dist + KART_Q(ahead), &x, &z);
    drive_to(&r, x, z);
    if (r.events & RACE_EV_LAP(0)) return r.timer;
  }
  return GIVE_UP;
}

/* Returns 1 when no cut beats the road on this track. */
static int one_track(int which) {
  if (track_init(&track, which) != 0 || bots_init(&bots, &track, BOTS_HARD, 1) != 0) return 0;
  static struct race at[MAX_PLACES], trial[MAX_PLACES];
  int32_t road = GIVE_UP, start = 0, best = GIVE_UP, best_to = 0, best_from = 0;
  const int places = (int)((track.length - 1) / KART_Q(PLACES)) + 1;
  int ahead = 0, cuts = 0;
  if (places > MAX_PLACES) return 0;
  for (int a = 10; a <= 16; a += 2) {
    int32_t trial_start = 0;
    const int32_t t = road_lap(a, trial, &trial_start);
    if (t >= road) continue;
    road = t;
    ahead = a;
    start = trial_start;
    memcpy(at, trial, sizeof at);
  }
  for (int from = 0; from < places; from++)
    for (int to = from + 1; to < places; to++) {
      int32_t ax, az, bx, bz;
      track_point_at(&track, KART_Q(PLACES) * from, 0, &ax, &az);
      track_point_at(&track, KART_Q(PLACES) * to, 0, &bx, &bz);
      const int64_t road_only = (int64_t)KART_Q(PLACES) * (to - from) - KART_Q(SAVES);
      if (road_only <= 0 || distance2(ax, az, bx, bz) > road_only * road_only) continue;
      cuts++;
      const int32_t end = cut_lap(at, ahead, from, to);
      if (end == GIVE_UP || end - start >= best) continue;
      best = end - start;
      best_from = from * PLACES;
      best_to = to * PLACES;
    }
  const int ok = road < GIVE_UP && cuts > 100 && best >= road - NOISE;
  printf("%s %s: the road takes %d ticks; of %d cuts ", ok ? "ok  " : "FAIL", track_names[which], (int)road, cuts);
  if (best == GIVE_UP) printf("none comes near\n");
  else printf("the fastest takes %d, from %d to %d\n", (int)best, (int)best_from, (int)best_to);
  return ok;
}

int main(void) {
  int ok = 1;
  for (int i = 0; i < TRACKS; i++) ok &= one_track(i);
  printf("kart_cuts: %s\n", ok ? "all passed" : "FAILED");
  return ok ? 0 : 1;
}
