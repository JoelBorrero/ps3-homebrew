/* SDL2 audio test program (ticket 038), written for this project. It plays three tones of its own, made in integers, one
 * after another, 40 frames each, and draws their level: from a callback (44,100 Hz, mono, 16 bits), from SDL_QueueAudio
 * (48,000 Hz, stereo, floats) and from SDL_OpenAudio's callback (22,050 Hz, mono, 8 bits). The translator replaces every
 * SDL call with a wrapper in the runtime (translator/runtime/sdl.c). The lanes give it a virtual clock and a simulated
 * sound device (tests/switch-host/xlat_sdlaudio/audio.h), and hash the samples and frames 1, 2, 30, 60 and 120; on a
 * console the sound is real (apps/sdlrender).
 *
 * It calls each of the 22 functions of docs/translator.md, "SDL2 audio (038)". It ends after 120 frames, or at
 * SDL_QUIT. */
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include <SDL.h>

#define W 1280
#define H 720
#define FRAMES 120
#define PART (FRAMES / 3)

/* The layout the runtime reads and writes. */
#define AT(field, offset) _Static_assert(offsetof(SDL_AudioSpec, field) == (offset), "SDL_AudioSpec." #field)
_Static_assert(sizeof(SDL_AudioSpec) == 32, "SDL_AudioSpec");
AT(freq, 0);
AT(format, 4);
AT(channels, 6);
AT(silence, 7);
AT(samples, 8);
AT(size, 12);
AT(callback, 16);
AT(userdata, 24);
_Static_assert(offsetof(SDL_Event, adevice.which) == 8, "SDL_Event.adevice.which");
_Static_assert(offsetof(SDL_Event, adevice.iscapture) == 12, "SDL_Event.adevice.iscapture");

/* A triangle wave: phase is a full turn in 32 bits. */
typedef struct {
  uint32_t phase, step;
} tone;

/* What the callbacks share with the program, which changes it only under SDL's lock. */
typedef struct {
  tone low, high;
  int volume; /* of the high tone, 0 to 128 */
  int level;  /* the loudest sample of the last block, 0 to 32767 */
  int calls;
} voice;

static int levels[FRAMES];

static tone tone_at(uint32_t hz, uint32_t rate)
{
  return (tone){0, (uint32_t)(((uint64_t)hz << 32) / rate)};
}

/* The next sample, between -peak and peak. Not inlined: GCC would finish it in a vector register to make a float of it,
 * with SSHR (vector) and SCVTF (scalar, from a vector register), which the translator does not support. */
static __attribute__((noinline)) int tone_next(tone *t, int peak)
{
  const int v = (int)(t->phase >> 16) - 32768; /* -32768 to 32767 */
  t->phase += t->step;
  return ((v < 0 ? -v : v) - 16384) * peak / 16384;
}

static void louder(int *level, int s)
{
  if (s < 0)
    s = -s;
  if (s > *level)
    *level = s;
}

/* The first device's: the low tone, with the high one mixed over it. */
static void play_s16(void *userdata, Uint8 *stream, int len)
{
  static Sint16 over[4096];
  voice *v = userdata;
  Sint16 *out = (Sint16 *)stream;
  const int n = len / 2;
  int level = 0;
  for (int i = 0; i < n; i++) {
    out[i] = (Sint16)tone_next(&v->low, 9000);
    over[i] = (Sint16)tone_next(&v->high, 12000);
  }
  SDL_MixAudioFormat(stream, (const Uint8 *)over, AUDIO_S16SYS, (Uint32)len, v->volume);
  for (int i = 0; i < n; i++)
    louder(&level, out[i]);
  v->level = level;
  v->calls++;
}

/* The third's: the tone is mixed into silence. */
static void play_u8(void *userdata, Uint8 *stream, int len)
{
  static Uint8 over[4096];
  voice *v = userdata;
  int level = 0;
  for (int i = 0; i < len; i++) {
    const int s = tone_next(&v->low, 100);
    over[i] = (Uint8)(s + 128);
    stream[i] = 0x80;
    louder(&level, s * 256);
  }
  SDL_MixAudio(stream, over, (Uint32)len, v->volume);
  v->level = level * v->volume / 128;
  v->calls++;
}

