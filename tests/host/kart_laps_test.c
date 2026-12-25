/* Host test for the kart race's lap rule and positions (game/kart/src/race.c). Karts are placed by hand on the
 * centre line in small steps (race_update_progress after each), never driven, so each case is exact:
 *   the grid start (the first crossing starts lap 1 and counts no finished lap), a full lap forwards (one lap),
 *   back and forth over the line (no lap), a whole lap backwards then forwards over the line (no lap), a step that
 *   skips the last segment at the line (the lap still counts), reversing from the grid, three laps to the finish,
 *   positions (ahead by progress; reversing over the line drops a kart behind, never ahead; finishers first), and
 *   cuts across the grass or the sand, two on each track: nothing gained, the kart on the asphalt again
 *   afterwards (on_track, so not slowed), the next full lap counted once.
 * Every case runs on every track. Integers only (no libm), so .pipeline/017-kart-racer/checks.sh can build it with
 * UBSan alone. Prints one line per failure and a summary; exits 0 only when every check passes. */
#include <stdint.h>
#include <stdio.h>

#include "../../game/kart/src/kart.c"
#include "../../game/kart/src/race.c"
#include "../../game/kart/src/track.c"
#include "../../game/kart/src/trig_table.c"

#define STEP KART_Q(2) /* 2 units per placement: far less than a segment */

static int failures, checks;
static struct track track;

static void expect(int ok, const char *what) {
  checks++;
  if (!ok) {
    failures++;
    printf("FAIL %s\n", what);
  }
}

/* Places kart i on the centre line at distance d (any whole number of laps either way) and updates it. */
static void place(struct race *r, int i, int32_t d) {
  struct kart *k = &r->karts[i];
  track_point_at(&track, d, 0, &k->x, &k->z);
  race_update_progress(r, i);
}

/* Moves kart i from distance from to distance to in steps of STEP (or less at the end); returns the events seen. */
static uint32_t drive(struct race *r, int i, int32_t from, int32_t to) {
  uint32_t seen = 0;
  int32_t d = from;
  while (d != to) {
    if (to > d) d = to - d > STEP ? d + STEP : to;
    else d = d - to > STEP ? d - STEP : to;
    r->events = 0;
    place(r, i, d);
    seen |= r->events;
  }
  return seen;
}

static void new_race(struct race *r, int n);

/* Drives kart i in a straight line from where it is to control point j, in steps of half a unit (across the grass
 * when the line leaves the track). Returns 1 when its lap and checkpoints stayed as they were all the way. */
static int cut_to_point(struct race *r, int i, int j) {
  struct kart *k = &r->karts[i];
  const int32_t lap = k->lap, checkpoint = k->checkpoint;
  const int64_t x0 = k->x, z0 = k->z, x1 = track.px[j], z1 = track.pz[j];
  const int64_t dx = x1 - x0, dz = z1 - z0;
  const int64_t steps = (int64_t)kart_isqrt((uint64_t)(dx * dx + dz * dz)) / (KART_ONE / 2) + 1;
  int same = 1;
  for (int64_t n = 1; n <= steps; n++) {
    k->x = (int32_t)(x0 + dx * n / steps);
    k->z = (int32_t)(z0 + dz * n / steps);
    r->events = 0;
    race_update_progress(r, i);
    if (k->lap != lap || k->checkpoint != checkpoint || r->events != 0) same = 0;
  }
  return same;
}

/* Drives kart i along the centre line from distance from to distance to; returns 1 when it was on the asphalt
 * (on_track) at every step. */
static int drive_on_asphalt(struct race *r, int i, int32_t from, int32_t to) {
  int on = 1;
  int32_t d = from;
  while (d != to) {
    d = to - d > STEP ? d + STEP : to;
    r->events = 0;
    place(r, i, d);
    if (!r->karts[i].on_track) on = 0;
  }
  return on;
}

/* A cut across the grass from control point a to control point b, after the start of lap 1: no lap or checkpoint
 * gained on the way; on the asphalt at b and all the way to the line (not slowed as if on grass); the first
 * crossing after the cut counts nothing; the next full lap counts exactly once. */
