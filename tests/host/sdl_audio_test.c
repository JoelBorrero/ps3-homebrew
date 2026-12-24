/* Host test for ticket 038's SDL2 audio wrappers (translator/runtime/sdl.c). No SDL is involved. As in
 * sdl_input_test.c, the wrappers run inside a hand-made guest program started through rt_start; a second guest function
 * is its audio callback. The sound device comes from this file's hooks: it keeps every frame it is given, and wants
 * either the number a check sets or what the runtime's simulated device wants (rt_sdl_sim_audio). The clock is the
 * runtime's virtual one. Every expected value was worked out by hand from the rules in docs/translator.md, "SDL2 audio
 * (038)"; the comments give the working. The calls that must stop (exit 3) run in a child process, and what they write to
 * stderr is checked too. tests/big-endian/sdl_audio_test.c runs the same file on a big-endian CPU. Prints what it
 * checks; exits 0 only when every check passes.
 *
 * At 48,000 Hz the converter's first frame is silence and frame n + 1 is input frame n; and it reads one input frame
 * ahead, so the frames written plus one is the number of input frames used. */
#define _POSIX_C_SOURCE 200809L
#define RT_NX_HOST_HOOKS
#define RT_NX_HOST_FRAMEBUFFER
#define RT_SDL_HOST_AUDIO
#include "../../translator/runtime/runtime.c"

#include <stddef.h>
#include <sys/wait.h>

#define MAIN_ADDR UINT64_C(0x10000)
#define CALLBACK (MAIN_ADDR + 0x100)
#define EV (MAIN_ADDR + 0x200)   /* an SDL_Event */
#define SPEC (MAIN_ADDR + 0x300) /* the desired SDL_AudioSpec */
#define GOT (MAIN_ADDR + 0x340)  /* the obtained one */
#define TEXT (MAIN_ADDR + 0x380)
#define DST (MAIN_ADDR + 0x400)
#define SRC (MAIN_ADDR + 0x480)
#define DATA (MAIN_ADDR + 0x1000) /* what is queued */
#define DATA_SIZE 0x4000
#define USERDATA UINT64_C(0x1122334455667788)
#define GARBAGE UINT64_C(0xdeadbeef00000000) /* upper register bits the caller leaves undefined */
#define MS UINT64_C(1000000)                 /* ns */

#define TIMER 0x1u
#define AUDIO 0x10u
#define VIDEO 0x20u
#define JOYSTICK 0x200u
#define HAPTIC 0x1000u
#define CONTROLLER 0x2000u
#define EVENTS 0x4000u
#define SENSOR 0x8000u
#define EVERYTHING 0xf231u /* the eight above */

#define U8 0x0008u
#define S8 0x8008u
#define U16 0x0010u
#define S16 0x8010u
#define S32 0x8020u
#define F32 0x8120u
#define BIG 0x1000u

static int failures;

static void expect(int ok, const char *what)
{
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok)
    failures++;
}

/* ---- The hooks */

#define KEPT 200000
static int16_t out[KEPT][2]; /* the frames written since fresh() */
static uint32_t nout;
static uint32_t want;        /* what the device wants at each ask */
static int simulated;        /* or: what the simulated device wants */
static rt_sdl_sim_audio sim;
static int silent_host;      /* no sound: an open fails */
static int asks, opens, closes, bad_writes;
static uint32_t owed;        /* asked for and not written yet */
static uint32_t audio_at_close, video_at_close, joystick_at_close; /* the counts then */

int rt_sdl_host_audio_open(void)
{
  if (silent_host)
    return 0;
  opens++;
  if (simulated)
    rt_sdl_sim_audio_open(&sim, rt_sdl_host_ns());
  return 1;
}

uint32_t rt_sdl_host_audio_wanted(void)
{
  asks++;
  bad_writes += owed != 0;
  owed = simulated ? rt_sdl_sim_audio_wanted(&sim, rt_sdl_host_ns()) : want;
  return owed;
}

void rt_sdl_host_audio_write(const int16_t *lr, uint32_t frames)
{
  bad_writes += frames < 1 || frames > 256 || frames > owed;
  owed -= frames;
  sim.held += frames;
  for (uint32_t i = 0; i < frames && nout < KEPT; i++, nout++) {
    out[nout][0] = lr[2 * i];
    out[nout][1] = lr[2 * i + 1];
  }
}

void rt_sdl_host_audio_close(void)
{
  closes++;
  bad_writes += owed != 0;
  audio_at_close = sdl_counts[SDL_SUB_AUDIO];
  video_at_close = sdl_counts[SDL_SUB_VIDEO];
  joystick_at_close = sdl_counts[SDL_SUB_JOYSTICK];
}

int rt_nx_host_running(void)
{
  return 1;
}

uint64_t rt_nx_host_buttons(void)
{
  return 0;
}

void rt_nx_host_present(void)
{
}

void rt_nx_host_exit(void)
{
}

void rt_nx_host_framebuffer(const uint8_t *rgba, uint32_t stride)
{
  (void)rgba;
  (void)stride;
}

/* ---- Short names for the calls. ints and Uint32s go with garbage above their type's bits. */

typedef void wrapper(guest_cpu *, uint64_t);

static uint64_t call5(guest_cpu *cpu, wrapper *fn, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4)
{
  cpu->x[0] = a0;
  cpu->x[1] = a1;
  cpu->x[2] = a2;
  cpu->x[3] = a3;
  cpu->x[4] = a4;
  fn(cpu, MAIN_ADDR);
  return cpu->x[0];
}

static uint64_t call(guest_cpu *cpu, wrapper *fn, uint64_t a0, uint64_t a1)
{
  return call5(cpu, fn, a0, a1, 0, 0, 0);
}

static uint64_t arg(int64_t v)
{
  return GARBAGE | (uint32_t)v;
}

static int32_t result(uint64_t x)
{
  return (int32_t)(uint32_t)x;
}

static void init(guest_cpu *cpu, uint32_t flags) { call(cpu, rt_sdl_SDL_Init, arg(flags), 0); }
static void quit_sub(guest_cpu *cpu, uint32_t flags) { call(cpu, rt_sdl_SDL_QuitSubSystem, arg(flags), 0); }
static void quit(guest_cpu *cpu) { call(cpu, rt_sdl_SDL_Quit, 0, 0); }
static uint32_t was(guest_cpu *cpu) { return (uint32_t)call(cpu, rt_sdl_SDL_WasInit, 0, 0); }
static int poll(guest_cpu *cpu) { return result(call(cpu, rt_sdl_SDL_PollEvent, EV, 0)); }
static int open_device(guest_cpu *cpu, uint64_t name, int iscapture, uint64_t obtained, int allowed)
{
  return result(call5(cpu, rt_sdl_SDL_OpenAudioDevice, name, arg(iscapture), SPEC, obtained, arg(allowed)));
}
static int open_audio(guest_cpu *cpu, uint64_t obtained)
{
  return result(call(cpu, rt_sdl_SDL_OpenAudio, SPEC, obtained));
}
static void close_device(guest_cpu *cpu, int id) { call(cpu, rt_sdl_SDL_CloseAudioDevice, arg(id), 0); }
static void pause_device(guest_cpu *cpu, int id, int on)
{
  call(cpu, rt_sdl_SDL_PauseAudioDevice, arg(id), arg(on));
}
static void lock(guest_cpu *cpu, int id) { call(cpu, rt_sdl_SDL_LockAudioDevice, arg(id), 0); }
static void unlock(guest_cpu *cpu, int id) { call(cpu, rt_sdl_SDL_UnlockAudioDevice, arg(id), 0); }
static int status(guest_cpu *cpu, int id)
{
  return result(call(cpu, rt_sdl_SDL_GetAudioDeviceStatus, arg(id), 0));
}
static uint32_t queued(guest_cpu *cpu, int id)
{
  return (uint32_t)call(cpu, rt_sdl_SDL_GetQueuedAudioSize, arg(id), 0);
}
static int queue(guest_cpu *cpu, int id, uint64_t data, uint32_t len)
{
  return result(call5(cpu, rt_sdl_SDL_QueueAudio, arg(id), data, arg(len), 0, 0));
}

/* One service at which the device wants n frames; the check then looks at out from the returned frame on. */
static uint32_t serve(guest_cpu *cpu, uint32_t n)
{
  const uint32_t from = nout, before = want;
  want = n;
  status(cpu, 2);
  want = before;
  return from;
}

/* Whether the n frames of out from `from` on have these left sides. */
static int left_is(uint32_t from, const int16_t *v, uint32_t n)
{
  for (uint32_t i = 0; i < n; i++)
    if (from + i >= nout || out[from + i][0] != v[i]) {
      printf("     frame %u is %d, not %d\n", (unsigned)i, out[from + i][0], v[i]);
      return 0;
    }
  return 1;
}

static int zeros_from(uint32_t from)
{
  for (uint32_t i = from; i < nout; i++)
    if (out[i][0] || out[i][1])
      return 0;
  return 1;
}

/* ---- The desired spec. Its silence, padding and size start as garbage. */

static void put_spec(int32_t freq, uint32_t format, int channels, uint32_t samples, uint64_t callback)
{
  g_st32(SPEC, (uint32_t)freq, 0);
  g_st16(SPEC + 4, format, 0);
  g_st8(SPEC + 6, (uint32_t)channels, 0);
  g_st8(SPEC + 7, 0x11, 0);
  g_st16(SPEC + 8, samples, 0);
  g_st16(SPEC + 10, 0x3322, 0);
  g_st32(SPEC + 12, 0x77665544, 0);
  g_st64(SPEC + 16, callback, 0);
  g_st64(SPEC + 24, USERDATA, 0);
  memset(rt_ptr(GOT, 32), 0xee, 32);
}

