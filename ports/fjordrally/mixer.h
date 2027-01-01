/* The sound (ticket 062), in place of upstream's mixer: 22,050 samples a second, 16 at a time, in whole numbers. The tunes come from
 * files (tune.h); the motors and effects follow upstream's formulas, but are not its samples. Included by audio.h, whose sfx() stays. */
#ifndef FJORDRALLY_MIXER_H
#define FJORDRALLY_MIXER_H

#include "tune.h"

#define SONGS 5
#define BLOCK 16
#define ONE 4096 /* 1.0 of a loudness */
#define NOINLINE static __attribute__((noinline))

static Tune tunes[2][SONGS]; /* [1]: the last lap's, faster */
static int song = -1, song_fast, music_on = 1;
static float music_gain = 1, music_now = 1;

/* type: 0 square, 1 triangle, 2 narrow pulse, 3 saw, 4 sine, 9 noise around the frequency f. slide is f's factor for each block. */
typedef struct {
  int type;
  float f, slide, vol, pan;
  int t, len, attack;
  u32 phase;
  int band, low;
} Voice;
static Voice vox[24];
static SDL_AudioDeviceID adev;

/* The game sets the first six, the rest is the mixer's. */
typedef struct {
  float f, v, skid, rough, load, pan, now_f, now_v, now_skid, now_rough, now_load;
  u32 phase, phase2;
  int low, low2, band, band_low, rumble;
} Engine;
static Engine eng[4];

static u32 noise_state = 77;
static inline int noise_next(void) /* -32768 to 32767 */
{
  noise_state = noise_state * 1664525 + 1013904223;
  return (int)(noise_state >> 8 & 0xffff) - 32768;
}

static inline u32 phase_step(float f)
{
  return (u32)(f * (65536.f * 65536.f / RATE));
}

NOINLINE void mix_engine(Engine *e, int *out, int n)
{
  e->now_v += (e->v - e->now_v) * .022f;
  e->now_skid += (e->skid - e->now_skid) * .047f;
  e->now_rough += (e->rough - e->now_rough) * .032f;
  if (e->now_v < .0005f && e->now_skid < .0005f)
    return;
  e->now_f += (e->f - e->now_f) * .038f;
  e->now_load += (e->load - e->now_load) * .025f;
  const float cut = .088f + .18f * e->now_load;
  const int c = cut * ONE, c2 = cut * 1.5f * ONE, v = e->now_v * ONE, skid = e->now_skid * .32f * ONE, rough = e->now_rough * 1.1f * ONE;
  const int left = (1 - e->pan) * ONE, right = (1 + e->pan) * ONE;
  const u32 step = phase_step(e->now_f * (1 + .004f * (noise_next() / 32768.f)));
  u32 p = e->phase, p2 = e->phase2;
  int low = e->low, low2 = e->low2, band = e->band, band_low = e->band_low, rumble = e->rumble;
  for (int i = 0; i < n; i++) {
    p += step;
    p2 += step / 2;
    int x = ((int)(p ^ 0x80000000u) >> 16) * 11 >> 4;
    x += p2 < 1632087572u ? 22348 : -13697; /* a pulse, 38 % wide */
    low += (x - low) * c >> 12;
    low2 += (low - low2) * c2 >> 12;
    int y = low2 * (v >> 2) >> 10;
    if (skid | rough) {
      const int noise = noise_next();
      band_low += band * 471 >> 10;
      band += (noise - band_low - (band * 225 >> 10)) * 471 >> 10;
      rumble += (noise - rumble) * 61 >> 10;
      y += (band * (skid >> 1) >> 11) + (rumble * (rough >> 1) >> 11);
    }
    out[2 * i] += (y >> 3) * left >> 9;
    out[2 * i + 1] += (y >> 3) * right >> 9;
  }
  e->phase = p;
  e->phase2 = p2;
  e->low = low;
  e->low2 = low2;
  e->band = band;
  e->band_low = band_low;
  e->rumble = rumble;
}

NOINLINE void mix_voice(Voice *v, int *out, int n)
{
  if (v->t < 0) { /* not yet */
    const int wait = -v->t;
    if (wait >= n) {
      v->t += n;
      return;
    }
    v->t = 0;
    out += 2 * wait;
    n -= wait;
  }
  if (n > v->len - v->t)
    n = v->len - v->t;
  float loud = 1 - (float)v->t / v->len;
  loud *= loud;
  if (v->t < v->attack)
    loud *= (float)(v->t + n) / v->attack;
  loud *= v->vol;
  const int left = loud * (1 - v->pan) * ONE, right = loud * (1 + v->pan) * ONE;
  v->t += n;
  u32 p = v->phase;
  const u32 step = phase_step(v->f);
#define OUT(X) \
  do { \
    const int o = (X); \
    out[2 * i] += o * left >> 9; \
    out[2 * i + 1] += o * right >> 9; \
  } while (0)
  switch (v->type) {
  case 9: {
    const int c = 2 * sinf(PI * clampf(v->f, 20, 5000) / RATE) * 1024;
    int band = v->band, low = v->low;
    for (int i = 0; i < n; i++) {
      low += c * band >> 10;
      band += c * (noise_next() - low - (band * 563 >> 10)) >> 10;
      OUT((band + (band >> 1)) >> 3);
    }
    v->band = band;
    v->low = low;
    break;
  }
  case 1:
    for (int i = 0; i < n; i++) {
      p += step;
      const int x = (int)p >> 15;
      OUT(((x < 0 ? -x : x) - 32768) >> 3);
    }
    break;
  case 4:
    for (int i = 0; i < n; i++) {
      p += step;
      const int x = (int)(p ^ 0x80000000u) >> 16;
      OUT(-(x * (32768 - (x < 0 ? -x : x)) >> 13) >> 3);
    }
    break;
  case 3:
    for (int i = 0; i < n; i++) {
      p += step;
      OUT(((int)(p ^ 0x80000000u) >> 16) * 11 >> 7);
    }
    break;
  default: {
    const u32 width = v->type ? 0x40000000u : 0x80000000u;
    const int high = v->type ? 3686 : 2458, deep = v->type ? -1229 : -2458;
    for (int i = 0; i < n; i++) {
      p += step;
      OUT(p < width ? high : deep);
    }
  }
  }
#undef OUT
  v->phase = p;
  v->f = clampf(v->f * v->slide, 10, 10000);
}

