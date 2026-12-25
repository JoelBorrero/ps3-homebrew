/* Host test for the kart race (game/kart/src): plays the committed replay tests/kart/replay1.h (4 players, 3 laps,
 * written by tools/kart-replay.py) through race_step until the race is over and checks that it ends at
 * KART_REPLAY1_TICKS with race_hash equal to KART_REPLAY1_HASH (tests/kart/replay1_hash.h), that every kart finished
 * 3 laps and that karts touched at least once. The big-endian lane builds this same file
 * (tests/big-endian/kart_replay.c includes it), so the hash must match on both byte orders. Prints what it checks;
 * exits 0 only when all pass. Integers only (no libm), so .pipeline/017-kart-racer/checks.sh can build it with UBSan
 * alone. */
#include <inttypes.h>
#include <stdint.h>
#include <stdio.h>

#include "../../game/kart/src/kart.c"
#include "../../game/kart/src/race.c"
#include "../../game/kart/src/replay.c"
#include "../../game/kart/src/track.c"
#include "../../game/kart/src/trig_table.c"

#include "../kart/replay1_hash.h"

static const struct replay_event replay1[] = {
#include "../kart/replay1.h"
};

static int failures;

static void check(int ok, const char *what) {
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) failures++;
}

int main(void) {
  static struct track track;
  static struct race race;
  struct replay player;
  const int32_t count = (int32_t)(sizeof replay1 / sizeof replay1[0]);

  check(track_init(&track, TRACK_HAYFIELD) == 0, "track_init");
  check(race_init(&race, &track, 4) == 0, "race_init with 4 karts");
  check(count == KART_REPLAY1_EVENTS, "replay1 has KART_REPLAY1_EVENTS events");
  replay_start(&player, replay1, count);
  while (race.state != RACE_OVER && race.tick < KART_REPLAY1_TICKS + 1000)
    race_step(&race, replay_inputs(&player, race.tick));

  const uint64_t h = race_hash(&race);
  printf("kart_replay: ticks %d hash %016" PRIx64 " contacts %u\n", (int)race.tick, h, (unsigned)race.contacts);
  check(race.state == RACE_OVER, "the race is over");
  check(race.tick == KART_REPLAY1_TICKS, "it ended at KART_REPLAY1_TICKS");
  check(h == KART_REPLAY1_HASH, "race_hash is KART_REPLAY1_HASH");
  check(race.contacts == KART_REPLAY1_CONTACTS && race.contacts > 0, "karts touched (KART_REPLAY1_CONTACTS)");
  for (int i = 0; i < 4; i++) {
    const struct kart *k = &race.karts[i];
    char what[64];
    snprintf(what, sizeof what, "kart %d finished 3 laps", i);
    check(k->finished == 1 && k->lap == RACE_LAPS + 1 && k->finish_time > 0, what);
  }
  int seen = 0;
  for (int i = 0; i < 4; i++) seen |= 1 << (race.karts[i].place - 1);
  check(seen == 15, "the places are 1 to 4, once each");
  printf("kart_replay: %s\n", failures == 0 ? "all passed" : "FAILED");
  return failures == 0 ? 0 : 1;
}
