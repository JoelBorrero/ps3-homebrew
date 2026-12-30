/* The round's tune (ticket 060), written for this project. synth.c makes the sound from these tables and round.c the notes that the
 * players see, so both always agree. Another tune is a change of this file only: README.md, "Another tune". */
#ifndef HYDRA_SCORE_H
#define HYDRA_SCORE_H
#include <stdint.h>
#define SCORE_RATE 22050
/* The parts, in beats. */
#define LEAD_IN 8               /* until the first note reaches the front head */
#define CALM 48
#define RUSH 8                  /* the tempo rises, no notes */
#define FAST 64
#define CODA 8
#define BEATS (LEAD_IN + CALM + RUSH + FAST + CODA)
/* The melody: the pitch (a MIDI number, 0 is silence), the length in half beats, and whether the players see it as a note. A seen tone
 * starts on a beat. */
typedef struct { uint8_t pitch, steps, seen; } Tone;
#define N(p, s) {p, s, 1}
#define T(p, s) {p, s, 0}
static const Tone melody[] = {
  /* lead-in: two bars */
  T(0, 4), T(69, 1), T(0, 1), T(69, 1), T(0, 1),  T(62, 1), T(0, 1), T(65, 1), T(0, 1), T(69, 2), T(0, 2),
  /* calm, 12 bars: a note on the first and the third beat */
  N(62, 2), T(65, 1), T(69, 1), N(74, 2), T(72, 1), T(69, 1),    N(70, 2), T(69, 1), T(67, 1), N(65, 3), T(0, 1),
  N(67, 2), T(70, 1), T(74, 1), N(79, 2), T(77, 1), T(74, 1),    N(76, 2), T(73, 1), T(70, 1), N(69, 3), T(0, 1),
  N(74, 2), T(69, 1), T(65, 1), N(62, 2), T(64, 1), T(65, 1),    N(70, 2), T(74, 1), T(77, 1), N(74, 2), T(70, 1), T(0, 1),
  N(79, 2), T(74, 1), T(70, 1), N(73, 2), T(76, 1), T(73, 1),    N(74, 3), T(0, 1), N(62, 2), T(0, 2),
  N(72, 2), T(69, 1), T(72, 1), N(77, 3), T(76, 1),              N(76, 2), T(72, 1), T(67, 1), N(67, 2), T(72, 2),
  N(74, 2), T(70, 1), T(74, 1), N(65, 2), T(67, 1), T(70, 1),    N(69, 2), T(73, 1), T(76, 1), N(81, 3), T(0, 1),
  /* rush, 2 bars */
  T(69, 1), T(0, 1), T(69, 1), T(0, 1), T(70, 1), T(0, 1), T(70, 1), T(0, 1),
  T(73, 1), T(73, 1), T(74, 1), T(74, 1), T(76, 1), T(76, 1), T(79, 1), T(81, 1),
  /* fast, 16 bars: three notes in a bar, sometimes four */
  N(74, 2), N(69, 1), T(65, 1), T(62, 1), T(65, 1), N(69, 2),    N(77, 2), T(72, 1), T(74, 1), N(72, 2), N(65, 1), T(69, 1),
  N(67, 2), N(70, 2), T(74, 1), T(70, 1), N(79, 2),              N(76, 1), T(73, 1), N(69, 2), N(73, 2), T(0, 2),
  N(62, 2), N(69, 1), T(74, 1), T(77, 1), T(74, 1), N(69, 2),    N(72, 1), T(77, 1), T(81, 2), N(77, 2), N(72, 1), T(69, 1),
  N(67, 2), T(72, 1), T(76, 1), N(79, 2), N(76, 2),              N(73, 1), T(76, 1), N(81, 2), T(79, 1), T(76, 1), N(69, 2),
  N(70, 2), N(74, 1), T(77, 1), N(82, 2), T(77, 2),              N(79, 2), T(76, 1), T(72, 1), N(67, 2), N(72, 2),
  N(74, 1), T(77, 1), N(81, 2), T(77, 1), T(74, 1), N(69, 2),    N(65, 2), N(69, 1), T(67, 1), N(65, 1), T(64, 1), N(62, 2),
  N(70, 1), T(74, 1), N(79, 2), N(74, 1), T(70, 1), T(67, 2),    N(65, 1), T(70, 1), T(74, 2), N(77, 2), N(70, 2),
  N(69, 1), T(73, 1), N(76, 2), N(79, 1), T(76, 1), N(73, 2),    N(69, 2), N(73, 2), N(76, 2), N(81, 2),
  /* coda, 2 bars */
  T(74, 1), T(69, 1), T(65, 1), T(69, 1), T(74, 2), T(77, 2), T(74, 1), T(0, 7),
};
/* The chord of each half bar from the start: root and kind (0 minor, 1 major, 2 with a seventh). */
typedef struct { uint8_t root, kind; } Chord;
#define DM {50, 0}
#define GM {43, 0}
#define A7 {45, 2}
#define BB {46, 1}
#define F_ {41, 1}
#define C_ {48, 1}
#define TWO(c) c, c
static const Chord chords[BEATS / 2] = {
  TWO(DM), DM, A7,
  TWO(DM), TWO(BB), TWO(GM), TWO(A7), TWO(DM), TWO(BB), GM, A7, TWO(DM), TWO(F_), TWO(C_), TWO(BB), TWO(A7),
  TWO(DM), TWO(A7),
  TWO(DM), TWO(F_), TWO(GM), TWO(A7), TWO(DM), TWO(F_), TWO(C_), TWO(A7), TWO(BB), TWO(C_), TWO(DM), TWO(DM), TWO(GM), TWO(BB),
  TWO(A7), TWO(A7),
  TWO(DM), TWO(DM)};
/* The samples of a beat: 96 beats a minute, then 144. */
static inline uint32_t beat_samples(int b)
{
    const uint32_t slow = SCORE_RATE * 60 / 96, fast = SCORE_RATE * 60 / 144;
    b -= LEAD_IN + CALM;
    return b < 0 ? slow : b >= RUSH ? fast : slow - (slow - fast) * (uint32_t)(b + 1) / (RUSH + 1);
}
/* The row that a pitch is shown in: 0 up, 1 middle, 2 down. */
static inline int score_row(int pitch)
{
    return pitch >= 74 ? 0 : pitch >= 69 ? 1 : 2;
}

#endif
