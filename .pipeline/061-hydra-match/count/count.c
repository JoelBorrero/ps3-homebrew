/* The whole rounds and the speed check of tickets 060 and 061: plays Hydra Harmonics, translated with recomp.py --count, on the host and
 * estimates how long each picture's work takes on a PS3, by 040's method at its high end (docs/starfall.md, "Cost"). Built by checks.sh
 * with -DRT_COUNTING=1, from a copy of translator/ with pixels.patch, whose px_n counts the renderer's pixels.
 *   ROMFS=<folder> RUN=<easy, normal, hard, four or match> ./count
 * - easy, normal, hard: a single round with one player on that level, who bites all the time. four: four of them on HARD.
 * - match: a match of 3 rounds with two of them on NORMAL.
 * All play from the title through their rounds, with a pause in the first one, to the last board, and begin again. It prints one line. It
 * fails when a round does not end with the tune (with up to 240 steps for a last swap), when the last board of easy or match is not the
 * picture that EASY_PICTURE or MATCH_PICTURE stands for (SHOT=<file> writes it, 320x240, as PPM), when the game does not begin again, when a
 * picture after the first is over 12.5 ms, or when the mean in play is over 7.0 ms.
 * RUN=stop shows only 5 pictures, for the files that are missing or wrong. */
#define RT_NX_HOST_HOOKS
#define RT_NX_HOST_FRAMEBUFFER
#define RT_SDL_HOST_PAD
#define RT_SDL_HOST_AUDIO
#define RT_SDL_HOST_FILES
#define RT_SDL_HOST_PICTURE
#include "translator/runtime/runtime.c"

#include "apps/sdlrender/source/romfs.h"
#include "ports/hydra/score.h"
#include "tests/switch-host/xlat_sdlaudio/audio.h"

#define MEAN 7.0
#define SLOWEST 12.5
#define START_AT 180u           /* the round begins: Cross in HOW TO PLAY */
#define PAUSE_AT 2000u
#define GO_ON_AT 2060u
#define NEXT 400u               /* pictures after the last board, of the round that comes then */

/* The hash of the lower part of the board that shows points: only that board has it. */
#define BOARD_LOOK UINT64_C(0x308939bebb11e9f4)

/* The tune's length in pictures. */
static uint32_t tune(void)
{
  uint32_t n = 0;
  for (int b = 0; b < BEATS; b++)
    n += beat_samples(b);
  return (uint32_t)((uint64_t)n * 60 / SCORE_RATE);
}

/* The hashes of whole pictures with the last board of RUN=easy and of RUN=match, when the names, points and buttons are there: the order,
 * the names, the star, and who grins. Another tune or other rules change them: look at the picture, then take the number that the run prints. */
#define EASY_PICTURE UINT64_C(0xedae07bff8ae1995)
#define MATCH_PICTURE UINT64_C(0x5473745f112f44bd)
/* Pictures after a board began: when it is hashed, and when somebody goes on. The next board of a match comes after 140 more. */
#define SEEN(round) (rounds == 1 ? 200u : (round) < rounds ? 340u : 480u)
#define GO_ON(round) (SEEN(round) + 50u)

static uint32_t frames;
static int rounds = 1, ended;   /* of the match; how many have ended */
static uint32_t began, board_at;        /* when this round began, and the last board */
static int board;               /* it is there */
static const char *run;

