/* maths: every newlib maths function the translator's tests cover, on many numbers (ticket 051; docs/translator.md, "Maths and C
 * calls (051)"). For each one it prints a hash of all results, bit by bit, and of errno after each call. The numbers: special
 * values of either sign (every pair of them for two arguments), then MATHS_INPUTS seeded ones of a game's size and as many
 * of any bits, NaNs included. Then a few calls of strcspn, rand and srand. generate.sh of tests/switch-host/xlat_maths links
 * the object twice: with libnx for the translator, and with qemu/start.c, to run newlib itself under qemu-aarch64. */
#include <assert.h>
#include <errno.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef MATHS_INPUTS
#define MATHS_INPUTS 2000
#endif

/* Without their signs: 0, the subnormals' ends, 1 and 0.5 with their neighbours, pi, where exp and tanh saturate, where every
 * float is whole, where an int ends, the largest, infinity, a signalling NaN, the default NaN and one with a payload. */
static const uint32_t singles[] = {
    0x00000000, 0x00000001, 0x007fffff, 0x00800000, 0x33800000, 0x3e800000, 0x3effffff, 0x3f000000,
    0x3f000001, 0x3f7fffff, 0x3f800000, 0x3f800001, 0x3fc00000, 0x40000000, 0x40200000, 0x40400000,
    0x40490fdb, 0x42b17217, 0x42b17218, 0x42cff1b5, 0x4b000000, 0x4b000001, 0x4effffff, 0x4f000000,
    0x5f000000, 0x7f000000, 0x7f7fffff, 0x7f800000, 0x7f800001, 0x7fc00000, 0x7fc12345,
};
static const uint64_t doubles[] = {
    0x0000000000000000, 0x0000000000000001, 0x000fffffffffffff, 0x0010000000000000, 0x3ca0000000000000,
    0x3fd0000000000000, 0x3fdfffffffffffff, 0x3fe0000000000000, 0x3fe0000000000001, 0x3fefffffffffffff,
    0x3ff0000000000000, 0x3ff0000000000001, 0x3ff8000000000000, 0x4000000000000000, 0x4008000000000000,
    0x400921fb54442d18, 0x40862e42fefa39ef, 0x40862e42fefa39f0, 0x4330000000000000, 0x43e0000000000000,
    0x7fe0000000000000, 0x7fefffffffffffff, 0x7ff0000000000000, 0x7ff0000000000001, 0x7ff8000000000000,
    0x7ff8000000012345,
};
#define SINGLES (2 * (sizeof singles / sizeof singles[0])) /* with both signs */
#define DOUBLES (2 * (sizeof doubles / sizeof doubles[0]))

static float float_of(uint32_t bits)
{
  float v;
  memcpy(&v, &bits, sizeof v);
  return v;
}
static double double_of(uint64_t bits)
{
  double v;
  memcpy(&v, &bits, sizeof v);
  return v;
}
static float single(unsigned i) { return float_of(singles[i / 2] | (uint32_t)(i & 1) << 31); }
static double twice(unsigned i) { return double_of(doubles[i / 2] | (uint64_t)(i & 1) << 63); }

/* xorshift64: the same numbers for every function */
static uint64_t seed, hash;
static uint64_t next(void)
{
  seed ^= seed << 13;
  seed ^= seed >> 7;
  seed ^= seed << 17;
  return seed;
}
/* A number of a game's size, up to 8 or up to 100 of either sign, or any bits */
static double sized(uint64_t bits) { return (double)(int64_t)bits * 0x1p-63 * (bits & 1 ? 8 : 100); }
static float some_float(int any)
{
  const uint64_t bits = next();
  return any ? float_of((uint32_t)(bits >> 32)) : (float)sized(bits);
}
static double some_double(int any)
{
  const uint64_t bits = next();
  return any ? double_of(bits) : sized(bits);
}

static void mix(uint64_t v)
{
  hash = (hash ^ v) * 0x100000001b3;
  hash ^= hash >> 29;
}
static void take(uint64_t result)
{
  mix(result);
  mix((uint64_t)errno);
  errno = 0;
}
static void take_float(float v)
{
  uint32_t bits;
  memcpy(&bits, &v, sizeof bits);
  take(bits);
}
static void take_double(double v)
{
  uint64_t bits;
  memcpy(&bits, &v, sizeof bits);
  take(bits);
}

