/* The computer's drivers (game/kart/src/bot.c): they drive the karts without a player. They only write a struct
 * kart_input a tick, as a pad does, so a rival obeys the same physics as a player and struct race knows nothing of
 * them. Portable C11, integers only; the same race, level and seed always give the same inputs, on every machine.
 * The rule: follow a share of the short way round, plus an offset that changes along the lap; lift the throttle above
 * a pace that changes too; steer round karts that are near. See bot.c.
 * Byte order: plain integers in the machine's own order. */
#ifndef KART_BOT_H
#define KART_BOT_H

#include <stdint.h>

#include "race.h"

enum { BOTS_EASY = 0, BOTS_NORMAL = 1, BOTS_HARD = 2, BOTS_LEVELS = 3 };

struct bots {
  int32_t level;                             /* BOTS_EASY to BOTS_HARD */
  uint32_t seed;                             /* another seed gives another race */
  int32_t line[TRACK_POINTS];                /* the short way round: units right of each control point, Q16.16 */
  struct kart_input held[RACE_MAX_KARTS];    /* each kart's input since its last decision */
};

/* Sets b up for a race on t. Any seed will do. Returns 0, or -1 (b unchanged) for a level out of range. */
int bots_init(struct bots *b, const struct track *t, int level, uint32_t seed);

/* Writes inputs[first] to inputs[karts_count - 1] for the race_step that follows, and leaves the others alone: karts
 * 0 to first - 1 are the players'. Call it once before every race_step. */
void bots_drive(struct bots *b, const struct race *r, int first, struct kart_input inputs[RACE_MAX_KARTS]);

#endif