static void cut_case(int a, int b, const char *name) {
  static struct race r;
  char what[128];
  new_race(&r, 1);
  const int32_t grid = track.length - KART_Q(4);
  drive(&r, 0, grid - track.length, track.cum[a]);
  snprintf(what, sizeof what, "%s: lap 1 before the cut", name);
  expect(r.karts[0].lap == 1, what);
  snprintf(what, sizeof what, "%s: no lap or checkpoint gained by the cut", name);
  expect(cut_to_point(&r, 0, b), what);
  snprintf(what, sizeof what, "%s: on the asphalt at the end of the cut", name);
  expect(r.karts[0].on_track == 1 && r.karts[0].dist == track.cum[b], what);
  snprintf(what, sizeof what, "%s: on the asphalt all the way to the line", name);
  expect(drive_on_asphalt(&r, 0, track.cum[b], track.length - KART_Q(1)), what);
  const uint32_t ev = drive(&r, 0, track.length - KART_Q(1), track.length + KART_Q(10));
  snprintf(what, sizeof what, "%s: the first crossing after the cut counts nothing", name);
  expect(r.karts[0].lap == 1 && (ev & RACE_EV_LAP(0)) == 0, what);
  const uint32_t ev2 = drive(&r, 0, KART_Q(10), track.length + KART_Q(10));
  snprintf(what, sizeof what, "%s: then a full lap counts once", name);
  expect(r.karts[0].lap == 2 && (ev2 & RACE_EV_LAP(0)) != 0, what);
}

static void new_race(struct race *r, int n) {
  race_init(r, &track, n);
  r->state = RACE_RACING;
}

static int32_t L(void) {
  return track.length;
}

