/* The whole rounds and the speed check of ticket 063, from 061's count.c: plays Mallard, translated with recomp.py --count, on the host and
 * estimates how long each picture's work takes on a PS3, by 040's method at its high end (docs/starfall.md, "Cost"). Built by checks.sh
 * with -DRT_COUNTING=1, from a copy of translator/ with pixels.patch, whose px_n counts the renderer's pixels.
 *   ROMFS=<folder> RUN=<one, four or match> ./count
 * - one: a single round with one player on EASY. four: four players on HARD.
 * - match: a match of 3 rounds with two players on NORMAL.
 * All play from the title through their rounds, with a pause in the first one, to the last board, and begin again. The players walk about
 * and slap by a fixed pattern. It prints one line. It fails when a round does not last 3 s, 60 s and 1.25 s to the picture, when the last
 * board of one or match is not the picture that ONE_PICTURE or MATCH_PICTURE stands for (SHOT=<file> writes it, 320x240, as PPM), when the
 * game does not begin again, or when a picture after the first is over 8 ms.
 * RUN=stop shows only 5 pictures, for the files that are missing or wrong. */
#define RT_NX_HOST_HOOKS
#define RT_NX_HOST_FRAMEBUFFER
#define RT_SDL_HOST_PAD
#define RT_SDL_HOST_AUDIO
#define RT_SDL_HOST_FILES
#define RT_SDL_HOST_PICTURE
#include "translator/runtime/runtime.c"

#include "apps/sdlrender/source/romfs.h"
#include "tests/switch-host/xlat_sdlaudio/audio.h"

#define SLOWEST 8.0
#define START_AT 180u           /* the round begins: Cross in HOW TO PLAY */
#define PAUSE_AT 2000u
#define GO_ON_AT 2060u
#define ROUND (180u + 3600u + 75u)      /* pictures, one for each step */
#define NEXT 400u               /* pictures after the last board, of the round that comes then */

/* The hashes of whole pictures with the last board of RUN=one and of RUN=match, when the names, points and buttons are there. Other rules
 * or pictures change them: look at the picture, then take the number that the run prints. */
#define ONE_PICTURE UINT64_C(0x720065c1b345c9e0)
#define MATCH_PICTURE UINT64_C(0x0bb55ad5009ec137)
/* Pictures after a board began: when it is hashed, and when somebody goes on. */
#define SEEN(round) (rounds == 1 ? 100u : (round) < rounds ? 300u : 420u)
#define GO_ON(round) (SEEN(round) + 30u)

static uint32_t frames;
static int rounds = 1, ended;   /* of the match; how many have ended */
static uint32_t began, board_at;        /* when this round began, and the last board */
static int board;               /* it is there */
static const char *run;

