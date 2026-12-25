/* Host test for the computer's drivers (game/kart/src/bot.c):
 *   whole races of 1, 2 and 3 players on easy, normal and hard, whose race_hash is printed. The players are driven by a
 *     second struct bots with another seed, exactly as in the emulator lane's kart_rivals_frames, so all lanes must
 *     print the same hashes (.pipeline/047-kart-rivals/checks.sh compares them);
 *   the line that rivals follow is the short way round, on the road;
 *   bots_drive writes only the inputs from first on;
 *   a rival steers round a kart in its way, also across the finish line;
 *   every rival finishes against players who do not race (tests/kart/models.h), from any place, and pushed about.
 * The hashes change with the level table in bot.c, the rest holds for any sensible table (tests/host/kart_levels_test.c
 * checks the levels themselves). The big-endian lane builds this file with KART_BOT_SHORT (tests/big-endian/kart_bot.c), which leaves out
 * most races. KART_TEST_TRACK is the track, the first one by default (kart_bot_track2_test.c has the second). About 65
 * races, for the lane's 10 seconds. Integers only; prints what it checks; exits 0 only when all pass. */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>

#include "../../game/kart/src/bot.c"
#include "../../game/kart/src/kart.c"
#include "../../game/kart/src/race.c"
#include "../../game/kart/src/replay.c"
#include "../../game/kart/src/track.c"
#include "../../game/kart/src/trig_table.c"

#include "../kart/models.h"

#ifndef KART_TEST_TRACK
#define KART_TEST_TRACK TRACK_HAYFIELD
#endif
#define KARTS RACE_MAX_KARTS
#define PLAYERS_SEED 1000u /* as in apps/kart/source/main.c, KART_RIVALS_TEST */
#define TOO_LONG 12000     /* ticks: far more than any race here takes */

static int failures;
static struct track track;

static void check(int ok, const char *what) {
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) failures++;
}

static int rivals_done(const struct race *r, int first) {
  for (int i = first; i < KARTS; i++)
    if (!r->karts[i].finished) return 0;
  return 1;
}

static void whole_races(void) {
  for (int players = 1; players <= 3; players++) {
    struct race r;
    struct bots rivals, hands;
    struct kart_input in[KARTS] = {{0, 0, 0}};
    race_init(&r, &track, KARTS);
    bots_init(&rivals, &track, players - 1, (uint32_t)players);
    bots_init(&hands, &track, BOTS_NORMAL, PLAYERS_SEED + (uint32_t)players);
    while (r.state != RACE_OVER && r.tick < TOO_LONG) {
      bots_drive(&hands, &r, 0, in);
      bots_drive(&rivals, &r, players, in);
      race_step(&r, in);
    }
    printf("hash %016" PRIx64 "\n", race_hash(&r));
    check(r.finishers == KARTS, "all 4 karts of that race finished");
  }
}

/* The length of the closed line through the control points, each moved sideways by its entry of side. */
static int64_t length_of(const int32_t side[TRACK_POINTS]) {
  int64_t sum = 0;
  for (int i = 0; i < TRACK_POINTS; i++) {
    const int n = (i + 1) % TRACK_POINTS;
    const int64_t dx = (int64_t)track.px[n] - kart_mul(side[n], track.dirz[n]) - track.px[i] + kart_mul(side[i], track.dirz[i]);
    const int64_t dz = (int64_t)track.pz[n] + kart_mul(side[n], track.dirx[n]) - track.pz[i] - kart_mul(side[i], track.dirx[i]);
    sum += kart_isqrt((uint64_t)(dx * dx + dz * dz));
  }
  return sum;
}

static void short_way(void) {
  static const int32_t centre[TRACK_POINTS];
  struct bots b;
  int inside = 1;
  bots_init(&b, &track, BOTS_HARD, 1);
  for (int i = 0; i < TRACK_POINTS; i++) inside &= kart_abs(b.line[i]) <= BOT_EDGE;
  check(length_of(b.line) < length_of(centre), "the rivals' line is shorter than the centre line");
  check(inside, "the rivals' line stays within BOT_EDGE of the centre line");
}