static void begin(void)
{
  seed = 51;
  hash = 0xcbf29ce484222325;
}
static void line(const char *name, uint64_t value)
{
  char text[40];
  size_t n = strlen(name);
  memcpy(text, name, n);
  text[n++] = ' ';
  for (int shift = 60; shift >= 0; shift -= 4)
    text[n++] = "0123456789abcdef"[value >> shift & 15];
  text[n] = 0;
  puts(text);
}

/* One test_<name> function for each maths function, not inlined, so that a compiler has no huge main to work on. */
#define TEST(name, specials, special, number, taken) \
  static void __attribute__((noinline)) test_##name(void) \
  { \
    begin(); \
    for (unsigned i = 0; i < specials; i++) \
      taken(name(special(i))); \
    for (int any = 0; any < 2; any++) \
      for (int i = 0; i < MATHS_INPUTS; i++) \
        taken(name(number(any))); \
    line(#name, hash); \
  }
#define TEST2(name, specials, special, type, number, taken) \
  static void __attribute__((noinline)) test_##name(void) \
  { \
    begin(); \
    for (unsigned i = 0; i < specials; i++) \
      for (unsigned j = 0; j < specials; j++) \
        taken(name(special(i), special(j))); \
    for (int any = 0; any < 2; any++) \
      for (int i = 0; i < MATHS_INPUTS; i++) { \
        const type first = number(any); \
        taken(name(first, number(any))); \
      } \
    line(#name, hash); \
  }
#define FLOAT(name) TEST(name, SINGLES, single, some_float, take_float)
#define FLOAT2(name) TEST2(name, SINGLES, single, float, some_float, take_float)
#define DOUBLE(name) TEST(name, DOUBLES, twice, some_double, take_double)
#define DOUBLE2(name) TEST2(name, DOUBLES, twice, double, some_double, take_double)
#define FLOAT_LONG(name) TEST(name, SINGLES, single, some_float, take)
#define DOUBLE_LONG(name) TEST(name, DOUBLES, twice, some_double, take)

/* What the two likeliest games and the two after them call, then their neighbours */
#define FUNCTIONS \
  FLOAT2(powf) FLOAT(expf) FLOAT2(hypotf) FLOAT(sqrtf) FLOAT2(atan2f) FLOAT2(fmodf) FLOAT(tanhf) FLOAT(atanf) \
  DOUBLE(sqrt) DOUBLE2(atan2) FLOAT_LONG(lroundf) FLOAT(exp2f) FLOAT(log2f) \
  FLOAT(logf) FLOAT(expm1f) FLOAT(cbrtf) FLOAT(floorf) FLOAT(ceilf) FLOAT(roundf) FLOAT(truncf) FLOAT(rintf) \
  FLOAT2(fminf) FLOAT2(fmaxf) FLOAT_LONG(lrintf) DOUBLE2(pow) DOUBLE(exp) DOUBLE(log) DOUBLE2(hypot) DOUBLE2(fmod) \
  DOUBLE(tanh) DOUBLE(atan) DOUBLE_LONG(lround) DOUBLE(floor) DOUBLE(ceil) DOUBLE(round) DOUBLE(exp2) \
  FLOAT(asinf) FLOAT(acosf) DOUBLE(asin) DOUBLE(acos) FLOAT(log10f) FLOAT(sinhf) FLOAT(coshf)
FUNCTIONS

static void c_calls(void)
{
  static const char *const texts[] = {"", "a", "track.sav", "/sd/track", "none"}, *const sets[] = {"", "/.", "v", "xyz"};
  static const unsigned seeds[] = {0, 1, 51, 0x80000000, 0xffffffff};
  begin();
  for (unsigned i = 0; i < sizeof texts / sizeof texts[0]; i++)
    for (unsigned j = 0; j < sizeof sets / sizeof sets[0]; j++)
      mix(strcspn(texts[i], sets[j]));
  line("strcspn", hash);
  begin();
  for (int i = 0; i < 8; i++)
    mix((uint64_t)rand()); /* before any srand */
  for (unsigned i = 0; i < sizeof seeds / sizeof seeds[0]; i++) {
    srand(seeds[i]);
    for (int j = 0; j < 8; j++)
      mix((uint64_t)rand());
  }
  line("srand", hash);
}

int main(void)
{
#undef TEST
#undef TEST2
#define TEST(name, ...) test_##name();
#define TEST2(name, ...) test_##name();
  FUNCTIONS
  c_calls();
  assert(seed != 0); /* xorshift never gives 0: here so that __assert_func is called by name */
  return 0;
}