/* Whether the spec at addr is exactly this one, with put_spec's padding and a callback. */
static int spec_is(uint64_t addr, int32_t freq, uint32_t format, int channels, int silence, uint32_t samples,
                   uint32_t size, uint64_t callback)
{
  const int ok = (int32_t)(uint32_t)g_ld32(addr, 0) == freq && g_ld16(addr + 4, 0) == format &&
                 g_ld8(addr + 6, 0) == (uint32_t)channels && g_ld8(addr + 7, 0) == (uint32_t)silence &&
                 g_ld16(addr + 8, 0) == samples && g_ld16(addr + 10, 0) == 0x3322 && g_ld32(addr + 12, 0) == size &&
                 g_ld64(addr + 16, 0) == callback && g_ld64(addr + 24, 0) == USERDATA;
  if (!ok)
    printf("     freq %ld format 0x%x channels %u silence 0x%x samples %u size %lu\n",
           (long)(int32_t)(uint32_t)g_ld32(addr, 0), (unsigned)g_ld16(addr + 4, 0), (unsigned)g_ld8(addr + 6, 0),
           (unsigned)g_ld8(addr + 7, 0), (unsigned)g_ld16(addr + 8, 0), (unsigned long)g_ld32(addr + 12, 0));
  return ok;
}

static int untouched(uint64_t addr)
{
  const unsigned char *p = rt_ptr(addr, 32);
  for (int i = 0; i < 32; i++)
    if (p[i] != 0xee)
      return 0;
  return 1;
}

/* ---- The callback */

enum { WRITES_NOTHING, COUNTS, WRITES_RAW, CALLS, CLOSES_WRONG, CLOSES, CLOSES_1, QUITS, QUITS_SUB, PUSHES, PAUSES };
static int mode;
static int calls;            /* how often it ran */
static uint64_t seen[5];     /* the last call's x0, x1, x2, sp and x30 */
static int not_silent;       /* a byte of the buffer that was not `silence` at its start */
static uint8_t silence;
static const uint8_t *raw;   /* WRITES_RAW: the bytes of the first block; later blocks stay silent */
static uint32_t raw_size;
static int asks_inside;      /* the asks made during it */

static void every_call(guest_cpu *cpu);

static void callback(guest_cpu *cpu)
{
  const uint64_t buf = cpu->x[1], ret = cpu->x[30];
  const uint32_t size = (uint32_t)cpu->x[2];
  const int before = asks;
  seen[0] = cpu->x[0];
  seen[1] = buf;
  seen[2] = cpu->x[2];
  seen[3] = cpu->sp;
  seen[4] = ret;
  calls++;
  unsigned char *p = rt_ptr(buf, size);
  for (uint32_t i = 0; i < size; i++)
    not_silent += p[i] != silence;
  if (mode == COUNTS) /* S16LSB stereo: 1000 * call + frame, and minus that */
    for (uint32_t i = 0; i < size / 4; i++) {
      g_st16(buf + 4 * i, (uint32_t)(1000 * calls + (int)i), 0);
      g_st16(buf + 4 * i + 2, (uint32_t)-(1000 * calls + (int)i), 0);
    }
  if (mode == WRITES_RAW && calls == 1)
    memcpy(p, raw, raw_size);
  if (mode == CALLS)
    every_call(cpu);
  if (mode == CLOSES_WRONG) {
    close_device(cpu, 1);
    close_device(cpu, 3);
    call(cpu, rt_sdl_SDL_CloseAudio, 0, 0);
  }
  if (mode == CLOSES)
    close_device(cpu, 2);
  if (mode == CLOSES_1)
    call(cpu, rt_sdl_SDL_CloseAudio, 0, 0);
  if (mode == QUITS)
    quit(cpu);
  if (mode == QUITS_SUB)
    quit_sub(cpu, AUDIO);
  if (mode == PUSHES) {
    memset(rt_ptr(SRC, 56), 0, 56);
    g_st32(SRC, 0x8000, 0);
    call(cpu, rt_sdl_SDL_PushEvent, SRC, 0);
  }
  if (mode == PAUSES)
    pause_device(cpu, 2, 1);
  asks_inside += asks - before;
  /* A function may leave these registers with anything in them, and this one also breaks those it may not. */
  memset(cpu, 0xa5, sizeof *cpu);
  cpu->pc = ret;
}

/* Everything as at the start: SDL quit, the clock at 0, a device that wants nothing. */
static void fresh(guest_cpu *cpu)
{
  want = 200; /* a close needs its zeros */
  quit(cpu);
  want = 0;
  simulated = silent_host = 0;
  memset(&sim, 0, sizeof sim);
  mode = COUNTS;
  silence = 0;
  nout = owed = 0;
  asks = opens = closes = bad_writes = calls = not_silent = asks_inside = 0;
  sdl_clock = 0;
}

/* Then AUDIO, and device 2 with a spec, playing. */
static void play(guest_cpu *cpu, int32_t freq, uint32_t format, int channels, uint32_t samples, uint64_t cb)
{
  fresh(cpu);
  init(cpu, AUDIO);
  put_spec(freq, format, channels, samples, cb);
  open_device(cpu, 0, 0, 0, 0);
  pause_device(cpu, 2, 0);
}

/* ---- Subsystems and devices */

/* Whether the event at EV is the added one: type 0x1100, which 0, iscapture 0, every other byte 0 but the timestamp. */
static int added_event(void)
{
  const unsigned char *e = rt_ptr(EV, 56);
  int ok = e[0] == 0 && e[1] == 0x11;
  for (int i = 2; i < 56; i++)
    ok &= (i >= 4 && i < 8) || e[i] == 0;
  return ok;
}

static void subsystems(guest_cpu *cpu)
{
  fresh(cpu);
  init(cpu, AUDIO);
  expect(result(cpu->x[0]) == 0 && was(cpu) == (AUDIO | EVENTS) && sdl_counts[SDL_SUB_AUDIO] == 1 &&
             sdl_counts[SDL_SUB_EVENTS] == 1,
         "AUDIO implies EVENTS and holds no count of its own");
  expect(poll(cpu) == 1 && added_event() && poll(cpu) == 0, "starting it queues one SDL_AUDIODEVICEADDED");
  init(cpu, AUDIO);
  expect(poll(cpu) == 0 && sdl_counts[SDL_SUB_AUDIO] == 2 && sdl_counts[SDL_SUB_EVENTS] == 2,
         "a second init: counts 2 and 2, and no event");
  quit_sub(cpu, AUDIO);
  expect(was(cpu) == (AUDIO | EVENTS), "one quit: it still runs");
  quit_sub(cpu, AUDIO);
  expect(was(cpu) == 0, "two quits: it ended, and EVENTS with it");

  init(cpu, EVENTS);
  call(cpu, rt_sdl_SDL_EventState, arg(0x1100), arg(0));
  init(cpu, AUDIO);
  expect(poll(cpu) == 0, "with its type disabled no added event is made");

  /* VIDEO: EVENTS 2. AUDIO: 3. */
  fresh(cpu);
  init(cpu, VIDEO);
  init(cpu, AUDIO);
  quit_sub(cpu, AUDIO);
  expect(was(cpu) == (VIDEO | EVENTS) && sdl_counts[SDL_SUB_EVENTS] == 2, "AUDIO ended under VIDEO: EVENTS counts 2");

  fresh(cpu);
  init(cpu, SENSOR);
  init(cpu, SENSOR);
  expect(was(cpu) == (SENSOR | EVENTS) && sdl_counts[SDL_SUB_SENSOR] == 2 && sdl_counts[SDL_SUB_EVENTS] == 1,
         "SENSOR twice: a count of 2, and one of EVENTS, which it holds but does not imply");
  quit_sub(cpu, SENSOR);
  expect(was(cpu) == (SENSOR | EVENTS) && sdl_counts[SDL_SUB_EVENTS] == 1, "one quit: both still run");
  quit_sub(cpu, SENSOR);
  expect(was(cpu) == 0, "two: both ended");
  init(cpu, HAPTIC);
  expect(was(cpu) == HAPTIC, "HAPTIC runs alone");
  quit_sub(cpu, HAPTIC);
  expect(was(cpu) == 0, "and ends");

  /* EVENTS: named once, and one each of VIDEO's, JOYSTICK's and SENSOR's own. */
  init(cpu, EVERYTHING);
  int order = poll(cpu) == 1 && added_event();
  for (uint32_t i = 0; i < 8; i++)
    order &= poll(cpu) == 1 && g_ld32(EV, 0) == 0x653 && g_ld32(EV + 8, 0) == i;
  expect(result(cpu->x[0]) == 1 && was(cpu) == EVERYTHING && sdl_counts[SDL_SUB_EVENTS] == 4,
         "SDL_INIT_EVERYTHING: all eight run, EVENTS with a count of 4");
  expect(order && poll(cpu) == 0, "the audio device is announced before the controllers");
  put_spec(48000, S16, 2, 4, CALLBACK);
  open_device(cpu, 0, 0, 0, 0);
  want = 200;
  quit(cpu);
  expect(was(cpu) == 0 && closes == 1 && audio_at_close == 0 && video_at_close == 1 && joystick_at_close == 0,
         "SDL_Quit ends all; the open device closes after JOYSTICK's end and before VIDEO's");

  fresh(cpu);
  init(cpu, AUDIO);
  init(cpu, AUDIO);
  open_device(cpu, 0, 0, 0, 0);
  quit_sub(cpu, AUDIO);
  const int kept = closes == 0 && status(cpu, 2) == 2;
  want = 200;
  quit_sub(cpu, AUDIO);
  expect(kept && closes == 1 && status(cpu, 2) == 0, "a device closes when AUDIO's count reaches 0, not before");
}

