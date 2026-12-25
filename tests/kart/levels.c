/* Prints the rivals' level tables for docs/kart.md, for every track: each level's times, and how the models of models.h
 * do against it. Run it by hand after a change to the table in game/kart/src/bot.c; no lane runs it (about 2,500
 * races).
 *   gcc -std=c11 -O2 tests/kart/levels.c -o /tmp/levels && /tmp/levels
 * Integers only, except the numbers it prints. */
#include <stdio.h>

#include "../../game/kart/src/bot.c"
#include "../../game/kart/src/kart.c"
#include "../../game/kart/src/race.c"
#include "../../game/kart/src/track.c"
#include "../../game/kart/src/trig_table.c"

#include "models.h"

#define SEEDS 60
static const char *const level_names[BOTS_LEVELS] = {"easy", "normal", "hard"};
static struct track track;

static void one_track(void) {
  for (int level = 0; level < BOTS_LEVELS; level++) {
    /* A parked player: the rivals' own times, in the order of their places. */
    double sum[3] = {0};
    int32_t fastest = INT32_MAX, slowest = 0, lap_fastest = INT32_MAX, lap_slowest = 0;
    for (uint32_t seed = 0; seed < SEEDS; seed++) {
      struct race r;
      struct bots b;
      struct kart_input in[RACE_MAX_KARTS] = {{0, 0, 0}};
      int32_t last[RACE_MAX_KARTS] = {0};
      race_init(&r, &track, RACE_MAX_KARTS);
      bots_init(&b, &track, level, seed);
      while (r.finishers < 3 && r.state != RACE_OVER) {
        bots_drive(&b, &r, 1, in);
        race_step(&r, in);
        for (int i = 1; i < RACE_MAX_KARTS; i++) {
          if (!(r.events & (RACE_EV_LAP(i) | RACE_EV_FINISH(i)))) continue;
          const int32_t lap = r.timer - last[i];
          if (last[i] != 0 && lap < lap_fastest) lap_fastest = lap;
          if (last[i] != 0 && lap > lap_slowest) lap_slowest = lap;
          last[i] = r.timer;
        }
      }
      for (int i = 1; i < RACE_MAX_KARTS; i++) {
        const int32_t time = r.karts[i].finish_time;
        if (!r.karts[i].finished) printf("NOT FINISHED: level %d seed %u kart %d\n", level, (unsigned)seed, i);
        sum[r.karts[i].place - 1] += time / 60.0;
        if (time < fastest) fastest = time;
        if (time > slowest) slowest = time;
      }
    }
    printf("%s: 1st %.1f 2nd %.1f 3rd %.1f s, all %.1f to %.1f s, flying laps %.1f to %.1f s\n", level_names[level],
           sum[0] / SEEDS, sum[1] / SEEDS, sum[2] / SEEDS, fastest / 60.0, slowest / 60.0, lap_fastest / 60.0, lap_slowest / 60.0);
    for (int m = 0; m < MODELS; m++) {
      double time = 0;
      int places[RACE_MAX_KARTS] = {0}, finished = 0;
      int64_t ticks = 0, near = 0;
      for (uint32_t seed = 0; seed < SEEDS; seed++) {
        struct race r;
        struct bots b;
        struct model_hands hands = {{{0, 0, 0}}, {0, 0, 0}};
        struct kart_input in[RACE_MAX_KARTS] = {{0, 0, 0}};
        race_init(&r, &track, RACE_MAX_KARTS);
        bots_init(&b, &track, level, seed);
        while (!r.karts[0].finished && r.state != RACE_OVER) {
          in[0] = model_input(&models[m], &hands, &b, &r, 0, seed);
          bots_drive(&b, &r, 1, in);
          race_step(&r, in);
          if (r.karts[0].lap < 2) continue;
          int any = 0;
          for (int i = 1; i < RACE_MAX_KARTS; i++)
            any |= !r.karts[i].finished && kart_abs(r.karts[i].progress - r.karts[0].progress) < KART_Q(50);
          near += any;
          ticks++;
        }
        finished += r.karts[0].finished;
        time += r.karts[0].finished ? r.karts[0].finish_time / 60.0 : 0;
        places[r.karts[0].place - 1]++;
      }
      printf("  %-36s %5.1f s, finished %d of %d, places 1 to 4: %2d %2d %2d %2d, a rival within 50 units %3.0f %%\n",
             models[m].name, finished > 0 ? time / finished : 0.0, finished, SEEDS, places[0], places[1], places[2], places[3],
             ticks > 0 ? 100.0 * (double)near / (double)ticks : 0.0);
    }
  }
}

int main(void) {
  for (int i = 0; i < TRACKS; i++) {
    if (track_init(&track, i) != 0) return 1;
    printf("%s\n", track_names[i]);
    one_track();
  }
  return 0;
}
