/* One kart (game/kart/src/kart.c): its state, its step at 60 ticks a second from its input, and kart-to-kart
 * contact. Portable C11, integers only (Q16.16 positions and speeds, 16-bit angles).
 * Byte order: plain integers in the machine's own order; race_hash (replay.c) writes them out in a fixed order. */
#ifndef KART_KART_H
#define KART_KART_H

#include <stdint.h>

#include "track.h"

#define KART_TICK_HZ 60

/* Units per second (Q16.16 after KART_Q), per second squared, or angle units per tick. */
#define KART_TOP_SPEED 30          /* throttle on the asphalt */
#define KART_ACCEL 18              /* throttle */
#define KART_COAST 6               /* no pedal: slows towards 0 */
#define KART_BRAKE 36              /* brake while moving forwards, or throttle while moving backwards */
#define KART_REVERSE_ACCEL 8       /* brake held from a stop */
#define KART_REVERSE_TOP 8
#define KART_GRASS_TOP 8           /* off the asphalt: faster than this slows down hard */
#define KART_GRASS_DECEL 40
#define KART_TURN_PER_TICK 364     /* angle units per tick at full steer and full turning speed (120 degrees/s) */
#define KART_TURN_FULL_SPEED 10    /* below this speed the turn rate scales down with the speed */
#define KART_CONTACT_RADIUS 2      /* two karts closer than this are pushed apart */

/* One tick's controls: throttle and brake 0 or 1, steer -128 (left) to 127 (right). int8_t, never plain char,
 * whose sign differs between x86-64 and PowerPC. */
struct kart_input {
  uint8_t throttle, brake;
  int8_t steer;
};

/* Every field is an int32_t (or uint32_t), so race_hash can write them one by one; there is no padding to hash. */
struct kart {
  int32_t x, z;      /* position, Q16.16 */
  int32_t speed;     /* along the heading, Q16.16 units per second (negative backwards) */
  int32_t heading;   /* 0 .. 65535 */
  int32_t on_track;  /* 1 on the asphalt at the last progress update */
  int32_t seg;       /* the segment found at the last progress update */
  int32_t dist;      /* distance along the lap at the last progress update, Q16.16 */
  int32_t quarter;   /* dist * 4 / lap length: 0 .. 3 */
  int32_t checkpoint; /* checkpoints passed in order since the last counted lap: 0 .. 3 */
  int32_t lap;       /* counted forward crossings of the line: 0 on the grid, 1 in lap 1, 4 when finished */
  int32_t progress;  /* (lap - 1) * lap length + distance since the line, Q16.16 (negative behind the line) */
  int32_t finished;  /* 1 after the third lap */
  int32_t finish_time; /* the race timer when it finished, ticks */
  int32_t place;     /* 1 .. number of karts */
};

/* One tick: speed from throttle, brake and drag (and the grass when on_track is 0), heading from steer scaled by
 * speed (reversed when moving backwards), then position, clamped to the track's world rectangle. */
void kart_step(struct kart *k, const struct kart_input *in, const struct track *t);

/* Pushes a and b apart along the line between them when they are closer than KART_CONTACT_RADIUS, each by half of
 * the overlap (a towards -dir, b towards +dir, dir from a to b; +x when they are at the same point), then clamps
 * both to the world rectangle. Returns 1 when they touched, else 0. */
int kart_contact(struct kart *a, struct kart *b, const struct track *t);

#endif
