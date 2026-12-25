/* The speed check of ticket 053: plays Capture the Flag, translated with recomp.py --count, on the host and estimates how
 * long each picture's work takes on a PS3, by 040's method at its high end (docs/starfall.md, "Cost"). Built by checks.sh
 * with -DRT_COUNTING=1, from a copy of translator/ with pixels.patch, whose px_n counts the renderer's pixels.
 *   ROMFS=<folder> STAGE=<0 to 6, or 7> ./count
 * STAGE 0 to 6: one player who runs, jumps, dashes and attacks, with three computer players, 1,100 pictures of play on that
 * stage and one pause. 7: two computer players win a round against a player who stands still (as xlat_capture_match).
 * It prints one line. From the start of the match on it fails when a picture is over 15.5 ms, or when one is over 8.0 ms that does
 * not draw the whole canvas again. That happens three times in each run: a match starts, pause and resume, or a match starts, a
 * round is won and the next one starts. Each time it may take two pictures, one after the other. */
#define RT_NX_HOST_HOOKS
#define RT_NX_HOST_FRAMEBUFFER
#define RT_SDL_HOST_PAD
#define RT_SDL_HOST_AUDIO
#define RT_SDL_HOST_FILES
#define RT_SDL_HOST_PICTURE
#include "translator/runtime/runtime.c"

#include "apps/sdlrender/source/romfs.h"
#include "tests/switch-host/xlat_sdlaudio/audio.h"

#define PLAY 8.0
#define WHOLE 15.5
#define START_AT 199u

static uint32_t frames;
static int stage = -1;

static uint32_t end(void)
{
  return stage == 7 ? 1800 : START_AT + 200 + 1100;
}

int rt_sdl_host_pad(int index, rt_sdl_pad *pad)
{
  enum { CIRCLE = 0, CROSS = 1, SQUARE = 3, START = 10, LEFT = 12, RIGHT = 14, DOWN = 15 };
  const uint32_t n = frames;
  if (stage < 0)
    stage = atoi(getenv("STAGE"));
#define PRESS(at, b) \
  if (n >= (at) && n < (at) + 3u) pad->buttons |= 1u << (b)
  if (index == 0)
    PRESS(20, START);
  if (stage == 7) {
    if (index == 1) {
      PRESS(40, SQUARE);
      PRESS(50, RIGHT);
      PRESS(70, RIGHT);
      PRESS(80, DOWN);
      PRESS(90, RIGHT);
      PRESS(START_AT, START);
    }
    return index == 1 || (index == 0 && n < 110);
  }
  if (index != 0)
    return 0;
  for (unsigned i = 0; i < (unsigned)stage; i++)
    PRESS(40 + 8 * i, RIGHT);
  PRESS(100, DOWN);
  PRESS(110, RIGHT);
  PRESS(120, RIGHT);
  PRESS(START_AT, START);
  PRESS(900, START);
  PRESS(930, START);
  if (n >= START_AT + 200 && (n < 890 || n > 940)) {
    const uint32_t t = n % 160;
    pad->buttons |= 1u << (t < 90 ? RIGHT : LEFT);
    if (n % 40 < 12 || (n % 40 >= 20 && n % 40 < 24))
      pad->buttons |= 1u << CROSS;
    if (n % 55 < 4)
      pad->buttons |= 1u << SQUARE;
    if (n % 70 < 4)
      pad->buttons |= 1u << CIRCLE;
  }
  return 1;
}

int rt_nx_host_running(void)
{
  return frames < end();
}

int rt_sdl_host_file(const char *path, uint8_t **data, uint32_t *size)
{
  return romfs_load(getenv("ROMFS"), path, data, size);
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

static double sum, most;
static unsigned count, over, bad, times, at;

/* The estimate for all that ran so far. A guest instruction is 5.64 PPU instructions, a helper's call 50, a dispatch 143; a
 * pixel 14 when it is copied, 30 when it is clear, 57 when it is blended or coloured; 4 clock cycles an instruction. */
static double total(void)
{
  static const double pixel[7] = {14, 30, 57, 57, 57, 1.4, 57};
  double ppu = 143.0 * (double)rt_count_dispatches;
  for (unsigned i = 0; i < rt_count_nobjects; i++)
    ppu += 5.64 * (double)rt_guest_insns[i];
  for (unsigned i = 0; i < rt_count_ncalls; i++)
    ppu += 50.0 * (double)rt_count_calls[i];
  for (int i = 0; i < 7; i++)
    ppu += pixel[i] * (double)px_n[i];
  return ppu * 4 / 3.2e6;
}

void rt_sdl_host_picture(const rt_sdl_picture *p)
{
  static double last;
  const double now = total(), ms = now - last;
  (void)p;
  last = now;
  if (++frames <= START_AT)
    return;
  if (ms > most)
    most = ms;
  if (ms > WHOLE)
    bad++;
  if (ms > PLAY) {
    over++;
    if (over == 1 || frames > at + 1)
      times++;
    at = frames;
    printf("  picture %u: %.1f ms\n", (unsigned)frames, ms);
  } else {
    sum += ms;
    count++;
  }
  if (frames == end()) {
    const int ok = !bad && times <= 3;
    printf("stage %d: play mean %.1f ms, most %.1f ms, %u over 8.0 ms at %u times, %s\n", stage, sum / count, most, over, times, ok ? "PASS" : "FAIL");
    fflush(stdout);
    _exit(!ok);
  }
}

void rt_nx_host_framebuffer(const uint8_t *rgba, uint32_t stride)
{
  (void)rgba;
  (void)stride;
  printf("picture %u did not come to the picture hook\n", (unsigned)++frames);
  exit(1);
}

#include "capture.c"
