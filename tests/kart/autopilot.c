/* The replay generator's driver: runs the real race (game/kart/src) with 4 karts, each steered by a simple rule
 * towards a point ahead on the centre line, and prints the inputs it chose. tools/kart-replay.py builds it with the
 * host gcc, runs it and writes tests/kart/replay1.h and replay1_hash.h from its output; it is never built by a lane.
 * The rule: every 4 ticks, aim at the point look_ahead units further along the lap, offset sideways by the kart's
 * own line; steer by the sine of the angle to it (times 3, in steps of 16, full lock when it is behind); throttle
 * up to the kart's own top speed, lift in tight turns and brake in very tight ones. The 4 karts differ in
 * look-ahead, line and top speed, so they spread out, and they touch on the way (the start is 2 by 2).
 * Output, one line each: "E <tick> <player> <throttle> <brake> <steer>" for every input change, then
 * "R <ticks> <hash as 16 hex digits> <contacts>", then "K <kart> <lap> <finished> <finish time>" for each kart.
 * Integers only, as the race. */
#include <inttypes.h>
#include <stdio.h>

#include "../../game/kart/src/kart.c"
#include "../../game/kart/src/race.c"
#include "../../game/kart/src/replay.c"
#include "../../game/kart/src/track.c"
#include "../../game/kart/src/trig_table.c"

#define KARTS 4
#define DECIDE_EVERY 4
#define MAX_TICKS 20000

static const int32_t look_ahead[KARTS] = {9, 11, 13, 10}; /* units */
static const int32_t line[KARTS] = {-1, 1, 0, -2};         /* units to the right of the centre line */
static const int32_t top[KARTS] = {30, 28, 27, 29};       /* units per second */

static struct kart_input decide(const struct race *r, int i) {
  const struct kart *k = &r->karts[i];
  struct kart_input in = {1, 0, 0};
  int32_t tx, tz;
  track_point_at(r->track, k->dist + KART_Q(look_ahead[i]), KART_Q(line[i]), &tx, &tz);
  const int64_t vx = (int64_t)tx - k->x, vz = (int64_t)tz - k->z;
  const int64_t hx = kart_cos((uint16_t)k->heading), hz = kart_sin((uint16_t)k->heading);
  const int64_t len = kart_isqrt((uint64_t)(vx * vx + vz * vz));
  const int64_t cross = (hx * vz - hz * vx) / KART_ONE, dot = (hx * vx + hz * vz) / KART_ONE;
  int64_t sine = len > 0 ? cross * KART_ONE / len : 0; /* Q16.16, -1 .. 1 */
  int64_t steer;
  if (dot < 0) steer = sine < 0 ? -128 : 127;
  else steer = sine * 127 * 3 / KART_ONE;
  steer = steer / 16 * 16;
  if (steer > 127) steer = 127;
  if (steer < -128) steer = -128;
  in.steer = (int8_t)steer;
  const int64_t a = sine < 0 ? -sine : sine;
  if (k->speed > KART_Q(top[i])) in.throttle = 0;
  if (a > KART_ONE * 35 / 100 && k->speed > KART_Q(18)) in.throttle = 0;
  if ((a > KART_ONE * 60 / 100 || dot < 0) && k->speed > KART_Q(14)) {
    in.throttle = 0;
    in.brake = 1;
  }
  return in;
}

int main(void) {
  static struct track track;
  static struct race race;
  if (track_init(&track, TRACK_HAYFIELD) != 0) {
    fprintf(stderr, "autopilot: track_init failed\n");
    return 1;
  }
  race_init(&race, &track, KARTS);
  struct kart_input cur[RACE_MAX_KARTS] = {{0, 0, 0}};
  struct kart_input prev[RACE_MAX_KARTS] = {{0, 0, 0}};
  while (race.state != RACE_OVER && race.tick < MAX_TICKS) {
    const int32_t tick = race.tick;
    if (tick % DECIDE_EVERY == 0)
      for (int i = 0; i < KARTS; i++) cur[i] = decide(&race, i);
    for (int i = 0; i < KARTS; i++) {
      if (cur[i].throttle != prev[i].throttle || cur[i].brake != prev[i].brake || cur[i].steer != prev[i].steer) {
        printf("E %d %d %d %d %d\n", (int)tick, i, cur[i].throttle, cur[i].brake, cur[i].steer);
        prev[i] = cur[i];
      }
    }
    race_step(&race, cur);
  }
  printf("R %d %016" PRIx64 " %u\n", (int)race.tick, race_hash(&race), (unsigned)race.contacts);
  for (int i = 0; i < KARTS; i++)
    printf("K %d %d %d %d\n", i, (int)race.karts[i].lap, (int)race.karts[i].finished,
           (int)race.karts[i].finish_time);
  return race.state == RACE_OVER ? 0 : 1;
}
