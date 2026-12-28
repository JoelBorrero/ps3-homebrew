/* Host test for the rivals' three levels (the table in game/kart/src/bot.c), over 12 fixed seeds each:
 *   with a beginner (a model, tests/kart/models.h): easy can be won, also with slips it is no lost race, and on normal the
 *     beginner is not always last;
 *   with a casual player (a model, tests/kart/models.h): easy is slower than normal and normal than hard, no rival is
 *     too fast, and karts do not touch all the time;
 *   with a player parked on the grid: the rivals pass each other.
 * The beginner's checks, "every rival finished" and the contacts are close to today's table: another table, also a sensible
 * one, may need new limits, so look at them when it changes. The rest holds for any sensible table. The numbers it prints, in kart_levels_test.expected, change with the
 * table; tests/kart/levels.c prints more of them. KART_TEST_TRACK is the track, the first one by default. 108 races, for
 * the lane's 10 seconds. Integers only; exits 0 only when all pass. */
#include <stdint.h>
#include <stdio.h>

#include "../../game/kart/src/bot.c"
#include "../../game/kart/src/kart.c"
#include "../../game/kart/src/race.c"
#include "../../game/kart/src/track.c"
#include "../../game/kart/src/trig_table.c"

#include "../kart/models.h"

#ifndef KART_TEST_TRACK
#define KART_TEST_TRACK TRACK_HAYFIELD
#define CASUAL_SEEDS SEEDS
#define MIN_PASSES SEEDS         /* on each level, all races together */
#define PASSES_TEXT "rivals pass each other once a race or more, on each level"
#define FASTEST (57 * KART_TICK_HZ) /* ticks: no rival may be faster */
#define FASTEST_TEXT "no rival is faster than 57 s"
#endif
#define KARTS RACE_MAX_KARTS
#define SEEDS 12
#define FIRST_TICK (10 * KART_TICK_HZ) /* passes count from here on: the start is a crowd */
#define TOO_LONG 12000                 /* ticks: far more than any race here takes */

static int failures;
static struct track track;

struct result {
  int32_t mean, fastest; /* the rivals' race times, ticks */
  int missing;           /* rivals that never finished */
  int passes;            /* times that a rival got ahead of another one, all races together */
  uint32_t contacts;     /* all races together */
};

static void check(int ok, const char *what) {
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) failures++;
}

/* The first seeds of one level, with the casual model as the player or (parked) one who never moves. */
static struct result race_level(int level, int parked, uint32_t seeds) {
  struct result res = {0, INT32_MAX, 0, 0, 0};
  int64_t sum = 0;
  for (uint32_t seed = 0; seed < seeds; seed++) {
    struct race r;
    struct bots b;
    struct model_hands hands = {{{0, 0, 0}}, {0, 0, 0}};
    struct kart_input in[KARTS] = {{0, 0, 0}};
    int ahead[KARTS][KARTS] = {{0}};
    race_init(&r, &track, KARTS);
    bots_init(&b, &track, level, seed);
    while (!(r.karts[1].finished && r.karts[2].finished && r.karts[3].finished) && r.state != RACE_OVER && r.tick < TOO_LONG) {
      if (!parked) in[0] = model_input(&models[MODEL_CASUAL], &hands, &b, &r, 0, seed);
      bots_drive(&b, &r, 1, in);
      race_step(&r, in);
      if (r.timer < FIRST_TICK) continue;
      for (int i = 1; i < KARTS; i++)
        for (int j = i + 1; j < KARTS; j++) {
          if (r.karts[i].finished || r.karts[j].finished) continue;
          const int now = r.karts[i].place < r.karts[j].place ? 1 : -1;
          res.passes += ahead[i][j] == -now;
          ahead[i][j] = now;
        }
    }
    res.contacts += r.contacts;
    for (int i = 1; i < KARTS; i++) {
      const int32_t time = r.karts[i].finished ? r.karts[i].finish_time : TOO_LONG;
      sum += time;
      res.missing += !r.karts[i].finished;
      if (time < res.fastest) res.fastest = time;
    }
  }
  res.mean = (int32_t)(sum / (seeds * (KARTS - 1)));
  return res;
}

/* The places 1 to 4 of a model in 12 races on a level. */
static void places(int level, int model, int count[KARTS]) {
  for (int i = 0; i < KARTS; i++) count[i] = 0;
  for (uint32_t seed = 0; seed < SEEDS; seed++) {
    struct race r;
    struct bots b;
    struct model_hands hands = {{{0, 0, 0}}, {0, 0, 0}};
    struct kart_input in[KARTS] = {{0, 0, 0}};
    race_init(&r, &track, KARTS);
    bots_init(&b, &track, level, seed);
    while (!r.karts[0].finished && r.state != RACE_OVER && r.tick < TOO_LONG) {
      in[0] = model_input(&models[model], &hands, &b, &r, 0, seed);
      bots_drive(&b, &r, 1, in);
      race_step(&r, in);
    }
    count[r.karts[0].place - 1]++;
  }
  printf("%s on level %d: places %d %d %d %d\n", models[model].name, level, count[0], count[1], count[2], count[3]);
}

int main(void) {
  static const char *const names[BOTS_LEVELS] = {"easy", "normal", "hard"};
  struct result casual[BOTS_LEVELS];
  int enough = 1, fair = 1, missing = 0;
  uint32_t contacts = 0;
  check(track_init(&track, KART_TEST_TRACK) == 0, "track_init");
  for (int level = 0; level < BOTS_LEVELS; level++) {
    const struct result parked = race_level(level, 1, SEEDS);
    casual[level] = race_level(level, 0, CASUAL_SEEDS);
    printf("%s: mean %d ticks, fastest %d, contacts %u with a casual player; %d passes in %d races\n", names[level],
           (int)casual[level].mean, (int)casual[level].fastest, (unsigned)casual[level].contacts, parked.passes, SEEDS);
    contacts += casual[level].contacts;
    missing += parked.missing + casual[level].missing;
    if (parked.passes < MIN_PASSES) enough = 0;
    if (casual[level].fastest < FASTEST || parked.fastest < FASTEST) fair = 0;
  }
  check(missing == 0, "every rival finished");
  check(casual[BOTS_EASY].mean >= casual[BOTS_NORMAL].mean + 3 * KART_TICK_HZ, "easy is slower than normal by 3 s or more");
  check(casual[BOTS_NORMAL].mean >= casual[BOTS_HARD].mean + 3 * KART_TICK_HZ, "normal is slower than hard by 3 s or more");
  check(fair, FASTEST_TEXT);
  check(enough, PASSES_TEXT);
  check(contacts <= 200u * CASUAL_SEEDS * BOTS_LEVELS, "200 contacts a race or fewer");
  int beginner[KARTS], slips[KARTS], normal[KARTS];
  places(BOTS_EASY, MODEL_BEGINNER, beginner);
  places(BOTS_EASY, MODEL_SLIPS, slips);
  places(BOTS_NORMAL, MODEL_BEGINNER, normal);
  check(beginner[0] >= 6, "a beginner wins 6 of 12 races or more on easy");
  check(slips[0] + slips[1] >= 6, "with slips a beginner is first or second in 6 of 12 or more on easy");
  check(normal[3] <= 9, "a beginner is not last in 3 of 12 races or more on normal");
  printf("kart_levels: %s\n", failures == 0 ? "all passed" : "FAILED");
  return failures == 0 ? 0 : 1;
}