static void only_from_first(void) {
  int kept = 1, written = 1;
  for (int first = 0; first <= KARTS; first++) {
    struct race r;
    struct bots b;
    race_init(&r, &track, KARTS);
    bots_init(&b, &track, BOTS_HARD, 5);
    for (int n = 0; n < 400; n++) {
      struct kart_input in[KARTS];
      for (int i = 0; i < KARTS; i++) in[i] = (struct kart_input){7, 7, 77};
      bots_drive(&b, &r, first, in);
      for (int i = 0; i < KARTS; i++) {
        const int same = in[i].throttle == 7 && in[i].brake == 7 && in[i].steer == 77;
        if (i < first && !same) kept = 0;
        if (i >= first && (same || in[i].throttle > 1 || in[i].brake > 1)) written = 0;
      }
      race_step(&r, in);
    }
  }
  check(kept, "bots_drive leaves the players' inputs as they were");
  check(written, "bots_drive writes every rival's input");
  struct bots b;
  check(bots_init(&b, &track, -1, 0) == -1 && bots_init(&b, &track, BOTS_LEVELS, 0) == -1, "a level out of range is refused");
}

/* Puts kart i at distance d along the lap, side units (Q16.16) right of the centre line. */
static void put_kart(struct race *r, int i, int32_t d, int32_t side) {
  struct kart *k = &r->karts[i];
  track_point_at(&track, d, side, &k->x, &k->z);
  track_on_asphalt(&track, k->x, k->z, &k->seg);
  race_update_progress(r, i);
}

/* The side that kart 1 takes when it wants the middle: it is at distance from at 20 units a second, on the centre line,
 * and kart 0 stands gap units ahead, on the centre line too. */
static int32_t side_taken(int32_t from, int32_t gap) {
  struct race r;
  race_init(&r, &track, 2);
  put_kart(&r, 0, from + gap, 0);
  put_kart(&r, 1, from, 0);
  r.karts[1].speed = KART_Q(20); /* the grid's heading, right on the straight */
  return kart_abs(free_side(&r, 1, 0));
}

static void steers_round(void) {
  const int32_t enough = BOT_ROOM - KART_ONE / 50;
  check(side_taken(KART_Q(20), KART_Q(8)) >= enough, "a rival steers round a kart ahead");
  check(side_taken(-KART_Q(3), KART_Q(8)) >= enough, "and round a kart just across the line");
  check(side_taken(KART_Q(1), -KART_Q(2) + KART_ONE / 10) >= enough, "and keeps off a kart beside it, just behind the line");
  check(side_taken(KART_Q(20), KART_Q(40)) < KART_ONE / 50, "a kart far ahead changes nothing");

  /* Two karts ahead, in the middle and to its right. The right is nearer for this rival, but taken. */
  struct race r;
  race_init(&r, &track, 3);
  put_kart(&r, 0, KART_Q(28), 0);
  put_kart(&r, 1, KART_Q(20), KART_ONE);
  put_kart(&r, 2, KART_Q(28), BOT_ROOM);
  r.karts[1].speed = KART_Q(20);
  check(free_side(&r, 1, 0) <= -enough, "of two sides it takes the free one, not the nearer one");
}

/* Drives until every rival has finished; returns how many never did. */
static int against_odd(int odd, int level, int players, uint32_t seed) {
  struct race r;
  struct bots b;
  struct kart_input in[KARTS] = {{0, 0, 0}};
  race_init(&r, &track, KARTS);
  bots_init(&b, &track, level, seed);
  while (!rivals_done(&r, players) && r.state != RACE_OVER && r.tick < TOO_LONG) {
    for (int p = 0; p < players; p++) in[p] = odd_input(odd, &r, p, players);
    bots_drive(&b, &r, players, in);
    race_step(&r, in);
  }
  int missing = 0;
  for (int i = players; i < KARTS; i++) missing += !r.karts[i].finished;
  return missing;
}

