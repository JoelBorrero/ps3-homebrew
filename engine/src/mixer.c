/* The mixer, the audio ring and the blip; see engine/include/engine/mixer.h. Portable C11.
 * Byte order: int16_t samples and float output in the machine's own order. */
#include "engine/mixer.h"

#include <stddef.h>
#include <string.h>

#define SUM_MIN (-32768 * 256)
#define SUM_MAX (32767 * 256)

void mixer_init(struct mixer *m) {
  if (m == NULL) return;
  memset(m, 0, sizeof *m);
}

int mixer_play(struct mixer *m, const int16_t *samples, uint32_t length, int gain, int pan) {
  if (m == NULL || samples == NULL || gain < 0 || gain > MIXER_GAIN_ONE || pan < -MIXER_PAN_MAX || pan > MIXER_PAN_MAX)
    return -1;
  for (int i = 0; i < MIXER_VOICES; i++) {
    struct mixer_voice *v = &m->voices[i];
    if (v->samples != NULL) continue;
    v->samples = samples;
    v->length = length;
    v->pos = 0;
    v->left = (int32_t)gain * (256 - (int32_t)pan) / 512;
    v->right = (int32_t)gain * (256 + (int32_t)pan) / 512;
    return i;
  }
  return -1;
}

static void finish_empty(struct mixer *m) {
  for (int i = 0; i < MIXER_VOICES; i++) {
    struct mixer_voice *v = &m->voices[i];
    if (v->samples != NULL && v->pos >= v->length) {
      v->samples = NULL;
      m->finished++;
    }
  }
}

void mixer_render(struct mixer *m, float *out, uint32_t frames) {
  if (m == NULL || out == NULL) return;
  finish_empty(m); /* voices of length 0 */
  for (uint32_t f = 0; f < frames; f++) {
    int32_t l = 0, r = 0;
    for (int i = 0; i < MIXER_VOICES; i++) {
      struct mixer_voice *v = &m->voices[i];
      if (v->samples == NULL) continue;
      const int32_t s = v->samples[v->pos++];
      l += s * v->left;
      r += s * v->right;
      if (v->pos >= v->length) {
        v->samples = NULL;
        m->finished++;
      }
    }
    if (l < SUM_MIN) l = SUM_MIN;
    if (l > SUM_MAX) l = SUM_MAX;
    if (r < SUM_MIN) r = SUM_MIN;
    if (r > SUM_MAX) r = SUM_MAX;
    out[2 * f] = (float)l / (32768.0f * 256.0f);
    out[2 * f + 1] = (float)r / (32768.0f * 256.0f);
  }
}

int audio_ring_init(struct audio_ring *r, unsigned blocks, unsigned lead) {
  if (r == NULL || blocks < 2 || blocks > AUDIO_RING_MAX_BLOCKS || (blocks & (blocks - 1)) != 0 || lead < 1 ||
      lead > blocks - 2)
    return -1;
  r->blocks = blocks;
  r->lead = lead;
  r->next = 1;
  r->underruns = 0;
  return 0;
}

unsigned audio_ring_due(struct audio_ring *r, unsigned read, unsigned out[AUDIO_RING_MAX_BLOCKS]) {
  if (r == NULL || out == NULL) return 0;
  const unsigned mask = r->blocks - 1;
  read &= mask;
  /* How far next is past read + 1: 0 to lead - 1 means blocks are due, lead means the ring is full, more means the
   * reader has passed next. */
  unsigned ahead = (r->next - read - 1) & mask;
  if (ahead > r->lead) {
    r->next = (read + 1) & mask;
    r->underruns++;
    ahead = 0;
  }
  unsigned n = 0;
  while (ahead < r->lead) {
    out[n++] = r->next;
    r->next = (r->next + 1) & mask;
    ahead++;
  }
  return n;
}

void synth_blip(int16_t *out, uint32_t n, uint32_t rate, uint32_t f0_hz, uint32_t f1_hz) {
  if (out == NULL || rate == 0) return;
  const uint32_t nyquist = rate / 2;
  if (f0_hz > nyquist) f0_hz = nyquist;
  if (f1_hz > nyquist) f1_hz = nyquist;
  uint32_t phase = 0; /* a full turn is 2^32 */
  for (uint32_t i = 0; i < n; i++) {
    const int64_t f = (int64_t)f0_hz + ((int64_t)f1_hz - (int64_t)f0_hz) * (int64_t)i / (int64_t)n;
    const uint32_t step = (uint32_t)(((uint64_t)f << 32) / rate);
    const int32_t amplitude = (int32_t)((int64_t)SYNTH_BLIP_AMPLITUDE * (int64_t)(n - i) / (int64_t)n);
    out[i] = (int16_t)((phase & 0x80000000u) ? -amplitude : amplitude);
    phase += step;
  }
}