/* Queues n frames of two tones, one a side, as floats; returns their level. */
static int queue_tones(SDL_AudioDeviceID dev, voice *v, int n)
{
  static float out[2 * 1024];
  int level = 0;
  for (int i = 0; i < n; i++) {
    const int l = tone_next(&v->low, 14000), r = tone_next(&v->high, 10000);
    out[2 * i] = (float)l / 32768.0f;
    out[2 * i + 1] = (float)r / 32768.0f;
    louder(&level, l);
  }
  if (SDL_QueueAudio(dev, out, (Uint32)n * 8) != 0)
    printf("SDL_QueueAudio failed\n");
  return level;
}

static void print_spec(const char *what, const SDL_AudioSpec *s)
{
  printf("%s: %d Hz, format 0x%x, %d channels, silence %d, %d samples, %u bytes\n", what, s->freq, (unsigned)s->format,
         s->channels, s->silence, s->samples, (unsigned)s->size);
}

static void print_facts(void)
{
  SDL_Event e;
  printf("before init: %d driver, the first \"%s\", current %s, %d devices\n", SDL_GetNumAudioDrivers(),
         SDL_GetAudioDriver(0), SDL_GetCurrentAudioDriver() ? "one" : "none", SDL_GetNumAudioDevices(0));
  if (SDL_Init(SDL_INIT_EVERYTHING) != 0)
    printf("SDL_Init failed\n");
  printf("running 0x%x, driver \"%s\", %d device, \"%s\", %d to record from\n", (unsigned)SDL_WasInit(0),
         SDL_GetCurrentAudioDriver(), SDL_GetNumAudioDevices(0), SDL_GetAudioDeviceName(0, 0), SDL_GetNumAudioDevices(1));
  while (SDL_PollEvent(&e))
    if (e.type == SDL_AUDIODEVICEADDED)
      printf("audio device added: which %u, iscapture %d\n", (unsigned)e.adevice.which, e.adevice.iscapture);
}

static void fill(SDL_Renderer *ren, int x, int y, int w, int h, Uint8 r, Uint8 g, Uint8 b)
{
  const SDL_Rect rect = {x, y, w, h};
  SDL_SetRenderDrawColor(ren, r, g, b, 255);
  SDL_RenderFillRect(ren, &rect);
}

/* The level now as a bar at the top, and below it the levels of the frames so far, a colour for each part. */
static void draw(SDL_Renderer *ren, int frame)
{
  static const Uint8 color[3][3] = {{90, 200, 255}, {120, 230, 110}, {255, 180, 80}};
  SDL_SetRenderDrawColor(ren, 14, 14, 24, 255);
  SDL_RenderClear(ren);
  fill(ren, 40, 40, 1200, 60, 40, 40, 60);
  fill(ren, 40, 40, levels[frame] * 1200 / 32768, 60, 240, 240, 250);
  for (int i = 0; i <= frame; i++) {
    const Uint8 *c = color[i / PART];
    const int h = 4 + levels[i] * 500 / 32768;
    fill(ren, 40 + i * 10, 680 - h, 8, h, c[0], c[1], c[2]);
  }
  SDL_RenderPresent(ren);
}

static int quit_asked(void)
{
  SDL_Event e;
  int quit = 0;
  while (SDL_PollEvent(&e))
    quit |= e.type == SDL_QUIT;
  return quit;
}

/* Frames 0 to 39: a callback. */
static int part_callback(SDL_Renderer *ren)
{
  voice v = {tone_at(220, 44100), tone_at(554, 44100), 0, 0, 0};
  SDL_AudioSpec want = {0}, got;
  want.freq = 44100;
  want.format = AUDIO_S16SYS;
  want.channels = 1;
  want.samples = 1024;
  want.callback = play_s16;
  want.userdata = &v;
  const SDL_AudioDeviceID dev = SDL_OpenAudioDevice(NULL, 0, &want, &got, 0);
  printf("device %u, a second %u, status %d\n", (unsigned)dev, (unsigned)SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0),
         SDL_GetAudioDeviceStatus(dev));
  print_spec("callback", &got);
  SDL_PauseAudioDevice(dev, 0);
  int quit = 0;
  for (int f = 0; f < PART && !quit; f++) {
    quit = quit_asked();
    if (f == 14 || f == 20)
      SDL_PauseAudioDevice(dev, f == 14);
    SDL_LockAudioDevice(dev);
    v.volume = f * 4;
    levels[f] = SDL_GetAudioDeviceStatus(dev) == SDL_AUDIO_PLAYING ? v.level : 0;
    if (f % 13 == 1)
      printf("frame %d: status %d, %d callbacks, level %d\n", f, SDL_GetAudioDeviceStatus(dev), v.calls, v.level);
    SDL_UnlockAudioDevice(dev);
    draw(ren, f);
  }
  SDL_CloseAudioDevice(dev);
  printf("closed: status %d, %d callbacks\n", SDL_GetAudioDeviceStatus(dev), v.calls);
  return quit;
}

