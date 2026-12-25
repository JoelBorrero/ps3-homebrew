/* Host test for the kart race's track and kart (game/kart/src/track.c, kart.c): the integer square root is exact
 * (squares, their neighbours, the largest values); a track's segments that share no point are farther apart than
 * TRACK_WIDTH + TRACK_MARGIN; no corner is so sharp that it is drawn far past the asphalt; the derived lengths add up;
 * kart-to-kart contact (apart, close, the same point); and 10 minutes of full throttle off the track, and on it with
 * the grass ignored, stay inside the world rectangle with no overflow, on every track. Only the tracks there are can be
 * asked for. Integers only. Prints one line per failure and a summary; exits 0 only when every check passes. */
#include <stdint.h>
#include <stdio.h>

#include "../../game/kart/src/kart.c"
#include "../../game/kart/src/race.c"
#include "../../game/kart/src/track.c"
#include "../../game/kart/src/trig_table.c"

static int failures, checks;

static void expect(int ok, const char *what) {
  checks++;
  if (!ok) {
    failures++;
    printf("FAIL %s\n", what);
  }
}

static void isqrt_checks(void) {
  int bad = 0;
  for (uint64_t r = 0; r < 70000; r++) {
    const uint64_t s = r * r;
    if (kart_isqrt(s) != r) bad++;
    if (r > 0 && kart_isqrt(s - 1) != r - 1) bad++;
    if (kart_isqrt(s + 1) != (r == 0 ? 1 : r)) bad++;
  }
  expect(bad == 0, "isqrt exact for squares below 70000^2 and their neighbours");
  bad = 0;
  for (uint64_t r = 4294967295u; r > 4294967295u - 1000; r--) {
    if (kart_isqrt(r * r) != r) bad++;
    if (kart_isqrt(r * r + 2 * r) != r) bad++; /* (r + 1)^2 - 1 */
  }
  expect(bad == 0, "isqrt exact near 2^64");
  expect(kart_isqrt(UINT64_MAX) == 4294967295u, "isqrt of the largest value");
}

static void track_checks(const struct track *t) {
  const int64_t gap = KART_Q(TRACK_WIDTH + TRACK_MARGIN);
  int close = 0;
  for (int i = 0; i < TRACK_POINTS; i++)
    for (int j = 0; j < TRACK_POINTS; j++) {
      const int d = (j - i + TRACK_POINTS) % TRACK_POINTS;
      if (d < 2 || d > TRACK_POINTS - 2) continue; /* the same segment or neighbours */
      if (track_segment_gap2(t, i, j) <= gap * gap) {
        close++;
        printf("     segments %d and %d are too close\n", i, j);
      }
    }
  expect(close == 0, "non-adjacent segments farther apart than width + margin");
  /* scene.c draws the asphalt to 6 / cos(half the turn) units from the centre line at a corner, but it ends at 6. Up to
   * 62 degrees that is 1 unit: the two directions' dot product stays above cos 62 = 0.469. */
  int sharp = 0;
  for (int i = 0; i < TRACK_POINTS; i++) {
    const int p = (i + TRACK_POINTS - 1) % TRACK_POINTS;
    const int64_t dot = (int64_t)t->dirx[p] * t->dirx[i] + (int64_t)t->dirz[p] * t->dirz[i];
    if (dot < (int64_t)KART_ONE * KART_ONE / 1000 * 469) {
      sharp++;
      printf("     the corner at point %d is too sharp\n", i);
    }
  }
  expect(sharp == 0, "no corner turns more than 62 degrees");
  int32_t sum = 0;
  for (int i = 0; i < TRACK_POINTS; i++) sum += t->len[i];
  expect(sum == t->length, "segment lengths add up to the lap");
  expect(t->length > KART_Q(500) && t->length < KART_Q(800), "lap length between 500 and 800 units");
  /* Every point of the centre line is found again from its own segment's neighbours, on the track. */
  int lost = 0;
  for (int32_t d = 0; d < t->length; d += KART_Q(1)) {
    int32_t x, z;
    track_point_at(t, d, KART_Q(5), &x, &z);
    struct track_pos p;
    int s = TRACK_POINTS - 1;
    while (s > 0 && t->cum[s] > d) s--;
    track_locate(t, x, z, (s + 1) % TRACK_POINTS, &p);
    if (!p.on_track) lost++;
  }
  expect(lost == 0, "points 5 units off the centre line are on the track");
}

static void contact_checks(const struct track *t) {
  struct kart a = {0}, b = {0};
  a.x = b.x = KART_Q(10);
  a.z = b.z = KART_Q(-3);
  expect(kart_contact(&a, &b, t) == 1, "the same point touches");
  expect(a.x == KART_Q(9) && b.x == KART_Q(11) && a.z == b.z, "the same point: pushed apart along x");
  expect(kart_contact(&a, &b, t) == 0, "after the push they no longer touch");
  a.x = 0;
  a.z = 0;
  b.x = KART_Q(1);
  b.z = KART_Q(1);
  expect(kart_contact(&a, &b, t) == 1, "1.41 units apart touch");
  const int64_t dx = (int64_t)b.x - a.x, dz = (int64_t)b.z - a.z;
  const int64_t r = KART_Q(KART_CONTACT_RADIUS);
  expect(dx * dx + dz * dz >= (r - 4) * (r - 4) && dx == dz, "pushed to the contact radius along their line");
}

/* 10 minutes (36000 ticks) of full throttle with the given steer, on_track as found or forced to 1. */
static void ten_minutes(const struct track *t, int8_t steer, int force_on_track, const char *what) {
  static struct race r;
  race_init(&r, t, 1);
  struct kart *k = &r.karts[0];
  k->x = KART_Q(60);
  k->z = (t->min_z + t->max_z) / 2; /* the infield */
  k->heading = 40000;
  const struct kart_input in = {1, 0, steer};
  int out = 0, edge = 0;
  for (int i = 0; i < 36000; i++) {
    if (force_on_track) k->on_track = 1;
    kart_step(k, &in, t);
    race_update_progress(&r, 0);
    if (k->x < t->min_x || k->x > t->max_x || k->z < t->min_z || k->z > t->max_z) out++;
    if (k->speed < -KART_Q(KART_REVERSE_TOP) || k->speed > KART_Q(KART_TOP_SPEED)) out++;
    if (k->heading < 0 || k->heading > 65535) out++;
    if (k->x == t->min_x || k->x == t->max_x || k->z == t->min_z || k->z == t->max_z) edge = 1;
  }
  char msg[96];
  snprintf(msg, sizeof msg, "%s: stays in the world rectangle and speed range", what);
  expect(out == 0, msg);
  if (steer == 0) {
    snprintf(msg, sizeof msg, "%s: reaches the world edge (the clamp holds)", what);
    expect(edge, msg);
  }
}

int main(void) {
  static struct track t;
  isqrt_checks();
  expect(track_init(&t, -1) == -1 && track_init(&t, TRACKS) == -1, "a track out of range is refused");
  for (int i = 0; i < TRACKS; i++) {
    const int before = failures;
    expect(track_init(&t, i) == 0, "track_init");
    track_checks(&t);
    contact_checks(&t);
    ten_minutes(&t, 0, 0, "straight, grass");
    ten_minutes(&t, 0, 1, "straight, top speed");
    ten_minutes(&t, 127, 1, "full right, top speed");
    ten_minutes(&t, -128, 0, "full left, grass");
    if (failures != before) printf("     on %s\n", track_names[i]);
  }
  printf("kart_track: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