int rt_sdl_host_pad(int index, rt_sdl_pad *pad)
{
  enum { CROSS = 1, SQUARE = 3, START = 10, LEFT = 12, UP = 13, RIGHT = 14, DOWN = 15 };
  const uint32_t n = frames;
  if (!run) {
    run = getenv("RUN");
    rounds = strcmp(run, "match") ? 1 : 3;
  }
  const int people = !strcmp(run, "four") ? 4 : rounds == 3 ? 2 : 1;
  const int level = people == 4 ? 2 : people - 1;
  if (index >= people)
    return 0;
#define PRESS(from, b) (pad->buttons |= n >= (from) && n < (from) + 3u ? 1u << (b) : 0u)
  if (index == 0) {
    PRESS(60, START);
    if (level > 0)
      PRESS(90, RIGHT);
    if (level > 1)
      PRESS(100, RIGHT);
    if (rounds == 1)
      PRESS(120, DOWN);
    PRESS(140, START);
    PRESS(START_AT, CROSS);
    PRESS(PAUSE_AT, START);
    PRESS(GO_ON_AT, START);
    if (board)
      PRESS(board_at + GO_ON(ended), START);
  } else {
    PRESS(80 + 8 * (unsigned)index, CROSS);
  }
  if (n > START_AT + 60 && !board) {
    const uint32_t m = n + 37 * (unsigned)index, way = m / 40 * 2654435769u >> 29;
    pad->buttons |= (way < 3 ? 1u << RIGHT : way < 6 ? 1u << LEFT : 0u) | (way % 3 == 0 ? 1u << UP : way % 3 == 1 ? 1u << DOWN : 0u);
    pad->buttons |= m / 200 % 2 ? 1u << SQUARE : 0u;
    if (m % 45 < 3)
      pad->buttons |= 1u << CROSS;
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

/* The estimate for all that ran so far. A guest instruction is 5.64 PPU instructions, a helper's call 50, a dispatch 143; a pixel 14
 * when it is copied, 30 when it is clear, 57 when it is blended or coloured; 4 clock cycles an instruction. The game turns nothing. */
static double total(void)
{
  static const double pixel[8] = {14, 30, 57, 57, 57, 1.4, 57, 100};
  double ppu = 143.0 * (double)rt_count_dispatches;
  for (unsigned i = 0; i < rt_count_nobjects; i++)
    ppu += 5.64 * (double)rt_guest_insns[i];
  for (unsigned i = 0; i < rt_count_ncalls; i++)
    ppu += 50.0 * (double)rt_count_calls[i];
  for (int i = 0; i < 8; i++)
    ppu += pixel[i] * (double)px_n[i];
  return ppu * 4 / 3.2e6;
}

static uint64_t look(const rt_sdl_picture *p)
{
  uint64_t h = UINT64_C(14695981039346656037);
  for (uint32_t y = 0; y < p->height; y++)
    for (uint32_t x = 0; x < p->width * 4; x++)
      h = (h ^ p->pixels[y * p->stride + x]) * UINT64_C(1099511628211);
  return h;
}

/* The ground of the panels is here. A pause's does not go so far up or down, and the menus' come before the first round only. */
static int is_panel(const rt_sdl_picture *p, uint32_t x, uint32_t y)
{
  static const uint8_t ground[3] = {44, 58, 92};
  return !memcmp(p->pixels + y * p->stride + 4 * x, ground, 3);
}

static void finish(int ok, const char *why)
{
  printf("%s: %s\n", ok ? "PASS" : "FAIL", why);
  fflush(stdout);
  _exit(!ok);
}

void rt_sdl_host_picture(const rt_sdl_picture *p)
{
  static double was, sum, most, most_play;
  static uint32_t most_at, count;
  static uint64_t result;
  static int wrong_end;
  const double now = total(), ms = now - was;
  was = now;
  if (++frames == 1) {
    printf("%s: loading %.0f ms; ", run ? run : "", ms);
    return;
  }
  if (!strcmp(run, "stop") && frames == 5)
    finish(1, "it started");
  if (ms > most)
    most = ms, most_at = frames;
  if (frames > START_AT + 2 && !board && ended < rounds && !(frames > PAUSE_AT && frames < GO_ON_AT + 3)) {
    sum += ms, count++;
    if (ms > most_play)
      most_play = ms;
  }
  if (frames == START_AT)
    began = frames;
  const int is_board = frames > START_AT + 10 && is_panel(p, 89, 39) && is_panel(p, 89, 218);
  if (is_board && !board) {
    const int late = (int)(frames - began - ROUND) - (ended ? 0 : (int)(GO_ON_AT - PAUSE_AT));
    printf("round %d ends %d pictures late; ", ++ended, late);
    wrong_end |= late < 0 || late > 2;
    board_at = frames;
  }
  if (!is_board && board)
    began = frames - 1;
  board = is_board;
  if (board && ended == rounds && frames == board_at + SEEN(ended)) {
    result = look(p);
    if (getenv("SHOT")) { /* <file>: the picture, to look at */
      FILE *f = fopen(getenv("SHOT"), "wb");
      fprintf(f, "P6 %u %u 255\n", (unsigned)p->width, (unsigned)p->height);
      for (uint32_t y = 0; y < p->height; y++)
        for (uint32_t x = 0; x < p->width; x++)
          fwrite(p->pixels + y * p->stride + 4 * x, 1, 3, f);
      fclose(f);
    }
  }
  const int done = ended == rounds && !board && frames == began + NEXT;
  if (!done && ended <= rounds && frames < began + ROUND + 1500)
    return;
  printf("mean in play %.1f ms, slowest %.1f ms (picture %u), in play %.1f ms; the last board's picture %016llx\n  ", sum / count, most,
         (unsigned)most_at, most_play, (unsigned long long)result);
  if (wrong_end || ended < rounds)
    finish(0, "a round has another length");
  if (!done)
    finish(0, "the game does not begin again");
  if ((!strcmp(run, "one") && result != ONE_PICTURE) || (rounds == 3 && result != MATCH_PICTURE))
    finish(0, "the last board's picture is another one");
  finish(most <= SLOWEST, "the time of a picture");
}

void rt_nx_host_framebuffer(const uint8_t *rgba, uint32_t stride)
{
  (void)rgba;
  (void)stride;
  printf("picture %u did not come to the picture hook\n", (unsigned)++frames);
  exit(1);
}

#include "mallard.c"
