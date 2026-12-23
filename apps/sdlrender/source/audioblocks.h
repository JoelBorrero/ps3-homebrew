/* The blocks of the PS3's audio port, written in pieces of any size (ticket 038; docs/sdlrender.md, "Sound"). No PS3
 * calls, so tests/host/sdl_audioblocks_test.c tests it with a simulated reader. Needs engine/src/mixer.c's audio_ring,
 * which says which blocks are due.
 * The port's read index is only known modulo its 16 blocks. After AUDIOBLOCKS_GAP_NS without a look at it the reader may
 * have passed all that was written, once or many times, so the ring starts again just after it.
 * Byte order: samples and floats are in the machine's own order; the PPU's is the port's. */
#ifndef SDLRENDER_AUDIOBLOCKS_H
#define SDLRENDER_AUDIOBLOCKS_H

#include <stdint.h>

#include "engine/mixer.h"

#define AUDIOBLOCKS_BLOCKS 16u
#define AUDIOBLOCKS_LEAD 14u  /* the blocks kept written ahead of the reader's: 74.7 ms */
#define AUDIOBLOCKS_FRAMES 256u
#define AUDIOBLOCKS_GAP_NS UINT64_C(74000000)

typedef struct {
  struct audio_ring ring;
  unsigned due[AUDIO_RING_MAX_BLOCKS]; /* the blocks to write now */
  uint32_t frames, next;               /* their frames, and the next one to write */
  uint64_t asked;                      /* the clock at the last look at the reader */
  int started;                         /* whether there was one */
  unsigned restarts;                   /* gaps in the sound: the times the ring started again */
} audioblocks;

static inline void audioblocks_init(audioblocks *b) {
  *b = (audioblocks){0};
  audio_ring_init(&b->ring, AUDIOBLOCKS_BLOCKS, AUDIOBLOCKS_LEAD);
}

/* How many frames to write now, whole blocks, given the port's read index and the clock in nanoseconds. */
static inline uint32_t audioblocks_wanted(audioblocks *b, uint64_t read, uint64_t ns) {
  const unsigned at = (unsigned)(read % AUDIOBLOCKS_BLOCKS);
  const int late = b->started && ns - b->asked > AUDIOBLOCKS_GAP_NS;
  if (!b->started || late) {
    audio_ring_init(&b->ring, AUDIOBLOCKS_BLOCKS, AUDIOBLOCKS_LEAD);
    b->ring.next = (at + 1) % AUDIOBLOCKS_BLOCKS;
  }
  const unsigned before = b->ring.underruns;
  b->frames = audio_ring_due(&b->ring, at, b->due) * AUDIOBLOCKS_FRAMES;
  b->next = 0;
  b->restarts += late || b->ring.underruns != before;
  b->asked = ns;
  b->started = 1;
  return b->frames;
}

/* Writes frames (left, right) after those already written to the blocks due, as floats, v / 32768, in the port's
 * buffer. Frames past those wanted are dropped. */
static inline void audioblocks_write(audioblocks *b, float *port, const int16_t *lr, uint32_t frames) {
  for (uint32_t i = 0; i < frames && b->next < b->frames; i++, b->next++) {
    float *to = port + 2 * (b->due[b->next / AUDIOBLOCKS_FRAMES] * AUDIOBLOCKS_FRAMES + b->next % AUDIOBLOCKS_FRAMES);
    to[0] = (float)lr[2 * i] / 32768.0f;
    to[1] = (float)lr[2 * i + 1] / 32768.0f;
  }
}

#endif