static int32_t between(uint32_t seed, uint32_t a, uint32_t b, int32_t lo, int32_t hi) {
  return lo + (int32_t)(((int64_t)bot_noise(seed, a, b, 9) + KART_ONE) * (hi - (int64_t)lo) / (2 * KART_ONE));
}

/* Four rivals from anywhere in the world, facing anywhere (seed 0: all on one point; seed 1: on the road, exactly
 * backwards, at full speed). With pushes, one is moved up to 10 units and turned every 1.5 s. */
static int from_anywhere(uint32_t seed, int pushes) {
  struct race r;
  struct bots b;
  struct kart_input in[KARTS] = {{0, 0, 0}};
  race_init(&r, &track, KARTS);
  bots_init(&b, &track, (int)(seed % BOTS_LEVELS), seed);
  r.state = RACE_RACING;
  r.countdown = 0;
  for (int i = 0; i < KARTS && !pushes; i++) {
    struct kart *k = &r.karts[i];
    const uint32_t who = seed == 0 ? 0 : (uint32_t)i;
    k->x = between(seed, who, 1, track.min_x, track.max_x);
    k->z = between(seed, who, 2, track.min_z, track.max_z);
    k->heading = between(seed, who, 3, 0, 65535);
    k->speed = between(seed, who, 4, -KART_Q(KART_REVERSE_TOP), KART_Q(KART_TOP_SPEED));
    if (seed == 1) {
      const int s = i * TRACK_POINTS / KARTS;
      track_point_at(&track, track.cum[s] + track.len[s] / 2, 0, &k->x, &k->z);
      k->heading = (heading_of(track.dirx[s], track.dirz[s]) + 32768) % 65536;
      k->speed = KART_Q(KART_TOP_SPEED);
    }
    race_update_progress(&r, i);
  }
  while (r.state != RACE_OVER && r.tick < TOO_LONG) {
    bots_drive(&b, &r, 0, in);
    race_step(&r, in);
    if (pushes && r.tick % 90 == 0) {
      struct kart *k = &r.karts[r.tick / 90 % KARTS];
      const uint32_t n = (uint32_t)r.tick;
      k->x = kart_clamp(k->x + between(seed, n, 5, -KART_Q(10), KART_Q(10)), track.min_x, track.max_x);
      k->z = kart_clamp(k->z + between(seed, n, 6, -KART_Q(10), KART_Q(10)), track.min_z, track.max_z);
      k->heading = between(seed, n, 7, 0, 65535);
    }
  }
  return KARTS - (int)r.finishers;
}

static void always_finish(void) {
#ifdef KART_BOT_SHORT
  const int seeds = 3;
  for (int odd = 0; odd < ODDS; odd += 2) check(against_odd(odd, BOTS_NORMAL, 2, 3) == 0, odd_names[odd]);
#else
  const int seeds = 12;
  for (int odd = 0; odd < ODDS; odd++) {
    int missing = 0;
    for (int level = 0; level < BOTS_LEVELS; level++)
      for (int players = 1; players <= 3; players++) missing += against_odd(odd, level, players, (uint32_t)(level + players));
    printf("rivals not finished %d: players who %s\n", missing, odd_names[odd]);
    check(missing == 0, "every rival finished");
  }
#endif
  int missing = 0, pushed = 0;
  for (int s = 0; s < seeds; s++) missing += from_anywhere((uint32_t)s, 0);
  check(missing == 0, "every rival finished from any place, also exactly backwards");
  for (int s = 0; s < 3; s++) pushed += from_anywhere((uint32_t)s, 1);
  check(pushed == 0, "every rival finished though pushed and turned");
}

int main(void) {
  check(track_init(&track, KART_TEST_TRACK) == 0, "track_init");
  whole_races();
  short_way();
  only_from_first();
  steers_round();
  always_finish();
  printf("kart_bot: %s\n", failures == 0 ? "all passed" : "FAILED");
  return failures == 0 ? 0 : 1;
}