int rt_sdl_host_pad(int index, rt_sdl_pad *pad)
{
  enum { CROSS = 1, START = 10, UP = 13, RIGHT = 14, DOWN = 15 };
  const uint32_t n = frames;
  if (!run) {
    run = getenv("RUN");
    rounds = strcmp(run, "match") ? 1 : 3;
  }
  const int people = !strcmp(run, "four") ? 4 : rounds == 3 ? 2 : 1;
  const int level = !strcmp(run, "easy") ? 0 : !strcmp(run, "normal") || rounds == 3 ? 1 : 2;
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
    PRESS(PAUSE_AT, START);
    PRESS(GO_ON_AT, START);
    if (board)
      PRESS(board_at + GO_ON(ended), START);
  } else {
    PRESS(80 + 8 * (unsigned)index, CROSS);
  }
  if (index == 0)
    PRESS(START_AT, CROSS);
  if (n > START_AT + 60 && !board) {
    const uint32_t m = n + 23 * (unsigned)index;
    if (m / 50 % 3 < 2)
      pad->buttons |= 1u << (m / 50 % 3 ? DOWN : UP);
    if (m % 6 < 3)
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
 * when it is copied, 30 when it is clear, 57 when it is blended or coloured, and 100 more for each one that is turned back into its
 * picture (an estimate: 20 steps with doubles, four changes between them and whole numbers, two divisions); 4 clock cycles an
 * instruction. *turned is the part of SDL_RenderCopyEx's own work. */
static double total(double *turned)
{
  static const double pixel[8] = {14, 30, 57, 57, 57, 1.4, 57, 100};
  double ppu = 143.0 * (double)rt_count_dispatches;
  for (unsigned i = 0; i < rt_count_nobjects; i++)
    ppu += 5.64 * (double)rt_guest_insns[i];
  for (unsigned i = 0; i < rt_count_ncalls; i++)
    ppu += 50.0 * (double)rt_count_calls[i];
  for (int i = 0; i < 8; i++)
    ppu += pixel[i] * (double)px_n[i];
  *turned = pixel[7] * (double)px_n[7] * 4 / 3.2e6;
  return ppu * 4 / 3.2e6;
}

static uint64_t look(const rt_sdl_picture *p, uint32_t x0, uint32_t y0, uint32_t x1, uint32_t y1)
{
  uint64_t h = UINT64_C(14695981039346656037);
  for (uint32_t y = y0; y < y1; y++)
    for (uint32_t x = x0 * 4; x < x1 * 4; x++)
      h = (h ^ p->pixels[y * p->stride + x]) * UINT64_C(1099511628211);
  return h;
}

static void finish(int ok, const char *why)
{
  printf("%s: %s\n", ok ? "PASS" : "FAIL", why);
  fflush(stdout);
  _exit(!ok);
}

void rt_sdl_host_picture(const rt_sdl_picture *p)
{
  static double was, was_turned, sum, most, most_play, most_turned, turned;
  static uint32_t most_at, count;
  static uint64_t result;
  static int wrong_end;
  double t;
  const double now = total(&t), ms = now - was, ms_turned = t - was_turned;
  was = now, was_turned = t;
  if (++frames == 1) {
    printf("%s: loading %.0f ms; ", run ? run : "", ms);
    return;
  }
  if (!strcmp(run, "stop") && frames == 5)
    finish(1, "it started");
  if (ms > most)
    most = ms, most_at = frames;
  if (frames > START_AT + 2 && !board && ended < rounds && !(frames > PAUSE_AT && frames < GO_ON_AT + 3)) {
    sum += ms, turned += ms_turned, count++;
    if (frames > began + 120 && ms > most_play)
      most_play = ms;
    if (ms_turned > most_turned)
      most_turned = ms_turned;
  }
  if (frames == START_AT)
    began = frames;
  const uint64_t l = look(p, 204, 136, 312, 149);
  const int is_board = frames > START_AT && l == BOARD_LOOK;
  if (getenv("SHOT") && frames == START_AT + GO_ON_AT - PAUSE_AT + tune() + 100) /* to find BOARD_LOOK again */
    printf("board %016llx; ", (unsigned long long)l);
  if (is_board && !board) {
    const int late = (int)(frames - began - tune()) - (ended ? 0 : (int)(GO_ON_AT - PAUSE_AT));
    printf("round %d ends %d pictures after the tune; ", ++ended, late);
    wrong_end |= late < -10 || late > 250;
    board_at = frames;
  }
  if (!is_board && board)
    began = frames;
  board = is_board;
  if (board && ended == rounds && frames == board_at + SEEN(ended)) {
    result = look(p, 0, 0, p->width, p->height);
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
  if (!done && ended <= rounds && frames < began + tune() + 1500)
    return;
  printf("mean in play %.1f ms, slowest %.1f ms (picture %u), in play %.1f ms; turning: mean %.2f, most %.2f ms; the last board's picture %016llx\n  ",
         sum / count, most, (unsigned)most_at, most_play, turned / count, most_turned, (unsigned long long)result);
  if (wrong_end || ended < rounds)
    finish(0, "a round does not end with the tune");
  if (!done)
    finish(0, "the game does not begin again");
  if ((!strcmp(run, "easy") && result != EASY_PICTURE) || (rounds == 3 && result != MATCH_PICTURE))
    finish(0, "the last board's picture is another one");
  finish(most <= SLOWEST && sum / count <= MEAN, "the time of a picture");
}

void rt_nx_host_framebuffer(const uint8_t *rgba, uint32_t stride)
{
  (void)rgba;
  (void)stride;
  printf("picture %u did not come to the picture hook\n", (unsigned)++frames);
  exit(1);
}

#include "hydra.c"
