/* Fixed-point numbers for the kart race (game/kart). Portable C11, integers only: no float anywhere in the race
 * logic, so the host (x86-64), the big-endian lane (64-bit PowerPC under QEMU) and the PS3 give the same bits.
 * Q16.16: an int32_t holding value * 65536. Every product of two Q16.16 values is made in int64_t and divided (never
 * shifted, so a negative value is never shifted) back to Q16.16; C division truncates towards zero on every compiler.
 * Byte order: plain integers in the machine's own order; race_hash (replay.c) writes them out in a fixed order. */
#ifndef KART_FIXED_H
#define KART_FIXED_H

#include <stdint.h>

#define KART_ONE 65536 /* 1.0 in Q16.16 */
#define KART_Q(units) ((int32_t)(units) * KART_ONE) /* a whole number of units to Q16.16 */

/* a * b for two Q16.16 values. */
static inline int32_t kart_mul(int32_t a, int32_t b) {
  return (int32_t)(((int64_t)a * (int64_t)b) / KART_ONE);
}

/* a / b for two Q16.16 values (b != 0). */
static inline int32_t kart_div(int32_t a, int32_t b) {
  return (int32_t)(((int64_t)a * KART_ONE) / (int64_t)b);
}

static inline int32_t kart_abs(int32_t a) {
  return a < 0 ? -a : a;
}

static inline int32_t kart_clamp(int32_t v, int32_t lo, int32_t hi) {
  return v < lo ? lo : v > hi ? hi : v;
}

/* The integer square root: the largest r with r * r <= v (bit by bit, exact for every value). Defined in track.c.
 * The square root of a squared Q16.16 length (Q32.32, in int64_t) is that length in Q16.16. */
uint32_t kart_isqrt(uint64_t v);

#endif