/* Frames 40 to 79: a queue, kept over 100 ms long. */
static int part_queue(SDL_Renderer *ren)
{
  voice v = {tone_at(330, 48000), tone_at(415, 48000), 0, 0, 0};
  SDL_AudioSpec want = {0}, got;
  want.freq = 48000;
  want.format = AUDIO_F32SYS;
  want.channels = 2;
  want.samples = 1024;
  const SDL_AudioDeviceID dev = SDL_OpenAudioDevice(SDL_GetAudioDeviceName(0, 0), 0, &want, &got, 0);
  print_spec("queue", &got);
  queue_tones(dev, &v, 1000);
  printf("queued %u", (unsigned)SDL_GetQueuedAudioSize(dev));
  SDL_ClearQueuedAudio(dev);
  printf(", cleared %u\n", (unsigned)SDL_GetQueuedAudioSize(dev));
  SDL_PauseAudioDevice(dev, 0);
  int quit = 0;
  for (int f = 0; f < PART && !quit; f++) {
    quit = quit_asked();
    int level = 0;
    while (f < 34 && SDL_GetQueuedAudioSize(dev) < 4800 * 8)
      level = queue_tones(dev, &v, 800);
    levels[PART + f] = level;
    if (f % 13 == 1)
      printf("frame %d: status %d, queued %u\n", PART + f, SDL_GetAudioDeviceStatus(dev),
             (unsigned)SDL_GetQueuedAudioSize(dev));
    draw(ren, PART + f);
  }
  while (!quit && SDL_GetQueuedAudioSize(dev) > 0)
    SDL_Delay(1);
  SDL_CloseAudioDevice(dev);
  return quit;
}

/* Frames 80 to 119: the older calls. */
static void part_open_audio(SDL_Renderer *ren)
{
  voice v = {tone_at(440, 22050), {0, 0}, 128, 0, 0};
  SDL_AudioSpec want = {0};
  want.freq = 22050;
  want.format = AUDIO_U8;
  want.channels = 1;
  want.samples = 512;
  want.callback = play_u8;
  want.userdata = &v;
  const int first = SDL_OpenAudio(&want, NULL), second = SDL_OpenAudio(&want, NULL);
  printf("SDL_OpenAudio %d, again %d, status %d\n", first, second, SDL_GetAudioStatus());
  print_spec("SDL_OpenAudio", &want);
  SDL_PauseAudio(0);
  int quit = 0;
  for (int f = 0; f < PART && !quit; f++) {
    quit = quit_asked();
    if (f % 10 == 5)
      SDL_PauseAudio(f % 20 == 5);
    SDL_LockAudio();
    v.volume = 128 - f * 3;
    levels[2 * PART + f] = SDL_GetAudioStatus() == SDL_AUDIO_PLAYING ? v.level : 0;
    if (f % 13 == 1)
      printf("frame %d: status %d, %d callbacks, level %d\n", 2 * PART + f, SDL_GetAudioStatus(), v.calls, v.level);
    SDL_UnlockAudio();
    draw(ren, 2 * PART + f);
  }
  SDL_CloseAudio();
  printf("closed: status %d, %d callbacks\n", SDL_GetAudioStatus(), v.calls);
}

int main(int argc, char **argv)
{
  (void)argc;
  (void)argv;
  print_facts();
  SDL_Window *win = SDL_CreateWindow("sdlaudio", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, W, H, 0);
  if (!win)
    return 1;
  SDL_Renderer *ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
  if (!ren)
    return 1;
  if (!part_callback(ren) && !part_queue(ren))
    part_open_audio(ren);
  SDL_DestroyRenderer(ren);
  SDL_DestroyWindow(win);
  SDL_Quit();
  printf("after SDL_Quit: running 0x%x\n", (unsigned)SDL_WasInit(0));
  return 0;
}
