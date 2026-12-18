/* A small software mixer, the audio ring's block arithmetic and a synthesised sound effect (engine/src/mixer.c).
 * Portable C11. Mixing is done in int32_t and each output sample is converted to float once, by a division by a
 * power of two, so the floats are exact and the same on every compiler (build with -std=c11, never gnu11, so that
 * nothing is contracted into a fused multiply-add).
 * Byte order: samples are int16_t and the output floats, both in the machine's own order, made in memory and never
 * read from a file. On the PS3 the PPU writes them big-endian, the order the audio port reads. */
#ifndef ENGINE_MIXER_H
#define ENGINE_MIXER_H

#include <stdint.h>

#define MIXER_VOICES 8
#define MIXER_GAIN_ONE 256 /* gain 0 to 256; 256 is 1.0 */
#define MIXER_PAN_MAX 256  /* pan -256 (left) to 256 (right) */

struct mixer_voice {
  const int16_t *samples; /* mono; NULL when the voice is free */
  uint32_t length, pos;
  int32_t left, right; /* gain * (256 - pan) / 512 and gain * (256 + pan) / 512 */
};

struct mixer {
  struct mixer_voice voices[MIXER_VOICES];
  uint32_t finished; /* voices that played to their end */
};

/* All voices free, finished 0. */
void mixer_init(struct mixer *m);

/* Starts a voice on length mono samples (kept by pointer: they must stay valid until the voice ends) with a gain of
 * 0 to 256 and a pan of -256 to 256. Returns the voice number (0 to 7), or -1 when every voice is busy (no voice is
 * stolen), m or samples is NULL, or gain or pan is out of range. */
int mixer_play(struct mixer *m, const int16_t *samples, uint32_t length, int gain, int pan);

/* Writes frames interleaved stereo floats (left, right) to out: for each frame, every voice adds s * left and
 * s * right to int32_t sums, the sums are clamped to [-32768 * 256, 32767 * 256], and each is written as
 * (float)sum / (32768.0f * 256.0f). A voice is freed the moment its last sample is mixed (a voice of length 0 at
 * the first render, writing nothing) and m->finished counts it. Does nothing when m or out is NULL. */
void mixer_render(struct mixer *m, float *out, uint32_t frames);

/* The block arithmetic of an audio port's ring buffer of blocks: the hardware reads block `read`, then read + 1,
 * and so on modulo blocks; the program keeps blocks read + 1 to read + lead written ahead and never writes block
 * read. next is the next block to write. */
struct audio_ring {
  unsigned blocks, lead, next, underruns;
};

#define AUDIO_RING_MAX_BLOCKS 32

/* blocks a power of two from 2 to 32, lead 1 to blocks - 2. next starts at 1, for a reader starting at block 0.
 * Returns 0, or -1 (r unchanged) when r is NULL or a value is out of range. */
int audio_ring_init(struct audio_ring *r, unsigned blocks, unsigned lead);

/* Given the block being read now, puts in out, in order, the blocks to write now: from next up to read + lead
 * (modulo blocks), and returns how many (0 when the ring is already full, that is next is read + lead + 1). When
 * next is not one of read + 1 to read + lead + 1, the reader has overtaken the writer: next restarts at read + 1
 * and underruns counts one. Afterwards next is read + lead + 1. read is taken modulo blocks. Returns 0 when r or out
 * is NULL. */
unsigned audio_ring_due(struct audio_ring *r, unsigned read, unsigned out[AUDIO_RING_MAX_BLOCKS]);

/* Writes n samples of a square wave whose frequency slides linearly from f0_hz to f1_hz while its amplitude fades
 * linearly from SYNTH_BLIP_AMPLITUDE to 0, at rate samples per second. Integers only (a 32-bit phase accumulator),
 * so the samples are the same on every compiler and machine. Writes nothing when out is NULL or rate is 0;
 * frequencies above rate / 2 are taken as rate / 2. */
#define SYNTH_BLIP_AMPLITUDE 16000
void synth_blip(int16_t *out, uint32_t n, uint32_t rate, uint32_t f0_hz, uint32_t f1_hz);

#endif
