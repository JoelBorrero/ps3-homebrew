/* Replays and the race hash (game/kart/src/replay.c). A replay is a list of input changes, (tick, player, throttle,
 * brake, steer), sorted by tick then player: from that tick on, that player's input is the new one. The committed
 * replay tests/kart/replay1.h holds such lines as C initialisers, written by tools/kart-replay.py.
 * race_hash is a 64-bit FNV-1a hash over every field of the race and of its karts, each written as 4 little-endian
 * bytes by shifts (never a memory image of a struct), so it is the same on both byte orders and padding is never
 * hashed. Portable C11, integers only. */
#ifndef KART_REPLAY_H
#define KART_REPLAY_H

#include <stdint.h>

#include "kart.h"
#include "race.h"

struct replay_event {
  int32_t tick;
  int32_t player;
  uint8_t throttle, brake;
  int8_t steer;
};

struct replay {
  const struct replay_event *events;
  int32_t count, next;
  struct kart_input inputs[RACE_MAX_KARTS];
};

/* Starts playing count events from the beginning, every input zero. */
void replay_start(struct replay *p, const struct replay_event *events, int32_t count);

/* Applies every event of this tick (events of earlier ticks not yet applied too) and returns the inputs for the
 * race_step that takes the race from tick to tick + 1. */
const struct kart_input *replay_inputs(struct replay *p, int32_t tick);

#define RACE_HASH_START 0xcbf29ce484222325ull /* FNV-1a 64-bit offset basis */

/* FNV-1a 64-bit over the race's fields and then karts 0 to karts_count - 1 (see replay.c for the order). */
uint64_t race_hash(const struct race *r);

#endif