NOINLINE void mix_music(int *out, int n)
{
  if (song < 0 || !music_on)
    return;
  Tune *t = &tunes[song_fast][song];
  music_now += (music_gain - music_now) * .013f;
  const int gain = music_now * 256;
  for (int i = 0; i < n; i++) {
    tune_next(t);
    out[2 * i] += t->value[0] * gain >> 8;
    out[2 * i + 1] += t->value[1] * gain >> 8;
  }
}

/* Loud sums bend instead of breaking off. */
static inline int soft_clip(int x)
{
  int a = x < 0 ? -x : x;
  if (a > 20000) {
    a = 20000 + ((a - 20000) >> 2);
    if (a > 32000)
      a = 32000;
  }
  return x < 0 ? -a : a;
}

/* n is a whole number of blocks. */
static void mix_audio(int16_t *out, int n)
{
  for (int at = 0; at < n; at += BLOCK) {
    int sum[2 * BLOCK] = {0};
    mix_music(sum, BLOCK);
    for (int k = 0; k < 4; k++)
      mix_engine(&eng[k], sum, BLOCK);
    for (int k = 0; k < 24; k++)
      if (vox[k].t < vox[k].len)
        mix_voice(&vox[k], sum, BLOCK);
    for (int i = 0; i < 2 * BLOCK; i++)
      *out++ = soft_clip(sum[i]);
  }
}

static void audio_cb(void *user, Uint8 *stream, int bytes)
{
  (void)user;
  mix_audio((int16_t *)(void *)stream, bytes / 4);
}

/* Starts a sound, in a free voice or in the one that ends soonest. The same one from two karts in one step sounds once, the louder: at the
 * start four of them would only be a loud one, and take a millisecond. */
static void voice(int type, float f0, float f1, float vol, float delay, float attack, float sec, float pan)
{
  if (!adev)
    return;
  SDL_LockAudioDevice(adev);
  const int len = sec * RATE, from = -(int)(delay * RATE);
  for (int k = 0; k < 24; k++)
    if (vox[k].type == type && vox[k].f == f0 && vox[k].t == from && vox[k].len == len) {
      if (vol > vox[k].vol)
        vox[k].vol = vol;
      SDL_UnlockAudioDevice(adev);
      return;
    }
  int best = 0;
  for (int k = 0; k < 24; k++) {
    if (vox[k].t >= vox[k].len) {
      best = k;
      break;
    }
    if (vox[k].len - vox[k].t < vox[best].len - vox[best].t)
      best = k;
  }
  vox[best] = (Voice){.type = type, .f = f0, .slide = powf(f1 / f0, (float)BLOCK / len), .vol = vol, .pan = pan, .t = from,
                      .len = len, .attack = (int)(attack * RATE) + 40};
  SDL_UnlockAudioDevice(adev);
}

static void play_song(int s)
{
  if (adev)
    SDL_LockAudioDevice(adev);
  music_gain = 1;
  if (song != s || song_fast) {
    song = s;
    song_fast = 0;
    tune_seek(&tunes[0][s], 0);
  }
  if (adev)
    SDL_UnlockAudioDevice(adev);
}

/* The last lap: the faster tune, from the same place in it. */
static void music_fast(void)
{
  if (song_fast || song < 1)
    return;
  if (adev)
    SDL_LockAudioDevice(adev);
  const Tune *slow = &tunes[0][song];
  Tune *fast = &tunes[1][song];
  if (slow->count)
    tune_seek(fast, (u32)((uint64_t)slow->at * fast->count / slow->count));
  song_fast = 1;
  if (adev)
    SDL_UnlockAudioDevice(adev);
}

static void audio_init(void)
{
  SDL_AudioSpec want = {.freq = RATE, .format = AUDIO_S16SYS, .channels = 2, .samples = 256, .callback = audio_cb};
  adev = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);
  if (adev)
    SDL_PauseAudioDevice(adev, 0);
  else
    printf("fjordrally: no sound: %s\n", SDL_GetError());
}

#endif
