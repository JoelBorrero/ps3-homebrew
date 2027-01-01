/* The C library's single-precision functions as the host's programs get them (ticket 062): worked out in double and rounded once, so
 * that every C library gives the same numbers. sinf and the others themselves differ in the last bit from one to the next, and then a
 * race ends in another state. Only for make-files.c and tests/host/fjordrally_rules, through SDL.h: the translated game has the
 * Switch's own functions, which are the same on every machine (040, 051). */
#ifndef FJORDRALLY_MATHS_H
#define FJORDRALLY_MATHS_H

#include <math.h>

static inline float maths_sin(float x) { return (float)sin((double)x); }
static inline float maths_cos(float x) { return (float)cos((double)x); }
static inline float maths_atan(float x) { return (float)atan((double)x); }
static inline float maths_atan2(float y, float x) { return (float)atan2((double)y, (double)x); }
static inline float maths_hypot(float x, float y) { return (float)sqrt((double)x * (double)x + (double)y * (double)y); }
static inline float maths_pow(float x, float y) { return (float)pow((double)x, (double)y); }
static inline float maths_exp(float x) { return (float)exp((double)x); }

#define sinf maths_sin
#define cosf maths_cos
#define atanf maths_atan
#define atan2f maths_atan2
#define hypotf maths_hypot
#define powf maths_pow
#define expf maths_exp

#endif