static int text_is(uint64_t addr, const char *text)
{
  return addr && !memcmp(rt_ptr(addr, strlen(text) + 1), text, strlen(text) + 1);
}

static void devices(guest_cpu *cpu)
{
  fresh(cpu);
  expect(result(call(cpu, rt_sdl_SDL_GetNumAudioDrivers, 0, 0)) == 1 &&
             text_is(call(cpu, rt_sdl_SDL_GetAudioDriver, GARBAGE, 0), "switch") &&
             call(cpu, rt_sdl_SDL_GetAudioDriver, arg(1), 0) == 0 &&
             call(cpu, rt_sdl_SDL_GetAudioDriver, arg(-1), 0) == 0,
         "one driver, \"switch\"; NULL for any index but 0");
  expect(call(cpu, rt_sdl_SDL_GetCurrentAudioDriver, 0, 0) == 0 &&
             result(call(cpu, rt_sdl_SDL_GetNumAudioDevices, GARBAGE, 0)) == -1 &&
             result(call(cpu, rt_sdl_SDL_GetNumAudioDevices, arg(1), 0)) == -1 &&
             call(cpu, rt_sdl_SDL_GetAudioDeviceName, GARBAGE, GARBAGE) == 0,
         "without AUDIO: no current driver, -1 devices, no name");
  init(cpu, AUDIO);
  expect(text_is(call(cpu, rt_sdl_SDL_GetCurrentAudioDriver, 0, 0), "switch") &&
             result(call(cpu, rt_sdl_SDL_GetNumAudioDevices, GARBAGE, 0)) == 1 &&
             result(call(cpu, rt_sdl_SDL_GetNumAudioDevices, arg(1), 0)) == 0 &&
             result(call(cpu, rt_sdl_SDL_GetNumAudioDevices, arg(-1), 0)) == 0,
         "with it: \"switch\", one output device and none to record from");
  expect(text_is(call(cpu, rt_sdl_SDL_GetAudioDeviceName, GARBAGE, GARBAGE), "System audio output device") &&
             call(cpu, rt_sdl_SDL_GetAudioDeviceName, arg(1), 0) == 0 &&
             call(cpu, rt_sdl_SDL_GetAudioDeviceName, 0, arg(1)) == 0 &&
             call(cpu, rt_sdl_SDL_GetAudioDeviceName, arg(-1), 0) == 0,
         "its name; NULL for any other index or a recording device");
}

/* ---- Opening */

static void defaults(guest_cpu *cpu)
{
  /* 22050 = 0x5622; 22 * 46 = 1012, so 1024 samples; 2 bytes * 2 * 1024 = 4096 = 0x1000. */
  static const unsigned char bytes[32] = {0x22, 0x56, 0,    0,    0x10, 0x80, 2,    0,    0, 4, 0x22, 0x33, 0, 0x10, 0, 0,
                                          0,    1,    1,    0,    0,    0,    0,    0,
                                          0x88, 0x77, 0x66, 0x55, 0x44, 0x33, 0x22, 0x11}; /* the callback is 0x10100 */
  fresh(cpu);
  init(cpu, AUDIO);
  put_spec(0, 0, 0, 0, CALLBACK);
  expect(open_device(cpu, 0, 0, GOT, 0) == 2 && !memcmp(rt_ptr(GOT, 32), bytes, 32),
         "a spec of zeros gives 22050 Hz, S16LSB, 2 channels, 1024 samples, as 32 little-endian bytes");
  expect(spec_is(SPEC, 0, 0, 0, 0x11, 0, 0x77665544, CALLBACK), "SDL_OpenAudioDevice writes nothing to desired");
  expect(status(cpu, 2) == 2 && calls == 0, "a device starts paused");

  /* freq / 1000 * 46: 4 -> 184, 8 -> 368, 44 -> 2024, 48 -> 2208, 192 -> 8832. */
  static const struct {
    int32_t freq;
    uint32_t samples;
  } table[] = {{4000, 256}, {8000, 512}, {44100, 2048}, {48000, 4096}, {192000, 16384}};
  int ok = 1;
  for (size_t i = 0; i < sizeof table / sizeof table[0]; i++) {
    fresh(cpu);
    init(cpu, AUDIO);
    put_spec(table[i].freq, U8, 1, 0, 0);
    ok &= open_device(cpu, 0, 0, GOT, 0) == 2 &&
          spec_is(GOT, table[i].freq, U8, 1, 0x80, table[i].samples, table[i].samples, 0);
  }
  expect(ok, "the default samples of 4000, 8000, 44100, 48000 and 192000 Hz: 256, 512, 2048, 4096, 16384");
}

/* Whether the runtime has a heap block at p for n bytes. */
static int heap_block_holds(uint64_t p, uint32_t n)
{
  C_HEAP_LOCK();
  const uint32_t word = c_head(p);
  C_HEAP_UNLOCK();
  return c_live(word, C_OWNED) && c_size(word) - 8 >= n;
}

static void obtained_specs(guest_cpu *cpu)
{
  /* F32 mono, 1000 samples: the device has S16LSB and 1024. */
  static const struct {
    int allowed;
    uint32_t format, samples, size;
  } table[] = {{0, F32, 1000, 4000}, {1 | 4, F32, 1000, 4000}, {2, S16, 1000, 2000}, {8, F32, 1024, 4096},
               {15, S16, 1024, 2048}};
  int ok = 1, inside = 1;
  for (size_t i = 0; i < sizeof table / sizeof table[0]; i++)
    for (int null = 0; null < 2; null++) {
      fresh(cpu);
      init(cpu, AUDIO);
      put_spec(48000, F32, 1, 1000, CALLBACK);
      ok &= open_device(cpu, 0, 0, null ? 0 : GOT, table[i].allowed) == 2;
      if (null)
        ok &= untouched(GOT);
      else
        ok &= spec_is(GOT, 48000, table[i].format, 1, 0, table[i].samples, table[i].size, CALLBACK);
      mode = WRITES_NOTHING;
      pause_device(cpu, 2, 0);
      serve(cpu, 1);
      inside &= seen[2] == table[i].size && heap_block_holds(seen[1], table[i].size);
    }
  expect(ok, "obtained shows S16LSB only with ALLOW_FORMAT (2) and 1024 samples only with ALLOW_SAMPLES (8)");
  expect(inside, "the callback's buffer has the size obtained says, or would say if it is NULL");

  fresh(cpu);
  init(cpu, AUDIO);
  put_spec(48000, U8, 1, 1000, CALLBACK);
  expect(open_device(cpu, 0, 0, GOT, 2) == 2 && spec_is(GOT, 48000, S16, 1, 0, 1000, 2000, CALLBACK),
         "U8 changed to S16LSB: silence is 0 again");
  static const uint32_t unsigned_formats[] = {U8, U16, U16 | BIG};
  ok = 1;
  for (int i = 0; i < 3; i++) {
    fresh(cpu);
    init(cpu, AUDIO);
    put_spec(48000, unsigned_formats[i], 2, 512, 0);
    ok &= open_device(cpu, 0, 0, GOT, 0) == 2 &&
          spec_is(GOT, 48000, unsigned_formats[i], 2, 0x80, 512, i ? 2048 : 1024, 0);
  }
  expect(ok, "silence is 0x80 for U8 and both U16s");

  fresh(cpu);
  put_spec(44100, F32, 1, 1000, CALLBACK);
  expect(open_audio(cpu, GOT) == 0 && spec_is(GOT, 44100, S16, 1, 0, 1024, 2048, CALLBACK) &&
             spec_is(SPEC, 44100, F32, 1, 0x11, 1000, 0x77665544, CALLBACK),
         "SDL_OpenAudio with obtained allows both changes, and leaves desired");
  expect(was(cpu) == (AUDIO | EVENTS) && sdl_counts[SDL_SUB_AUDIO] == 1 && sdl_counts[SDL_SUB_EVENTS] == 1,
         "it started AUDIO, with a count of 1");
  fresh(cpu);
  init(cpu, AUDIO);
  put_spec(0, U8, 1, 1000, CALLBACK);
  expect(open_audio(cpu, 0) == 0 && spec_is(SPEC, 0, U8, 1, 0x80, 1000, 1000, CALLBACK) &&
             sdl_counts[SDL_SUB_AUDIO] == 1,
         "without obtained only desired's silence and size are written, and nothing changes");
  fresh(cpu);
  init(cpu, AUDIO);
  put_spec(0, F32, 0, 1000, CALLBACK);
  expect(open_device(cpu, 0, 0, SPEC, 0) == 2 && spec_is(SPEC, 22050, F32, 2, 0, 1000, 8000, CALLBACK),
         "desired and obtained may be the same");
}

static void put_text(const char *text)
{
  memcpy(rt_ptr(TEXT, 32), text, strlen(text) + 1);
}