/* Every case on one track, with two cuts between control points. */
static void one_track(int which, const int cuts[2][2]) {
  static struct race r;
  const int before = failures;
  char name[32];
  expect(track_init(&track, which) == 0, "track_init");
  const int32_t grid = L() - KART_Q(4); /* kart 0's distance on the grid, one lap back: -4 units */

  /* The grid: lap 0, every checkpoint passed, progress negative (behind the line). */
  new_race(&r, 1);
  expect(r.karts[0].lap == 0 && r.karts[0].checkpoint == 3, "grid: lap 0, checkpoints passed");
  expect(r.karts[0].progress < 0, "grid: progress negative behind the line");
  expect(r.karts[0].seg == TRACK_POINTS - 1, "grid: in the last segment");

  /* The first crossing starts lap 1 and is not a finished lap. */
  uint32_t ev = drive(&r, 0, grid - L(), KART_Q(10));
  expect(r.karts[0].lap == 1, "grid start: first crossing starts lap 1");
  expect((ev & (RACE_EV_LAP(0) | RACE_EV_FINISH(0))) == 0, "grid start: no lap event");
  expect(r.karts[0].progress == r.karts[0].dist, "grid start: progress is the distance since the line");

  /* A full lap forwards: one lap. */
  ev = drive(&r, 0, KART_Q(10), L() + KART_Q(10));
  expect(r.karts[0].lap == 2, "full lap: one lap counted");
  expect((ev & RACE_EV_LAP(0)) != 0, "full lap: lap event");

  /* Back and forth over the line five times: no lap. */
  for (int n = 0; n < 5; n++) {
    drive(&r, 0, KART_Q(10), -KART_Q(10));
    expect(r.karts[0].progress < L(), "back over the line: progress below lap 2's start");
    drive(&r, 0, -KART_Q(10), KART_Q(10));
  }
  expect(r.karts[0].lap == 2, "back and forth over the line: no lap");

  /* A whole lap backwards, then forwards over the line: no lap. */
  drive(&r, 0, KART_Q(10), KART_Q(10) - L() - KART_Q(20));
  expect(r.karts[0].lap == 2, "whole lap backwards: no lap");
  drive(&r, 0, -KART_Q(10), KART_Q(10));
  expect(r.karts[0].lap == 2, "whole lap backwards then over the line forwards: no lap");
  /* It still has to drive the lap forwards for the next one. */
  drive(&r, 0, KART_Q(10), L() + KART_Q(10));
  expect(r.karts[0].lap == 3, "after the backwards lap, a full lap forwards counts");

  /* A step that skips the last segment at the line: the lap still counts. */
  new_race(&r, 1);
  drive(&r, 0, grid - L(), KART_Q(10));
  drive(&r, 0, KART_Q(10), track.cum[TRACK_POINTS - 2] + KART_Q(2));
  expect(r.karts[0].seg == TRACK_POINTS - 2, "skip: in the last segment but one");
  r.events = 0;
  place(&r, 0, KART_Q(3));
  expect(r.karts[0].seg == 0, "skip: one step into segment 0");
  expect(r.karts[0].lap == 2 && (r.events & RACE_EV_LAP(0)) != 0, "skip: the lap counts");

  /* Reversing from the grid a quarter lap and back: the first crossing still starts lap 1. */
  new_race(&r, 1);
  drive(&r, 0, grid, grid - L() / 3);
  expect(r.karts[0].lap == 0, "grid reverse: lap 0");
  drive(&r, 0, grid - L() / 3, L() + KART_Q(10));
  expect(r.karts[0].lap == 1, "grid reverse: first crossing starts lap 1");

  /* Three laps: the fourth counted crossing finishes, then laps stop counting. */
  new_race(&r, 1);
  r.timer = 1234;
  ev = drive(&r, 0, grid - L(), 3 * L() + KART_Q(10));
  expect(r.karts[0].finished == 1 && r.karts[0].lap == 4, "three laps: finished");
  expect((ev & RACE_EV_FINISH(0)) != 0, "three laps: finish event");
  expect(r.finishers == 1 && r.first_finish == 1234 && r.karts[0].finish_time == 1234, "three laps: finish time");
  drive(&r, 0, KART_Q(10), L() + KART_Q(10));
  expect(r.karts[0].lap == 4, "after the finish: no more laps");

  for (int i = 0; i < 2; i++) {
    snprintf(name, sizeof name, "cut %d to %d", cuts[i][0], cuts[i][1]);
    cut_case(cuts[i][0], cuts[i][1], name);
  }

  /* Positions. Both on the grid: kart 0 (front) ahead of kart 2 (back row). */
  new_race(&r, 4);
  expect(r.karts[0].place < r.karts[2].place, "grid: front row ahead of back row");
  /* Kart 1 crosses first: it leads. */
  drive(&r, 1, grid - L(), KART_Q(10));
  race_update_places(&r);
  expect(r.karts[1].place == 1, "first across the line leads");
  /* Kart 0 crosses and passes kart 1. */
  drive(&r, 0, grid - L(), KART_Q(20));
  race_update_places(&r);
  expect(r.karts[0].place == 1 && r.karts[1].place == 2, "ahead by distance in the same lap");
  /* Kart 0 reverses over the line: it falls behind kart 1, it does not jump ahead. */
  drive(&r, 0, KART_Q(20), -KART_Q(5));
  race_update_places(&r);
  expect(r.karts[0].lap == 1 && r.karts[1].place == 1 && r.karts[0].place == 2, "reversing over the line: behind");
  /* Kart 2, still on the grid, is behind both. */
  expect(r.karts[2].place > r.karts[0].place, "grid kart behind a kart that reversed over the line");
  /* A kart a lap up leads a kart further along its own lap. */
  drive(&r, 1, KART_Q(10), L() + KART_Q(5));
  drive(&r, 0, -KART_Q(5), L() / 2);
  race_update_places(&r);
  expect(r.karts[1].place == 1, "a lap up leads");
  /* Finishers rank first, in finishing order. */
  r.timer = 50;
  drive(&r, 3, grid - L(), 3 * L() + KART_Q(10));
  r.timer = 60;
  drive(&r, 2, grid - L(), 3 * L() + KART_Q(10));
  race_update_places(&r);
  expect(r.karts[3].place == 1 && r.karts[2].place == 2, "finishers first, in finishing order");
  int seen = 0;
  for (int i = 0; i < 4; i++) seen |= 1 << (r.karts[i].place - 1);
  expect(seen == 15, "places 1 to 4, once each");

  if (failures != before) printf("     on %s\n", track_names[which]);
}

int main(void) {
  /* HAYFIELD: across the hairpin, and from the straight to the second S. COPPER QUARRY: from the straight and from the
   * long right to beyond the first tight part. */
  static const int cuts[TRACKS][2][2] = {{{9, 14}, {1, 15}}, {{1, 15}, {5, 15}}};
  for (int i = 0; i < TRACKS; i++) one_track(i, cuts[i]);
  printf("kart_laps: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
