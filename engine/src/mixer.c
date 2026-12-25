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

int mixer_loop_start(struct mixer *m, int n, const int16_t *samples, uint32_t length, int32_t step) {
  if (m == NULL || n < 0 || n >= MIXER_LOOPS || step < 0 || step > MIXER_STEP_MAX ||
      (samples != NULL && (length < MIXER_LOOP_MIN || length > MIXER_LOOP_MAX)))
    return -1;
  struct mixer_loop *p = &m->loops[n];
  memset(p, 0, sizeof *p);
  p->samples = samples;
  p->length = length;
  p->to_step = step;
  p->step = step * MIXER_GLIDE;
  return 0;
}

void mixer_loop_set(struct mixer *m, int n, int32_t step, int gain, int pan) {
  if (m == NULL || n < 0 || n >= MIXER_LOOPS || step < 0 || step > MIXER_STEP_MAX || gain < 0 || gain > MIXER_GAIN_ONE ||
      pan < -MIXER_PAN_MAX || pan > MIXER_PAN_MAX)
    return;
  struct mixer_loop *p = &m->loops[n];
  const int32_t left = (int32_t)gain * (256 - (int32_t)pan) / 2, right = (int32_t)gain * (256 + (int32_t)pan) / 2;
  if (step == p->to_step && left == p->to_left && right == p->to_right) return;
  p->to_step = step;
  p->to_left = left;
  p->to_right = right;
  p->d_step = (step * MIXER_GLIDE - p->step) / MIXER_GLIDE;
  p->d_left = (left * MIXER_GLIDE - p->left) / MIXER_GLIDE;
  p->d_right = (right * MIXER_GLIDE - p->right) / MIXER_GLIDE;
  p->glide = MIXER_GLIDE;
}

/* Adds the next frames of loop p to sums (left, right). The largest product, -32768 * 65536, just fits an int32_t. */
static void add_loop(struct mixer_loop *p, int32_t *sums, uint32_t frames) {
  const int16_t *const samples = p->samples;
  const uint32_t length = p->length;
  uint32_t pos = p->pos, frac = p->frac;
  int32_t step = p->step, left = p->left, right = p->right;
  while (frames > 0) {
    uint32_t n = frames;
    int32_t d_step = 0, d_left = 0, d_right = 0;
    if (p->glide > 0) {
      if (n > (uint32_t)p->glide) n = (uint32_t)p->glide;
      d_step = p->d_step;
      d_left = p->d_left;
      d_right = p->d_right;
    }
    for (uint32_t i = 0; i < n; i++) {
      const int32_t a = samples[pos], b = samples[pos + 1 == length ? 0 : pos + 1];
      const int32_t s = a + (b - a) * (int32_t)(frac >> 2) / 16384;
      sums[0] += s * (left / MIXER_GLIDE) / 256;
      sums[1] += s * (right / MIXER_GLIDE) / 256;
      sums += 2;
      frac += (uint32_t)(step / MIXER_GLIDE);
      pos += frac >> 16;
      frac &= 65535u;
      if (pos >= length) pos -= length;
      step += d_step;
      left += d_left;
      right += d_right;
    }
    frames -= n;
    if (p->glide > 0 && (p->glide -= (int32_t)n) == 0) {
      /* There, but for less than one part in 65536 when the glide began in the middle of another. */
      step = p->to_step * MIXER_GLIDE;
      left = p->to_left * MIXER_GLIDE;
      right = p->to_right * MIXER_GLIDE;
    }
  }
  p->pos = pos;
  p->frac = frac;
  p->step = step;
  p->left = left;
  p->right = right;
}

#define CHUNK 256 /* frames mixed at a time: a block of the PS3's audio port */

static void render_chunk(struct mixer *m, float *out, uint32_t frames) {
  int32_t sums[2 * CHUNK];
  memset(sums, 0, 2 * frames * sizeof sums[0]);
  for (int i = 0; i < MIXER_LOOPS; i++) {
    struct mixer_loop *p = &m->loops[i];
    if (p->samples != NULL && (p->glide > 0 || p->left != 0 || p->right != 0)) add_loop(p, sums, frames);
  }
  for (uint32_t f = 0; f < frames; f++) {
    int32_t l = sums[2 * f], r = sums[2 * f + 1];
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

void mixer_render(struct mixer *m, float *out, uint32_t frames) {
  if (m == NULL || out == NULL) return;
  finish_empty(m); /* voices of length 0 */
  while (frames > 0) {
    const uint32_t n = frames < CHUNK ? frames : CHUNK;
    render_chunk(m, out, n);
    out += 2 * n;
    frames -= n;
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