static void failed_opens(guest_cpu *cpu)
{
  fresh(cpu);
  put_spec(0, F32, 0, 1000, CALLBACK);
  expect(open_device(cpu, 0, 0, GOT, 15) == 0 && untouched(GOT), "SDL_OpenAudioDevice without AUDIO: 0");
  init(cpu, AUDIO);
  expect(open_device(cpu, 0, 1, GOT, 15) == 0 && open_device(cpu, 0, -1, GOT, 15) == 0 && untouched(GOT),
         "a recording device: 0, and obtained is not written");
  put_text("System audio output devicf");
  expect(open_device(cpu, TEXT, 0, GOT, 15) == 0 && spec_is(GOT, 22050, F32, 2, 0, 1000, 8000, CALLBACK),
         "another name: 0, and obtained is the copy with its defaults, silence and size, not the device's");
  put_text("System audio output");
  expect(open_device(cpu, TEXT, 0, GOT, 15) == 0, "the start of the name is another name");
  silent_host = 1;
  put_spec(0, F32, 0, 1000, CALLBACK);
  expect(open_device(cpu, 0, 0, GOT, 15) == 0 && spec_is(GOT, 22050, F32, 2, 0, 1000, 8000, CALLBACK) &&
             open_audio(cpu, 0) == -1 && spec_is(SPEC, 0, F32, 0, 0x11, 1000, 0x77665544, CALLBACK) && opens == 0,
         "no sound on the host: 0 and -1; a failed SDL_OpenAudio leaves desired");
  silent_host = 0;

  /* Over 8 channels: only freq and format get their defaults. */
  put_spec(0, 0, 9, 0, CALLBACK);
  expect(open_device(cpu, 0, 0, GOT, 0) == 0 && spec_is(GOT, 22050, S16, 9, 0x11, 0, 0x77665544, CALLBACK) &&
             open_audio(cpu, 0) == -1,
         "9 channels: 0 and -1; obtained has no default samples, silence or size");

  put_text("System audio output device");
  put_spec(48000, S16, 2, 4, CALLBACK);
  expect(open_device(cpu, TEXT, 0, GOT, 0) == 2 && opens == 1, "the device's own name opens device 2");
  put_spec(0, F32, 0, 1000, CALLBACK);
  expect(open_device(cpu, 0, 0, GOT, 15) == 0 && spec_is(GOT, 22050, F32, 2, 0, 1000, 8000, CALLBACK),
         "a second device: 0, with obtained written");
  put_spec(0, F32, 0, 1000, CALLBACK);
  expect(open_audio(cpu, GOT) == -1 && spec_is(GOT, 22050, F32, 2, 0, 1000, 8000, CALLBACK) && opens == 1,
         "SDL_OpenAudio with device 2 open: -1, with obtained written");
  want = 200;
  close_device(cpu, 2);
  want = 0;
  expect(open_audio(cpu, 0) == 0 && status(cpu, 1) == 2, "after a close SDL_OpenAudio opens device 1");
  put_spec(0, F32, 0, 1000, CALLBACK);
  expect(open_audio(cpu, GOT) == -1 && untouched(GOT), "again: -1, and obtained is not written");
  expect(open_device(cpu, 0, 0, GOT, 0) == 0 && !untouched(GOT), "SDL_OpenAudioDevice with device 1 open: 0");
}

/* ---- The callback */

static void callbacks(guest_cpu *cpu)
{
  play(cpu, 48000, S16, 2, 4, CALLBACK);
  cpu->sp -= 32;
  serve(cpu, 0);
  expect(calls == 0 && asks == 1, "a device that wants nothing: no callback");
  serve(cpu, 1);
  expect(calls == 1 && seen[0] == USERDATA && seen[1] == sdl_audio.buf && seen[2] == 16 && seen[3] == cpu->sp &&
             seen[4] == RT_RET_NESTED,
         "its arguments: userdata, the buffer, 4 * 2 * 2 bytes; on the caller's stack");
  cpu->sp += 32;

  /* Frames written + 1 = input frames, 4 a call: 3 -> 1 call, 4 -> 2, 7 -> 2, 8 -> 3, 600 -> 151. */
  static const uint32_t totals[] = {3, 4, 7, 8, 600};
  static const int want_calls[] = {1, 2, 2, 3, 151};
  play(cpu, 48000, S16, 2, 4, CALLBACK);
  int ok = 1;
  for (int i = 0; i < 5; i++) {
    serve(cpu, totals[i] - nout);
    ok &= calls == want_calls[i];
  }
  expect(ok, "blocks of 4: 3, 4, 7, 8 and 600 frames written in all take 1, 2, 2, 3 and 151 callbacks");
  static const int16_t first[] = {0, 1000, 1001, 1002, 1003, 2000, 2001, 2002, 2003, 3000};
  ok = left_is(0, first, 10);
  for (uint32_t i = 1; i <= 128; i++) /* to the 32nd call: 33000 does not fit 16 bits */
    ok &= out[i][0] == 1000 * (int)((i - 1) / 4 + 1) + (int)((i - 1) % 4) && out[i][1] == -out[i][0];
  expect(ok && bad_writes == 0, "a frame of silence, then its frames in order; at most 256 in a write");
  expect(not_silent == 0, "the buffer holds silence at every call");
  play(cpu, 48000, U8, 1, 4, CALLBACK);
  silence = 0x80;
  mode = WRITES_RAW;
  raw = (const uint8_t *)"\1\2\3\4";
  raw_size = 4;
  serve(cpu, 9);
  expect(calls == 3 && not_silent == 0, "0x80 for U8, also after a call that wrote something else");

  play(cpu, 48000, S16, 2, 4, CALLBACK);
  static guest_cpu before;
  unsigned char *c = (unsigned char *)cpu;
  const uint64_t sp = cpu->sp, pc = cpu->pc;
  for (size_t i = 0; i < offsetof(guest_cpu, tpidr); i++)
    c[i] = (unsigned char)(i * 7 + 1);
  cpu->sp = sp;
  memcpy(&before, cpu, sizeof before);
  want = 9;
  rt_sdl_SDL_PumpEvents(cpu, MAIN_ADDR);
  want = 0;
  expect(calls == 3 && !memcmp(&before, cpu, sizeof before), "every guest register is as it was afterwards");
  cpu->pc = pc;

  play(cpu, 48000, S16, 2, 4, 0);
  calls = 0;
  serve(cpu, 100);
  expect(calls == 0 && zeros_from(0) && nout == 100, "without a callback nothing is called: an empty queue is silent");
}

/* ---- Service points */

static uint64_t renderer;

static int serves(guest_cpu *cpu, wrapper *fn, uint64_t a0, uint64_t a1)
{
  const int before = asks;
  call(cpu, fn, a0, a1);
  return asks - before;
}

/* The asks of every service point, one digit each: three pumps, the present, four clock reads and states. */
static uint32_t served(guest_cpu *cpu)
{
  uint32_t n = 0;
  n = n * 10 + (uint32_t)serves(cpu, rt_sdl_SDL_RenderPresent, renderer, 0);
  n = n * 10 + (uint32_t)serves(cpu, rt_sdl_SDL_PumpEvents, 0, 0);
  while (poll(cpu)) {
  }
  n = n * 10 + (uint32_t)serves(cpu, rt_sdl_SDL_PollEvent, EV, 0);
  n = n * 10 + (uint32_t)serves(cpu, rt_sdl_SDL_GetTicks, 0, 0);
  n = n * 10 + (uint32_t)serves(cpu, rt_sdl_SDL_GetTicks64, 0, 0);
  n = n * 10 + (uint32_t)serves(cpu, rt_sdl_SDL_GetPerformanceCounter, 0, 0);
  n = n * 10 + (uint32_t)serves(cpu, rt_sdl_SDL_GetQueuedAudioSize, 2, 0);
  n = n * 10 + (uint32_t)serves(cpu, rt_sdl_SDL_GetAudioStatus, 0, 0);
  n = n * 10 + (uint32_t)serves(cpu, rt_sdl_SDL_GetAudioDeviceStatus, 2, 0);
  return n;
}

static int delays(guest_cpu *cpu)
{
  return serves(cpu, rt_sdl_SDL_Delay, GARBAGE, 0) * 100 + serves(cpu, rt_sdl_SDL_Delay, arg(5), 0) * 10 +
         serves(cpu, rt_sdl_SDL_Delay, arg(25), 0);
}

static uint32_t served_inside;
static int delays_inside;

static void every_call(guest_cpu *cpu)
{
  served_inside = served(cpu);
  delays_inside = delays(cpu);
  lock(cpu, 2);
  unlock(cpu, 2);
}

static void service_points(guest_cpu *cpu)
{
  fresh(cpu);
  init(cpu, VIDEO | AUDIO);
  cpu->x[3] = 1280;
  cpu->x[4] = 720;
  rt_sdl_SDL_CreateWindow(cpu, MAIN_ADDR);
  renderer = call5(cpu, rt_sdl_SDL_CreateRenderer, cpu->x[0], arg(-1), 0, 0, 0);

  /* No device: the clock moves by the calls' own reads (1 us each) and lengths alone. */
  while (poll(cpu)) {
  }
  call(cpu, rt_sdl_SDL_GetTicks, 0, 0);
  uint64_t t = sdl_clock;
  call(cpu, rt_sdl_SDL_PumpEvents, 0, 0);
  int ok = sdl_clock == t;
  call(cpu, rt_sdl_SDL_GetTicks, 0, 0);
  ok &= sdl_clock == t + 1000;
  call(cpu, rt_sdl_SDL_GetTicks64, 0, 0);
  ok &= sdl_clock == t + 2000;
  call(cpu, rt_sdl_SDL_GetPerformanceCounter, 0, 0);
  ok &= sdl_clock == t + 3000;
  queued(cpu, 2);
  status(cpu, 2);
  call(cpu, rt_sdl_SDL_GetAudioStatus, 0, 0);
  unlock(cpu, 2);
  ok &= sdl_clock == t + 3000;
  call(cpu, rt_sdl_SDL_Delay, arg(25), 0);
  ok &= sdl_clock == t + 3000 + 25 * MS;
  call(cpu, rt_sdl_SDL_RenderPresent, renderer, 0);
  ok &= sdl_clock == t + 3000 + 25 * MS + 16666667;
  expect(ok && served(cpu) == 0 && delays(cpu) == 0 && asks == 0,
         "no open device: nothing asks the host, and the virtual clock moves as before");

  put_spec(48000, S16, 2, 4, CALLBACK);
  open_device(cpu, 0, 0, 0, 0);
  expect(served(cpu) == 111111111, "with one, paused too, each of these serves once: SDL_RenderPresent, two pumps, the "
                                   "ticks, the counter, the queued size and both statuses");
  expect(delays(cpu) == 113, "SDL_Delay of 0, 5 and 25 ms: 1, 1 and 3 services");
  lock(cpu, 2);
  lock(cpu, 2);
  unlock(cpu, 2);
  expect(served(cpu) == 0 && delays(cpu) == 0, "none while the device is locked");
  expect(serves(cpu, rt_sdl_SDL_UnlockAudioDevice, 2, 0) == 1 && serves(cpu, rt_sdl_SDL_UnlockAudioDevice, 2, 0) == 0,
         "the unlock that ends the lock serves; one too many does nothing");
  lock(cpu, 2);
  expect(served(cpu) == 0, "and does not count against the next lock");
  unlock(cpu, 2);

  pause_device(cpu, 2, 0);
  mode = CALLS;
  served_inside = 1;
  serve(cpu, 1);
  expect(calls == 1 && served_inside == 0 && delays_inside == 0 && asks_inside == 0, "none inside a callback");
  mode = COUNTS;
  serve(cpu, 4);
  expect(calls == 2, "a callback's own lock and unlock do nothing");

  /* A wait that only the callback ends. */
  while (poll(cpu)) {
  }
  mode = PUSHES;
  want = 4;
  const int got = result(call(cpu, rt_sdl_SDL_WaitEvent, EV, 0));
  want = 0;
  expect(got == 1 && g_ld32(EV, 0) == 0x8000, "SDL_WaitEvent serves at its pumps: a callback's event ends it");
  call(cpu, rt_sdl_SDL_FlushEvent, arg(0x8000), 0);
}

