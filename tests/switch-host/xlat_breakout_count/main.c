/* xlat_breakout_count (ticket 027): 026's switch-breakout run (tests/switch-host/xlat_breakout: the patched game,
 * input.h's scripted pad, BREAKOUT_SCRIPT_FRAMES frames), translated with recomp.py --count by generate.sh, prints
 * how much guest work each frame takes: guest instructions per frame (minimum, median, mean, maximum) for the first
 * frame, the attract screen and play, and, per phase, the instructions per object file of the map, the chunk
 * dispatches, the calls to each runtime wrapper and helper and the bytes passed to memset and memcpy. Every number
 * is a count, so the output is the same on every run and host (docs/assessment.md).
 *
 * Phases: frame n is the picture framebufferEnd gets on iteration n - 1 of the game's loop (input.h). Frame 1 also
 * holds the start-up (main to the first framebufferEnd); frames 2 to 9 are the attract screen (- is first held at
 * iteration 9); frames 10 to BREAKOUT_SCRIPT_FRAMES are play. A frame's count is the guest work between the previous
 * framebufferEnd and its own.
 *
 * Timing (not run by the lanes): built from C generated WITHOUT --count (026's xlat_breakout/generate.sh) and run
 * with BREAKOUT_TIMING=1, the same program times each frame's guest work and the copy of the frame that frame_upload makes
 * on the PS3 (042: picture_copy in apps/sdlrender/source/picture.c, here into a host buffer), with the monotonic clock,
 * and prints the medians; the command is in docs/assessment.md. Timing is refused in a --count build (the counters would
 * be timed too).
 * Without --count and without BREAKOUT_TIMING it prints one line saying so. */
#define _POSIX_C_SOURCE 200809L
#define RT_NX_HOST_HOOKS
#define RT_NX_HOST_FRAMEBUFFER
#include "../../../translator/runtime/runtime.c"

#include <time.h>

#include "../../../apps/sdlrender/source/picture.c"
#include "../../../engine/src/font8x8.c"
#include "../../../engine/src/sprite.c"
#include "../xlat_breakout/input.h"

#include "breakout.c"

#define FRAME_W 1280u
#define FRAME_H 720u
#define ATTRACT_FIRST 2u
#define PLAY_FIRST 10u

static uint64_t pad_calls;
static uint32_t frames;
static uint64_t per_frame[BREAKOUT_SCRIPT_FRAMES + 1]; /* [n]: frame n's count or time */

uint64_t rt_nx_host_buttons(void)
{
  return breakout_script_buttons(pad_calls++);
}

int rt_nx_host_running(void)
{
  return frames < BREAKOUT_SCRIPT_FRAMES;
}

void rt_nx_host_present(void)
{
}

void rt_nx_host_exit(void)
{
}

static int cmp_u64(const void *a, const void *b)
{
  const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
  return (x > y) - (x < y);
}

/* Minimum, median (the lower middle for an even count), mean (rounded down) and maximum of per_frame[from..to]. */
static void summary(const char *what, uint32_t from, uint32_t to, const char *unit)
{
  static uint64_t v[BREAKOUT_SCRIPT_FRAMES + 1];
  const uint32_t n = to - from + 1;
  uint64_t sum = 0;
  for (uint32_t i = 0; i < n; i++) {
    v[i] = per_frame[from + i];
    sum += v[i];
  }
  qsort(v, n, sizeof v[0], cmp_u64);
  printf("%s frames %u-%u: %s per frame min %llu median %llu mean %llu max %llu\n", what, (unsigned)from,
         (unsigned)to, unit, (unsigned long long)v[0], (unsigned long long)v[(n - 1) / 2],
         (unsigned long long)(sum / n), (unsigned long long)v[n - 1]);
}

#ifdef RT_COUNTING
#define MAX_OBJECTS 16
#define MAX_CALLS 64
enum { PHASE_FIRST, PHASE_ATTRACT, PHASE_PLAY, PHASES };
static const char *const phase_name[PHASES] = {"first", "attract", "play"};
static struct {
  uint64_t insns[MAX_OBJECTS], calls[MAX_CALLS], dispatches, memset_bytes, memcpy_bytes;
} phase[PHASES], last;

static uint64_t delta(uint64_t now, uint64_t *before)
{
  const uint64_t d = now - *before;
  *before = now;
  return d;
}

