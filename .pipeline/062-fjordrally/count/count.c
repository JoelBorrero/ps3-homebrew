/* The whole races and the speed check of ticket 062: plays Fjordrally, translated with recomp.py --count and built with --drive (the
 * computer steers for the people), on the host, and estimates how long each picture's work takes on a PS3, by 040's method at its high end
 * (docs/starfall.md, "Cost"). Built by checks.sh with -DRT_COUNTING=1.
 *   ROMFS=<folder> ./count <views> <track, 0 to 3> <line-up, 0 or 1>
 *     A race from the title to its result. Line-up 1 has other drivers and another luck, on HARD.
 *   ROMFS=<folder> ./count cup      a cup, from the title through four races to its end, back to the title, and out by QUIT
 *   ROMFS=<folder> ./count time     a time trial, whose record must be saved
 *   ROMFS=<folder> ./count stop     only the first pictures, for files that are missing or wrong
 * It prints one line, and fails when a race does not end, or when a picture is over its limit. A race has ended when its result comes: the
 * counted build writes the file race-over then (finish_race in ports/fjordrally/screens.h). The records are saved earlier, at a finish. */
#define RT_NX_HOST_HOOKS
#define RT_NX_HOST_FRAMEBUFFER
#define RT_SDL_HOST_PAD
#define RT_SDL_HOST_AUDIO
#define RT_SDL_HOST_FILES
#define RT_SDL_HOST_PICTURE
#define RT_HOST_SAVES
#include "translator/runtime/runtime.c"

#include "apps/sdlrender/source/romfs.h"
#include "tests/switch-host/xlat_sdlaudio/audio.h"

/* Milliseconds. The slowest picture of a race by views, and what 99 of 100 stay under. */
static const double slowest[5] = {0, 13.0, 14.0, 14.5, 16.3}, most_of[5] = {0, 13.0, 14.0, 14.5, 15.4};
#define MENU 12.0
#define TRACK 35.0      /* a picture that loads a track: the way to the tracks, another track, a race on it, the title after a cup */
#define START 300.0     /* everything up to the title */
#define LONGEST 9000u   /* pictures of a race */

enum { RACE, CUP, TIME_TRIAL, STOP };
static int run, views = 1, track, lineup;
static uint32_t frames, races, over_at, race_at;
static double ms[LONGEST * 5];
static uint8_t racing[LONGEST * 5]; /* whether it is a picture of a race */
static char saved[200]; /* the saved file as it is now */

static void finish(int ok, const char *why)
{
  printf("%s: %s\n", ok ? "PASS" : "FAIL", why);
  fflush(stdout);
  _exit(!ok);
}

/* Whether a button that goes down at picture `from` is down, for three pictures. */
static int down(uint32_t from)
{
  return frames >= from && frames < from + 3;
}

int rt_sdl_host_pad(int index, rt_sdl_pad *pad)
{
  enum { CROSS = 1, START_B = 10, LEFT = 12, UP = 13, RIGHT = 14, DOWN = 15 };
  const uint32_t t = 20 + 7 * (uint32_t)lineup;
  if (index >= views)
    return 0;
#define PRESS(from, b) (pad->buttons |= down(from) ? 1u << (b) : 0u)
  if (index == 0) {
    if (run == CUP)
      PRESS(t, LEFT);
    if (run == TIME_TRIAL)
      PRESS(t, RIGHT);
    PRESS(t + 10, CROSS);
  }
  if (lineup)
    PRESS(t + 20, DOWN);
  PRESS(t + 30 + 4 * (uint32_t)index, CROSS);
  if (index == 0 && run != CUP) {
    for (int i = 0; i < track; i++)
      PRESS(t + 60 + 10 * (uint32_t)i, RIGHT);
    PRESS(t + 100, CROSS);
    race_at = t + 100;
  }
  if (run == CUP) {
    if (!races)
      race_at = t + 30;
    if (races) {
      PRESS(over_at + 80, CROSS);
      if (races < 4)
        race_at = over_at + 80;
      PRESS(over_at + 300, START_B); /* these two only at the end: a race begins 220 pictures earlier, and takes START as a pause */
    }
    if (races < 4)
      pad->buttons &= ~(1u << START_B);
    if (races == 4) {
      PRESS(over_at + 320, UP);
      PRESS(over_at + 330, CROSS);
    }
  }
  return 1;
}

int rt_nx_host_running(void)
{
  return 1;
}

int rt_sdl_host_file(const char *path, uint8_t **data, uint32_t *size)
{
  return romfs_load(getenv("ROMFS"), path, data, size);
}

/* What an earlier start left: a record on the first track that no race here beats, MUSIC ON, and the level. */
int rt_host_save_load(const char *path, uint8_t **data, uint32_t *size)
{
  (void)path;
  if (run == TIME_TRIAL)
    return 0;
  const char *text = lineup ? "1200 300\n0 0\n0 0\n0 0\n1\n2\n" : "1200 300\n0 0\n0 0\n0 0\n1\n0\n";
  *size = (uint32_t)strlen(text);
  snprintf(saved, sizeof saved, "%s", text);
  *data = malloc(*size);
  memcpy(*data, text, *size);
  return 1;
}