/* ---- Formats. At 48000 Hz the frames out are the samples in, after one of silence. */

typedef struct {
  uint32_t bits;
  int16_t s;
} sample;

/* Plays n samples of a format in both channel counts; whether they come out as they should. The second channel holds
 * them backwards. */
static int format_is(guest_cpu *cpu, uint32_t format, const sample *v, uint32_t n)
{
  static uint8_t bytes[256];
  const uint32_t width = (format & 0xff) / 8;
  int ok = 1;
  for (uint32_t channels = 1; channels <= 2; channels++) {
    for (uint32_t i = 0; i < n * channels; i++) {
      const uint32_t bits = channels == 1 ? v[i].bits : i % 2 ? v[n - 1 - i / 2].bits : v[i / 2].bits;
      for (uint32_t k = 0; k < width; k++)
        bytes[i * width + k] = (uint8_t)(bits >> 8 * (format & BIG ? width - 1 - k : k));
    }
    play(cpu, 48000, format, (int)channels, n, CALLBACK);
    mode = WRITES_RAW;
    raw = bytes;
    raw_size = n * channels * width;
    serve(cpu, n + 1);
    for (uint32_t i = 0; i < n; i++)
      if (out[i + 1][0] != v[i].s || out[i + 1][1] != (channels == 1 ? v[i].s : v[n - 1 - i].s)) {
        printf("     format 0x%x, sample 0x%lx: %d and %d\n", (unsigned)format, (unsigned long)v[i].bits,
               out[i + 1][0], out[i + 1][1]);
        ok = 0;
      }
  }
  return ok;
}

static void formats(guest_cpu *cpu)
{
  /* v * 32767 / 128: -128 -> -32767; 127 -> 4161409 / 128 = 32511.0; 1 -> 255.99. */
  static const sample u8[] = {{0, -32767}, {1, -32511}, {127, -255}, {128, 0}, {129, 255}, {255, 32511}};
  static const sample s8[] = {{0x80, -32767}, {0x81, -32511}, {0xff, -255}, {0, 0}, {1, 255}, {0x7f, 32511}};
  expect(format_is(cpu, U8, u8, 6) && format_is(cpu, S8, s8, 6), "U8 and S8, mono and stereo");
  /* v * 32767 / 32768: 32767 -> 32766.0; 1 -> 0.99; 256 -> 255.99. */
  static const sample u16[] = {{0, -32767}, {32767, 0}, {32768, 0}, {32769, 0}, {0x8100, 255}, {65535, 32766}};
  expect(format_is(cpu, U16, u16, 6) && format_is(cpu, U16 | BIG, u16, 6), "U16, both byte orders");
  static const sample s16[] = {{0x8000, -32768}, {0xff00, -256}, {0, 0}, {0x1234, 0x1234}, {0x7fff, 32767}};
  expect(format_is(cpu, S16, s16, 5) && format_is(cpu, S16 | BIG, s16, 5), "S16, both: itself, -32768 included");
  /* The factor is 2^-23 * (1 + 2^-23) as a float. (2^23 - 1) times it is 1 - 2^-46, rounded to 1. 2^22 times it is
   * 0.5 * (1 + 2^-23), times 32767 is 16383.502. -1 >> 8 is -1. */
  static const sample s32[] = {{0x80000000u, -32767}, {0xc0000000u, -16383}, {0xffffffffu, 0},
                               {0, 0},                {0x40000000, 16383},   {0x7fffffff, 32767}};
  expect(format_is(cpu, S32, s32, 6) && format_is(cpu, S32 | BIG, s32, 6), "S32, both");
  /* -inf, -2, -1, -0.5 (-16383.5), 0, 0.5, 1, 2, inf; then NaNs of both signs. */
  static const sample f32[] = {{0xff800000u, -32767}, {0xc0000000u, -32767}, {0xbf800000u, -32767},
                               {0xbf000000u, -16383}, {0, 0},                {0x3f000000, 16383},
                               {0x3f800000, 32767},   {0x40000000, 32767},   {0x7f800000, 32767},
                               {0x7fc00000, 0},       {0xffc00000u, 0},      {0x7f800001, 0}};
  expect(format_is(cpu, F32, f32, 12) && format_is(cpu, F32 | BIG, f32, 12), "F32, both: limited to -1..1, a NaN is 0");
}

/* ---- Rates */

static int rate_is(guest_cpu *cpu, int32_t freq, const int16_t *left, const int16_t *right, uint32_t n)
{
  static const int16_t in[8][2] = {{4800, 7}, {9600, -7}, {0, 3}, {-4800, 0}, {480, 0}, {-480, 0}, {0, 0}, {0, 0}};
  static uint8_t bytes[32];
  for (int i = 0; i < 16; i++) {
    bytes[2 * i] = (uint8_t)(uint16_t)in[i / 2][i % 2];
    bytes[2 * i + 1] = (uint8_t)((uint16_t)in[i / 2][i % 2] >> 8);
  }
  play(cpu, freq, S16, 2, 8, CALLBACK);
  mode = WRITES_RAW;
  raw = bytes;
  raw_size = sizeof bytes;
  for (uint32_t i = 0; i < n; i++) /* one frame an ask: the converter keeps its place */
    serve(cpu, 1);
  int ok = left_is(0, left, n);
  for (uint32_t i = 0; i < n; i++)
    if (right && out[i][1] != right[i]) {
      printf("     frame %u right is %d, not %d\n", (unsigned)i, out[i][1], right[i]);
      ok = 0;
    }
  return ok;
}

static void rates(guest_cpu *cpu)
{
  /* Left in: 4800, 9600, 0, -4800, 480, -480; right in: 7, -7, 3, 0, 0, 0. */
  /* r: 0, 44100, 40200, 36300, 32400, 28500, 24600. Left: 4800 * 44100/48000 = 4410; 4800 + 4800 * .8375 = 8820;
   * 9600 - 9600 * .75625 = 2340; -4800 * .675 = -3240; -4800 + 5280 * .59375 = -1665; 480 - 960 * .5125 = -12.
   * Right: 6.43 -> 6; 7 + (-11.725 -> -11) = -4; -7 + (7.56 -> 7) = 0; 3 + (-2.025 -> -2) = 1. */
  static const int16_t l44[] = {0, 4410, 8820, 2340, -3240, -1665, -12}, r44[] = {0, 6, -4, 0, 1, 0, 0};
  expect(rate_is(cpu, 44100, l44, r44, 7), "44100 Hz: every step of the interpolation, cut toward 0");
  /* r: 0, 22050, 44100, 18150, 40200, 14250, 36300, 10350. 2205; 4410; 4800 + 1815; 4800 + 4020; 9600 - 2850;
   * 9600 - 7260; -4800 * .215625 = -1035. */
  static const int16_t l22[] = {0, 2205, 4410, 6615, 8820, 6750, 2340, -1035};
  expect(rate_is(cpu, 22050, l22, NULL, 8), "22050 Hz");
  static const int16_t l48[] = {0, 4800, 9600, 0, -4800, 480, -480}, r48[] = {0, 7, -7, 3, 0, 0, 0};
  expect(rate_is(cpu, 48000, l48, r48, 7), "48000 Hz: the input, one frame late");
  static const int16_t l96[] = {0, 9600, -4800, -480}, r96[] = {0, -7, 0, 0};
  expect(rate_is(cpu, 96000, l96, r96, 4), "96000 Hz: every other frame");
  /* From -32768 to 32767, 65535 apart: at r = 44100, 65535 * 44100 / 48000 = 60210.28, more than 32 bits before the
   * division: -32768 + 60210 = 27442. */
  static const uint8_t ends[] = {0x00, 0x80, 0xff, 0x7f};
  play(cpu, 44100, S16, 1, 2, CALLBACK);
  mode = WRITES_RAW;
  raw = ends;
  raw_size = sizeof ends;
  serve(cpu, 3);
  /* out 1: -32768 * .91875 = -30105.6; out 2 (r = 40200): 65535 * .8375 = 54885.56 -> 22117. */
  static const int16_t wide[] = {0, -30105, 22117};
  expect(left_is(0, wide, 3), "a step over the whole range");
}

/* ---- State */