static void print_phase(int p)
{
  printf("%s: insns by object:", phase_name[p]);
  for (unsigned i = 0; i < rt_count_nobjects; i++)
    printf(" %s %llu", rt_count_objects[i], (unsigned long long)phase[p].insns[i]);
  printf("\n%s: dispatches %llu, memset bytes %llu, memcpy bytes %llu\n", phase_name[p],
         (unsigned long long)phase[p].dispatches, (unsigned long long)phase[p].memset_bytes,
         (unsigned long long)phase[p].memcpy_bytes);
  printf("%s: calls:", phase_name[p]);
  for (unsigned i = 0; i < rt_count_ncalls; i++)
    if (phase[p].calls[i])
      printf(" %s %llu", rt_count_call_names[i], (unsigned long long)phase[p].calls[i]);
  printf("\n");
}

void rt_nx_host_framebuffer(const uint8_t *rgba, uint32_t stride)
{
  int p;
  uint64_t total = 0;
  (void)rgba;
  (void)stride;
  if (frames == 0) {
    const char *t = getenv("BREAKOUT_TIMING");
    if (t && *t) {
      fprintf(stderr, "xlat_breakout_count: BREAKOUT_TIMING needs C generated without --count\n");
      exit(2);
    }
    if (rt_count_nobjects > MAX_OBJECTS || rt_count_ncalls > MAX_CALLS) {
      fprintf(stderr, "xlat_breakout_count: more objects or calls than the tables hold\n");
      exit(2);
    }
  }
  frames++;
  p = frames == 1 ? PHASE_FIRST : frames < PLAY_FIRST ? PHASE_ATTRACT : PHASE_PLAY;
  for (unsigned i = 0; i < rt_count_nobjects; i++) {
    const uint64_t d = delta(rt_guest_insns[i], &last.insns[i]);
    phase[p].insns[i] += d;
    total += d;
  }
  for (unsigned i = 0; i < rt_count_ncalls; i++)
    phase[p].calls[i] += delta(rt_count_calls[i], &last.calls[i]);
  phase[p].dispatches += delta(rt_count_dispatches, &last.dispatches);
  phase[p].memset_bytes += delta(rt_count_memset_bytes, &last.memset_bytes);
  phase[p].memcpy_bytes += delta(rt_count_memcpy_bytes, &last.memcpy_bytes);
  per_frame[frames] = total;
  if (frames == BREAKOUT_SCRIPT_FRAMES) {
    printf("guest instructions, %u frames\n", (unsigned)frames);
    summary("first", 1, 1, "insns");
    summary("attract", ATTRACT_FIRST, PLAY_FIRST - 1, "insns");
    summary("play", PLAY_FIRST, BREAKOUT_SCRIPT_FRAMES, "insns");
    for (p = 0; p < PHASES; p++)
      print_phase(p);
  }
}
#else
static uint64_t last_exit;
static uint64_t copy_ns[BREAKOUT_SCRIPT_FRAMES + 1];
static uint8_t texels[FRAME_W * FRAME_H * 4];

static uint64_t now_ns(void)
{
  struct timespec ts;
  clock_gettime(CLOCK_MONOTONIC, &ts);
  return (uint64_t)ts.tv_sec * 1000000000u + (uint64_t)ts.tv_nsec;
}

void rt_nx_host_framebuffer(const uint8_t *rgba, uint32_t stride)
{
  static int timing = -1;
  uint64_t t0, t1;
  if (timing < 0) {
    const char *t = getenv("BREAKOUT_TIMING");
    timing = t && strcmp(t, "1") == 0;
    last_exit = now_ns();
  }
  if (!timing) {
    if (++frames == BREAKOUT_SCRIPT_FRAMES)
      printf("xlat_breakout_count: translated without --count: no counts (BREAKOUT_TIMING=1 times the run)\n");
    return;
  }
  t0 = now_ns();
  frames++;
  per_frame[frames] = t0 - last_exit;
  picture_copy(texels, FRAME_W * 4, rgba, stride, FRAME_W * 4, FRAME_H);
  t1 = now_ns();
  copy_ns[frames] = t1 - t0;
  if (frames == BREAKOUT_SCRIPT_FRAMES) {
    printf("timing (monotonic clock, this host), %u frames; guest work includes the runtime's wrappers\n",
           (unsigned)frames);
    summary("guest attract", ATTRACT_FIRST, PLAY_FIRST - 1, "ns");
    summary("guest play", PLAY_FIRST, BREAKOUT_SCRIPT_FRAMES, "ns");
    memcpy(per_frame, copy_ns, sizeof per_frame);
    summary("copy", ATTRACT_FIRST, BREAKOUT_SCRIPT_FRAMES, "ns");
    fflush(stdout);
  }
  last_exit = now_ns();
}
#endif