int rt_host_save_store(const char *path, const uint8_t *data, uint32_t size)
{
  if (strstr(path, "race-over")) {
    over_at = frames;
    races++;
  } else {
    snprintf(saved, sizeof saved, "%.*s", (int)size, (const char *)data);
  }
  return 0;
}

int rt_host_save_remove(const char *path)
{
  (void)path;
  return 0;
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

/* The estimate for all that ran so far, in milliseconds: a guest instruction is 5.64 PPU instructions, a helper's call 50, a dispatch 143;
 * 4 clock cycles an instruction. The RSX scales the picture, so no pixel is drawn by the PPU. */
static double total(void)
{
  double ppu = 143.0 * (double)rt_count_dispatches;
  for (unsigned i = 0; i < rt_count_nobjects; i++)
    ppu += 5.64 * (double)rt_guest_insns[i];
  for (unsigned i = 0; i < rt_count_ncalls; i++)
    ppu += 50.0 * (double)rt_count_calls[i];
  return ppu * 4 / 3.2e6;
}

static int by_size(const void *a, const void *b)
{
  const double d = *(const double *)a - *(const double *)b;
  return d < 0 ? -1 : d > 0;
}

/* The line, and the end. */
static void report(void)
{
  static double race[LONGEST * 5], menu[LONGEST * 5];
  uint32_t n = 0, menus = 0, late = 0;
  const uint32_t loads = run == CUP ? 5 : 2 + (uint32_t)track; /* the pictures that load a track */
  double start = 0, sum = 0;
  for (uint32_t i = 1; i <= frames; i++) {
    if (i <= 10)
      start += ms[i];
    else if (racing[i])
      race[n++] = ms[i], sum += ms[i];
    else
      menu[menus++] = ms[i];
  }
  if (!n)
    finish(0, "no race");
  qsort(race, n, sizeof race[0], by_size);
  qsort(menu, menus, sizeof menu[0], by_size);
  const double load = menu[menus - 1], other = menu[menus - 1 - loads];
  const double most = race[n - 1], p99 = race[n * 99 / 100];
  for (uint32_t i = 0; i < n; i++)
    late += race[i] > 15.7;
  printf("%u pictures, mean %.1f, 99 %% %.1f, slowest %.1f, over 15.7: %u; menus %.1f, a track %.1f, start %.0f ms\n  ", (unsigned)n, sum / n,
         p99, most, (unsigned)late, other, load, start);
  finish(most <= slowest[views] && p99 <= most_of[views] && other <= MENU && load <= TRACK && start <= START, "the time of a picture");
}

void rt_sdl_host_picture(const rt_sdl_picture *p)
{
  static double was;
  const double now = total();
  (void)p;
  if (++frames >= LONGEST * 5)
    finish(0, "it does not end");
  ms[frames] = now - was;
  was = now;
  if (run == STOP && frames == 15)
    finish(1, "it started");
  racing[frames] = race_at && frames > race_at + 3 && over_at < race_at;
  if (race_at && frames > race_at + LONGEST && over_at < race_at)
    finish(0, "a race does not end");
  if (run == RACE && races && frames == over_at + 100) {
    if (strncmp(saved, "1200 300\n", 9))
      finish(0, "the record of before is lost");
    report();
  }
  if (run == TIME_TRIAL && races && frames == over_at + 100) {
    int time = 0, lap = 0;
    if (sscanf(saved, "%d %d", &time, &lap) != 2 || time < 1200 || lap < 300 || lap * 3 > time)
      finish(0, "a time trial saves no record");
    printf("record %d, lap %d; ", time, lap);
    report();
  }
}

void rt_nx_host_framebuffer(const uint8_t *rgba, uint32_t stride)
{
  (void)rgba;
  (void)stride;
  printf("picture %u did not come to the picture hook\n", (unsigned)++frames);
  exit(1);
}

#define main guest_main
#include "fjordrally.c"
#undef main

/* The cup is over, and the game left by QUIT, which only the title has. */
static void cup_ends(void)
{
  if (races != 4)
    finish(0, "the cup did not have four races");
  if (strncmp(saved, "1200 300\n", 9) || strstr(saved, "\n0 0\n"))
    finish(0, "the cup's records");
  report();
}

int main(int argc, char **argv)
{
  if (argc == 4) {
    views = atoi(argv[1]);
    track = atoi(argv[2]);
    lineup = atoi(argv[3]);
    printf("%d views, track %d, line-up %d: ", views, track + 1, lineup);
  } else if (argc == 2) {
    run = !strcmp(argv[1], "cup") ? CUP : !strcmp(argv[1], "time") ? TIME_TRIAL : STOP;
    printf("%s: ", argv[1]);
  }
  fflush(stdout);
  if (run == CUP)
    atexit(cup_ends);
  return guest_main();
}