static void states(guest_cpu *cpu)
{
  /* Out so far: silence, 1000, 1001; 1002 and 1003 are still in the block. */
  play(cpu, 48000, S16, 2, 4, CALLBACK);
  expect(status(cpu, 2) == 1 && status(cpu, 1) == 0 && status(cpu, 3) == 0 && status(cpu, 0) == 0,
         "status: 1 playing; 0 for any id but the open device's");
  serve(cpu, 3);
  pause_device(cpu, 2, -5);
  expect(status(cpu, 2) == 2, "any value but 0 pauses");
  static const int16_t rest[] = {1002, 1003, 0, 0, 0, 0};
  uint32_t from = serve(cpu, 6);
  expect(left_is(from, rest, 6) && calls == 1, "a pause in mid-block: the block goes on, then silence, no callback");
  /* 9 written: 10 input frames, so 2 of the third block's 4, all silence, are left. */
  pause_device(cpu, 2, 0);
  static const int16_t again[] = {0, 0, 0, 0, 2000, 2001};
  from = serve(cpu, 6);
  expect(left_is(from, again, 6) && calls == 2, "back on: after the silent block it was in, the callback's");
  call(cpu, rt_sdl_SDL_PauseAudio, arg(1), 0);
  call(cpu, rt_sdl_SDL_LockAudio, 0, 0);
  pause_device(cpu, 1, 1);
  lock(cpu, 1);
  expect(status(cpu, 2) == 1 && serves(cpu, rt_sdl_SDL_PumpEvents, 0, 0) == 1 &&
             result(call(cpu, rt_sdl_SDL_GetAudioStatus, 0, 0)) == 0,
         "SDL_PauseAudio, SDL_LockAudio and SDL_GetAudioStatus are for device 1");
  mode = PAUSES;
  serve(cpu, 4);
  expect(status(cpu, 2) == 2, "a callback can pause its device");
  /* A byte of 0 would be -128 * 32767 / 128 = -32767. */
  play(cpu, 48000, U8, 1, 4, CALLBACK);
  pause_device(cpu, 2, 1);
  from = serve(cpu, 6);
  expect(nout - from == 6 && zeros_from(from) && calls == 0, "a paused U8 device is silent: bytes of 0x80");

  fresh(cpu);
  put_spec(48000, S16, 2, 4, CALLBACK);
  open_audio(cpu, 0);
  call(cpu, rt_sdl_SDL_PauseAudio, GARBAGE, 0);
  int ok = result(call(cpu, rt_sdl_SDL_GetAudioStatus, 0, 0)) == 1 && status(cpu, 1) == 1;
  pause_device(cpu, 1, 1);
  ok &= status(cpu, 1) == 2;
  call(cpu, rt_sdl_SDL_LockAudio, 0, 0);
  ok &= serves(cpu, rt_sdl_SDL_PumpEvents, 0, 0) == 0;
  ok &= serves(cpu, rt_sdl_SDL_UnlockAudio, 0, 0) == 1;
  close_device(cpu, 2);
  ok &= status(cpu, 1) == 2;
  want = 200;
  call(cpu, rt_sdl_SDL_CloseAudio, 0, 0);
  ok &= status(cpu, 1) == 0 && closes == 1;
  call(cpu, rt_sdl_SDL_CloseAudio, 0, 0);
  close_device(cpu, 1);
  close_device(cpu, 0);
  expect(ok && closes == 1 && was(cpu) == (AUDIO | EVENTS), "device 1 with its calls; a second close does nothing");
}

/* ---- The queue */

/* Puts n S16LSB stereo frames at DATA, the left side from v on, 1 more each. */
static void ramp(uint32_t n, int v)
{
  for (uint32_t i = 0; i < n; i++) {
    g_st16(DATA + 4 * i, (uint32_t)(v + (int)i), 0);
    g_st16(DATA + 4 * i + 2, 0, 0);
  }
}

static void queues(guest_cpu *cpu)
{
  play(cpu, 48000, S16, 2, 4, CALLBACK);
  expect(queue(cpu, 2, DATA, 16) == -1 && queue(cpu, 2, DATA, 0) == -1 && queued(cpu, 2) == 0,
         "SDL_QueueAudio on a device with a callback: -1, for a len of 0 too");
  play(cpu, 48000, S16, 2, 4, 0);
  pause_device(cpu, 2, 1);
  ramp(5, 100);
  expect(queue(cpu, 2, 0, 0) == 0 && queue(cpu, 1, DATA, 4) == -1 && queue(cpu, 0, DATA, 4) == -1 &&
             queued(cpu, 2) == 0,
         "a len of 0: 0, without reading data; a wrong id: -1");
  expect(queue(cpu, 2, DATA, 20) == 0 && queued(cpu, 2) == 20 && queued(cpu, 1) == 0, "20 bytes are queued");
  serve(cpu, 3);
  expect(queued(cpu, 2) == 20 && zeros_from(0), "a paused device takes none");
  /* 3 written: 4 input frames, the whole silent block. The next frame out shows its last frame. */
  pause_device(cpu, 2, 0);
  uint32_t from = serve(cpu, 2);
  static const int16_t head[] = {0, 0};
  expect(left_is(from, head, 2) && queued(cpu, 2) == 4, "a block takes 16 of them");
  from = serve(cpu, 8);
  static const int16_t tail[] = {100, 101, 102, 103, 104, 0, 0, 0};
  expect(left_is(from, tail, 8) && queued(cpu, 2) == 0, "a short queue: the last frame, then silence");
  queue(cpu, 2, DATA, 8);
  call(cpu, rt_sdl_SDL_ClearQueuedAudio, arg(1), 0);
  const uint32_t kept = queued(cpu, 2);
  call(cpu, rt_sdl_SDL_ClearQueuedAudio, arg(2), 0);
  from = serve(cpu, 20);
  expect(kept == 8 && queued(cpu, 2) == 0 && zeros_from(from), "a clear empties it; one of a wrong id does not");

  play(cpu, 48000, U8, 1, 4, 0);
  memcpy(rt_ptr(DATA, 2), "\xff\x01", 2);
  queue(cpu, 2, DATA, 2);
  serve(cpu, 6);
  static const int16_t u8[] = {0, 32511, -32511, 0, 0, 0};
  expect(left_is(0, u8, 6), "a short U8 queue is filled up with 0x80");

  /* 1000 frames, 29 times 1000 more in and 900 out, then the rest: 120000 bytes, in a queue that grows and moves. */
  play(cpu, 48000, S16, 2, 512, 0);
  ramp(1000, 1);
  queue(cpu, 2, DATA, 4000);
  for (int i = 1; i < 30; i++) {
    ramp(1000, 1 + i * 1000);
    queue(cpu, 2, DATA, 4000);
    serve(cpu, 900);
  }
  serve(cpu, 4000);
  int ok = nout == 30100;
  for (uint32_t i = 0; i < nout; i++)
    ok &= out[i][0] == (i <= 30000 ? (int)i : 0);
  expect(ok && bad_writes == 0, "30000 frames queued and played in turn come out in order");
}

/* ---- Closing */

static void closing(guest_cpu *cpu)
{
  /* 3 written, so the block's 4 are read: 1002 comes out, and 1003 would need a next one. */
  play(cpu, 48000, S16, 2, 4, CALLBACK);
  serve(cpu, 3);
  asks = 0;
  uint64_t t = sdl_clock;
  want = 100;
  close_device(cpu, 2);
  want = 0;
  expect(asks == 8 && nout == 3 + 800 && out[3][0] == 1002 && zeros_from(4) && bad_writes == 0,
         "a close plays what is left, then zeros: 8 asks, each answered in full");
  expect(sdl_clock - t == 80 * MS && calls == 1 && closes == 1 && sdl_audio.id == 0,
         "in 80 ms, with no callback; then the host's device closes");

  /* 1000 a block, 3 written: 1002 to 1998 are left, 997 frames: 9 asks of 100, one of 97 and 3 zeros, 7 of zeros. */
  play(cpu, 48000, S16, 2, 1000, CALLBACK);
  serve(cpu, 3);
  asks = 0;
  t = sdl_clock;
  want = 100;
  close_device(cpu, 2);
  want = 0;
  expect(asks == 17 && nout == 1703 && out[3][0] == 1002 && out[999][0] == 1998 && zeros_from(1000) &&
             sdl_clock - t == 170 * MS,
         "a long block is played to its end first");

  fresh(cpu);
  init(cpu, AUDIO);
  put_spec(48000, S16, 2, 4, CALLBACK);
  open_device(cpu, 0, 0, 0, 0);
  lock(cpu, 2);
  want = 100;
  asks = 0;
  close_device(cpu, 2);
  want = 0;
  expect(asks == 8 && nout == 800 && zeros_from(0) && calls == 0, "a device never started, and locked: 8 asks of zeros");
  open_device(cpu, 0, 0, 0, 0);
  expect(serves(cpu, rt_sdl_SDL_PumpEvents, 0, 0) == 1, "the next one is not locked");

  /* The simulated device, 1024 a block: it holds 3,584 frames when the close starts. */
  fresh(cpu);
  simulated = 1;
  init(cpu, AUDIO);
  put_spec(48000, S16, 2, 1024, CALLBACK);
  open_device(cpu, 0, 0, 0, 0);
  pause_device(cpu, 2, 0);
  call(cpu, rt_sdl_SDL_Delay, arg(100), 0);
  close_device(cpu, 2);
  uint32_t zeros = 0;
  while (zeros < nout && !out[nout - 1 - zeros][0])
    zeros++;
  expect(zeros >= 3000 && nout > zeros && bad_writes == 0, "the simulated device gets at least 3,000 zeros at the end");

  fresh(cpu);
  init(cpu, AUDIO);
  uint64_t top = 0;
  want = 1;
  for (int i = 0; i < 300; i++) {
    open_device(cpu, 0, 0, 0, 0);
    close_device(cpu, 2);
    if (i == 0)
      top = c_heap_top;
  }
  expect(opens == 300 && c_heap_top == top, "300 opens and closes use one buffer");

  /* A device that has stopped wants nothing at any ask: 100 asks, 10 ms after each. */
  play(cpu, 48000, S16, 2, 4, CALLBACK);
  serve(cpu, 3);
  want = 0;
  asks = 0;
  const uint64_t dead = sdl_clock;
  close_device(cpu, 2);
  expect(asks == 100 && sdl_clock - dead == 1000 * MS && closes == 1 && status(cpu, 2) == 0,
         "a host's device that has stopped closes after 1 s");
  want = 0;
}

/* ---- The simulated device */

static void simulated_device(guest_cpu *cpu)
{
  rt_sdl_sim_audio d;
  rt_sdl_sim_audio_open(&d, 0);
  int ok = rt_sdl_sim_audio_wanted(&d, 0) == 3584; /* 14 blocks */
  d.held += 3584;
  ok &= rt_sdl_sim_audio_wanted(&d, 0) == 0 && d.held == 3584;
  ok &= rt_sdl_sim_audio_wanted(&d, 1 * MS) == 256 && d.held == 3536; /* 48 frames gone */
  d.held += 256;
  ok &= rt_sdl_sim_audio_wanted(&d, 5 * MS) == 0 && d.held == 3600;   /* 192 more */
  ok &= rt_sdl_sim_audio_wanted(&d, 6 * MS) == 256 && d.held == 3552;
  d.held += 256;
  ok &= rt_sdl_sim_audio_wanted(&d, 16 * MS) == 256 && d.held == 3328; /* 480 */
  d.held += 256;
  ok &= rt_sdl_sim_audio_wanted(&d, 27 * MS) == 768 && d.held == 3056; /* 528: 2 blocks are 16 short */
  expect(ok, "it plays 48 frames a ms and wants whole blocks of 256 until it holds 3,584");
  d.held += 768;
  ok = rt_sdl_sim_audio_wanted(&d, 3600000 * MS) == 3584 && d.held == 0;
  expect(ok, "after an hour it holds nothing, not less");

  /* 25 ms in 3 pieces. A read of the clock in each service. */
  fresh(cpu);
  simulated = 1;
  init(cpu, AUDIO);
  put_spec(48000, S16, 2, 4096, CALLBACK);
  uint64_t t = sdl_clock;
  open_device(cpu, 0, 0, 0, 0);
  ok = sdl_clock == t + 1000;
  pause_device(cpu, 2, 0);
  t = sdl_clock;
  call(cpu, rt_sdl_SDL_Delay, arg(25), 0);
  expect(ok && sdl_clock == t + 25 * MS + 3000 && asks == 3,
         "SDL_Delay(25) moves the clock by 25 ms and 1 us for each of its 3 services");

  /* 3,584 at once take one block of 4,096; the second needs 512 more, two blocks: one after about 1 frame, one 256
   * later, 5.3 ms, at 1 us a loop. */
  fresh(cpu);
  simulated = 1;
  init(cpu, AUDIO);
  open_device(cpu, 0, 0, 0, 0);
  pause_device(cpu, 2, 0);
  int loops = 0;
  while (calls < 2 && loops < 20000) {
    call(cpu, rt_sdl_SDL_Delay, GARBAGE, 0);
    loops++;
  }
  expect(calls == 2 && loops > 5000 && loops < 5700, "a loop of SDL_Delay(0) reaches a second callback");
}

/* ---- Mixing */

typedef struct {
  int32_t volume;
  uint32_t dst, src, want;
} mix;

static int mixes(guest_cpu *cpu, uint32_t format, const mix *m, uint32_t n)
{
  const uint32_t width = (format & 0xff) / 8;
  int ok = 1;
  for (uint32_t i = 0; i < n; i++) {
    unsigned char *d = rt_ptr(DST, 8), *s = rt_ptr(SRC, 8);
    uint32_t got = 0;
    for (uint32_t k = 0; k < width; k++) {
      const uint32_t shift = 8 * (format & BIG ? width - 1 - k : k);
      d[k] = (uint8_t)(m[i].dst >> shift);
      s[k] = (uint8_t)(m[i].src >> shift);
    }
    call5(cpu, rt_sdl_SDL_MixAudioFormat, DST, SRC, UINT64_C(0xabcdef0000) | format, arg(width), arg(m[i].volume));
    for (uint32_t k = 0; k < width; k++)
      got |= (uint32_t)d[k] << 8 * (format & BIG ? width - 1 - k : k);
    if (got != m[i].want) {
      printf("     format 0x%x volume %ld: 0x%lx + 0x%lx gives 0x%lx, not 0x%lx\n", (unsigned)format, (long)m[i].volume,
             (unsigned long)m[i].dst, (unsigned long)m[i].src, (unsigned long)got, (unsigned long)m[i].want);
      ok = 0;
    }
  }
  return ok;
}

static void mixing(guest_cpu *cpu)
{
  fresh(cpu);
  /* 127 * 64 / 128 = 63.5; 127 * 255 / 128 = 253, + 128 = 381, cut to 125; -128 * -1 / 128 = 1. */
  static const mix u8[] = {{128, 128, 255, 255}, {128, 200, 255, 255}, {128, 100, 0, 0},   {64, 128, 255, 191},
                           {1, 77, 255, 77},     {255, 128, 255, 125}, {-1, 128, 0, 129}, {0, 5, 255, 5}};
  expect(mixes(cpu, U8, u8, 8), "U8: volumes 128, 64, 1, 255, -1 and 0, and both limits");
  /* 100 + 127; -100 - 128; -127 * 64 / 128 = -63.5; 253 cut to -3; 1. */
  static const mix s8[] = {{128, 100, 127, 127}, {128, 156, 128, 128}, {64, 0, 129, 193},
                           {255, 10, 127, 7},    {-1, 0, 128, 1},      {1, 9, 127, 9}, {0, 5, 127, 5}};
  expect(mixes(cpu, S8, s8, 7), "S8");
  /* 32767 / 128 = 255.99; 32767 * 255 / 128 = 65278, cut to -258: 1000 - 258 = 742; -32768 * -1 / 128 = 256. */
  static const mix s16[] = {{128, 30000, 32767, 32767}, {128, 0x8ad0, 0x8000, 0x8000}, {64, 0, 0x8001, 0xc001},
                            {1, 0, 32767, 255},         {255, 1000, 32767, 742},       {-1, 0, 0x8000, 256},
                            {0, 5, 32767, 5}};
  expect(mixes(cpu, S16, s16, 7) && mixes(cpu, S16 | BIG, s16, 7), "S16, both byte orders");
  /* 3 * (2^30 + 43) = 3 * 2^30 + 129 wraps to -(2^30 - 129); / 128 = -(2^23 - 1.008), toward 0 -(2^23 - 2), whose low 16
   * bits are 2. Without the wrap they would be 1. */
  static const mix wraps[] = {{1073741867, 0, 3, 2}};
  expect(mixes(cpu, S16, wraps, 1), "a product wraps at 32 bits");
  /* As S16, 32768 higher: 60000 is 27232, 1000 is -31768. */
  static const mix u16[] = {{128, 60000, 65535, 65535}, {128, 1000, 0, 0},           {64, 32768, 1, 16385},
                            {1, 32768, 65535, 33023},   {255, 32768, 65535, 32510}, {-1, 32768, 0, 33024},
                            {0, 5, 65535, 5}};
  expect(mixes(cpu, U16, u16, 7) && mixes(cpu, U16 | BIG, u16, 7), "U16, both");
  /* -(2^31 - 1) / 2 = -1073741823.5; (2^31 - 1) * 255 / 128 is over the limit, not cut; (2^31 - 1) / 128. */
  static const mix s32[] = {{128, 1, 0x7fffffff, 0x7fffffff}, {128, 0xffffffffu, 0x80000000u, 0x80000000u},
                            {64, 0, 0x80000001u, 0xc0000001u}, {255, 0, 0x7fffffff, 0x7fffffff},
                            {1, 0, 0x7fffffff, 0x00ffffff},    {-1, 0, 0x80000000u, 0x01000000},
                            {0, 5, 0x7fffffff, 5}};
  expect(mixes(cpu, S32, s32, 7) && mixes(cpu, S32 | BIG, s32, 7), "S32, both: 64 bits, not cut");
  /* 0.5 + 1; 1 / 2; 1 / 128; 255 / 128; -1 / 128. FLT_MAX at volume 1 is FLT_MAX / 128 (its exponent - 7), at 64
   * infinity already, so FLT_MAX after the limit. inf - inf and a NaN: 0x7fc00000. */
  static const mix f32[] = {{128, 0x3f000000, 0x3f800000, 0x3fc00000},
                            {64, 0, 0x3f800000, 0x3f000000},
                            {1, 0, 0x3f800000, 0x3c000000},
                            {255, 0, 0x3f800000, 0x3fff0000},
                            {-1, 0, 0x3f800000, 0xbc000000u},
                            {0, 0x7fc12345, 0x3f800000, 0x7fc12345},
                            {128, 0x7f7fffff, 0x3f800000, 0x7f7fffff},
                            {1, 0, 0x7f7fffff, 0x7bffffff},
                            {64, 0, 0x7f7fffff, 0x7f7fffff},
                            {128, 0, 0xff800000u, 0xff7fffffu},
                            {128, 0x7f800000, 0xff800000u, 0x7fc00000},
                            {128, 0xffc00001u, 0x3f800000, 0x7fc00000},
                            {1, 0x3f800000, 0x7f800001, 0x7fc00000}};
  expect(mixes(cpu, F32, f32, 13) && mixes(cpu, F32 | BIG, f32, 13), "F32, both: infinities, one NaN");

  /* 11 bytes of S16: 5 samples, 100 + 1 each; the last byte stays. */
  for (uint32_t i = 0; i < 6; i++) {
    g_st16(DST + 2 * i, 100, 0);
    g_st16(SRC + 2 * i, 1, 0);
  }
  call5(cpu, rt_sdl_SDL_MixAudioFormat, DST, SRC, S16, arg(11), arg(128));
  int ok = g_ld16(DST + 10, 0) == 100;
  for (uint32_t i = 0; i < 5; i++)
    ok &= g_ld16(DST + 2 * i, 0) == 101;
  expect(ok, "a part of a sample at the end is left alone");
  call5(cpu, rt_sdl_SDL_MixAudioFormat, 0, 0, 0x1234, arg(8), GARBAGE);
  call5(cpu, rt_sdl_SDL_MixAudioFormat, 0, 0, S16, arg(1), arg(128));
  expect(1, "volume 0, or less than a sample, reads nothing");

  call5(cpu, rt_sdl_SDL_MixAudio, DST, SRC, arg(4), arg(128), 0);
  ok = g_ld16(DST, 0) == 101;
  init(cpu, AUDIO);
  put_spec(48000, S16, 1, 4, CALLBACK);
  open_device(cpu, 0, 0, 0, 0);
  call5(cpu, rt_sdl_SDL_MixAudio, DST, SRC, arg(4), arg(128), 0);
  expect(ok && g_ld16(DST, 0) == 101, "SDL_MixAudio does nothing without device 1");
  fresh(cpu);
  put_spec(48000, U8, 1, 4, CALLBACK);
  open_audio(cpu, 0);
  memcpy(rt_ptr(DST, 3), "\x80\x80\x80", 3);
  memcpy(rt_ptr(SRC, 3), "\xff\x00\xff", 3);
  call5(cpu, rt_sdl_SDL_MixAudio, DST, SRC, arg(2), arg(64), 0);
  expect(!memcmp(rt_ptr(DST, 3), "\xbf\x40\x80", 3), "and mixes in its callback's format, here U8");
}

/* ---- Stops */

/* Runs a call in a child process; whether it exits with status 3 (the runtime's stop) after writing text to stderr. */
static int stops5(guest_cpu *cpu, wrapper *fn, uint64_t a0, uint64_t a1, uint64_t a2, uint64_t a3, uint64_t a4,
                  const char *text)
{
  int fds[2];
  char said[512];
  size_t n = 0;
  ssize_t k;
  fflush(stdout);
  if (pipe(fds))
    return 0;
  const pid_t pid = fork();
  if (pid == 0) {
    dup2(fds[1], 2);
    call5(cpu, fn, a0, a1, a2, a3, a4);
    _exit(0);
  }
  close(fds[1]);
  while (n < sizeof said - 1 && (k = read(fds[0], said + n, sizeof said - 1 - n)) > 0)
    n += (size_t)k;
  said[n] = 0;
  close(fds[0]);
  int st = 0;
  if (pid < 0 || waitpid(pid, &st, 0) != pid)
    return 0;
  if (WIFEXITED(st) && WEXITSTATUS(st) == 3 && strstr(said, text))
    return 1;
  printf("     status 0x%x, stderr: %s\n", (unsigned)st, said);
  return 0;
}

static int open_stops(guest_cpu *cpu, int32_t freq, uint32_t format, int channels, uint32_t samples, const char *text)
{
  char said[80];
  put_spec(freq, format, channels, samples, CALLBACK);
  snprintf(said, sizeof said, "SDL_OpenAudioDevice: %s", text);
  if (!stops5(cpu, rt_sdl_SDL_OpenAudioDevice, 0, 0, SPEC, 0, 0, said))
    return 0;
  snprintf(said, sizeof said, "SDL_OpenAudio: %s", text);
  return stops5(cpu, rt_sdl_SDL_OpenAudio, SPEC, 0, 0, 0, 0, said);
}

/* A pump at which the device wants a frame. */
static void pump_wanting(guest_cpu *cpu, uint64_t at)
{
  want = 1;
  rt_sdl_SDL_PumpEvents(cpu, at);
}

/* An open with the guest heap full. */
static void open_without_heap(guest_cpu *cpu, uint64_t at)
{
  uint64_t n = RT_HEAP_SIZE;
  while (n >= 16 && !c_alloc(n, at)) /* blocks of half the size each time, until not even 16 bytes fit */
    n /= 2;
  while (n >= 16)
    if (!c_alloc(n, at))
      n /= 2;
  rt_sdl_SDL_OpenAudioDevice(cpu, at);
}

static void other_stops(guest_cpu *cpu)
{
  fresh(cpu);
  init(cpu, AUDIO);
  expect(open_stops(cpu, 48000, S16, 3, 512, "3 channels") && open_stops(cpu, 48000, S16, 8, 512, "8 channels"),
         "3 to 8 channels stop");
  expect(open_stops(cpu, 3999, S16, 2, 512, "a freq of 3999") &&
             open_stops(cpu, 192001, S16, 2, 512, "a freq of 192001") &&
             open_stops(cpu, -48000, S16, 2, 512, "a freq of -48000"),
         "a freq outside 4000 to 192000 stops");
  expect(open_stops(cpu, 48000, S16, 2, 32769, "32769 samples") &&
             open_stops(cpu, 48000, U8 | BIG, 2, 512, "audio format 0x1008") &&
             open_stops(cpu, 48000, 0x8110, 2, 512, "audio format 0x8110"),
         "over 32768 samples and a format that is not SDL's stop");
  put_spec(4000, F32, 2, 32768, CALLBACK);
  int ok = open_device(cpu, 0, 0, GOT, 0) == 2 && spec_is(GOT, 4000, F32, 2, 0, 32768, 262144, CALLBACK);
  want = 200;
  close_device(cpu, 2);
  want = 0;
  expect(ok, "4000 Hz and 32768 samples do not");
  expect(stops5(cpu, rt_sdl_SDL_OpenAudioDevice, 0, 0, 0, 0, 0, "recomp:"), "a NULL desired stops");
  put_spec(48000, S16, 2, 512, CALLBACK);
  expect(stops5(cpu, open_without_heap, 0, 0, SPEC, 0, 0, "SDL_OpenAudioDevice: out of guest heap for 2048 bytes"),
         "a full guest heap stops the program");
  expect(stops5(cpu, rt_sdl_SDL_MixAudioFormat, DST, SRC, 0x8110, 8, 128, "SDL_MixAudioFormat: audio format 0x8110"),
         "mixing in another format stops");
  expect(stops5(cpu, rt_sdl_SDL_Init, AUDIO | 2, 0, 0, 0, 0, "SDL_Init: subsystem flags 0x12"),
         "a flag that is no subsystem stops");

  play(cpu, 48000, S16, 2, 4, CALLBACK);
  serve(cpu, 1);
  expect(stops5(cpu, rt_c_free, sdl_audio.buf, 0, 0, 0, 0, "recomp:"), "the program cannot free the callback's buffer");
  play(cpu, 48000, S16, 2, 4, CALLBACK);
  mode = CLOSES;
  ok = stops5(cpu, pump_wanting, 0, 0, 0, 0, 0, "SDL_CloseAudioDevice: closing the audio device inside its callback");
  mode = QUITS;
  ok &= stops5(cpu, pump_wanting, 0, 0, 0, 0, 0, "SDL_Quit: closing the audio device inside its callback");
  mode = QUITS_SUB;
  ok &= stops5(cpu, pump_wanting, 0, 0, 0, 0, 0, "SDL_QuitSubSystem: closing the audio device inside its callback");
  fresh(cpu);
  put_spec(48000, S16, 2, 4, CALLBACK);
  open_audio(cpu, 0);
  call(cpu, rt_sdl_SDL_PauseAudio, 0, 0);
  mode = CLOSES_1;
  ok &= stops5(cpu, pump_wanting, 0, 0, 0, 0, 0, "SDL_CloseAudio: closing the audio device inside its callback");
  expect(ok, "a close, SDL_Quit and AUDIO's end inside the callback stop");
  play(cpu, 48000, S16, 2, 4, CALLBACK);
  mode = CLOSES_WRONG;
  serve(cpu, 1);
  ok = calls == 1 && status(cpu, 2) == 1;
  init(cpu, AUDIO);
  mode = QUITS_SUB;
  serve(cpu, 4);
  expect(ok && calls == 2 && status(cpu, 2) == 1, "a close of another id, and a quit that leaves AUDIO running, do not");
}

/* The guest program's main. */
static void guest_main(guest_cpu *cpu)
{
  subsystems(cpu);
  devices(cpu);
  defaults(cpu);
  obtained_specs(cpu);
  failed_opens(cpu);
  callbacks(cpu);
  service_points(cpu);
  formats(cpu);
  rates(cpu);
  states(cpu);
  queues(cpu);
  closing(cpu);
  simulated_device(cpu);
  mixing(cpu);
  other_stops(cpu);
  fresh(cpu);
  cpu->x[0] = (uint64_t)failures;
  cpu->pc = RT_RET_MAIN;
}

static const unsigned char segment_bytes[DATA - MAIN_ADDR + DATA_SIZE];
static const rt_segment segments[] = {{MAIN_ADDR, sizeof segment_bytes, sizeof segment_bytes, segment_bytes, 5}};
static const rt_chunk chunks[] = {{MAIN_ADDR, MAIN_ADDR + 4, guest_main}, {CALLBACK, CALLBACK + 4, callback}};
static const rt_program program = {segments, 1, NULL, 0, segment_bytes, chunks, 2, MAIN_ADDR, 0, 0};

int main(void)
{
  static guest_cpu cpu;
  printf("the guest program:\n");
  fflush(stdout);
  rt_start(&cpu, &program); /* exits with the number of failed checks */
}
