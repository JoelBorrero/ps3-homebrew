/* fjordrally_rules (ticket 062): Fjordrally's rules and screens, built for the host as the game has them. generate.sh puts
 * the source, the host's SDL.h and the game's files on the include path. Modelled players race against the computer's karts; scripted
 * pads go through the screens. The maths come from ports/fjordrally/host/maths.h, so the results are the same on every machine: the
 * ticket's checks also run it on a big-endian CPU.
 *   fjordrally_rules                             what the lane runs
 *   fjordrally_rules part <0 to 4>               a track's races (0 to 3) or the screens (4): one after the other, they print the same
 *   fjordrally_rules strength <races> <seed>     only how strong the levels are, with so many races on each track */
#define _XOPEN_SOURCE 700
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "SDL.h"

/* Upstream's files are not written for these warnings, and not all of the drawing is used here. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wmisleading-indentation"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#define main game_main
#include <main.c>
#undef main
#pragma GCC diagnostic pop

#include "romfs_root.h"

static int bad;
#define CHECK(ok, ...) \
  do { \
    if (!(ok)) { \
      bad++; \
      printf("wrong: " __VA_ARGS__); \
      printf("\n"); \
    } \
  } while (0)

/* ---- in place of SDL */

struct host_pad { int in; unsigned buttons; int axis[SDL_CONTROLLER_AXIS_TRIGGERRIGHT + 1]; };
static SDL_GameController pad[PADS];
static Uint32 clock_now = 5000;

int SDL_GameControllerGetAttached(SDL_GameController *p) { return p->in; }
int SDL_GameControllerGetButton(SDL_GameController *p, int button) { return p->in && p->buttons >> button & 1; }
int SDL_GameControllerGetAxis(SDL_GameController *p, int axis) { return p->in ? p->axis[axis] : 0; }
SDL_GameController *SDL_GameControllerOpen(int index) { return &pad[index]; }
Uint32 SDL_GetTicks(void) { return clock_now += 17; }

void *SDL_LoadFile(const char *name, size_t *size)
{
  char path[600];
  snprintf(path, sizeof path, "%s/%s", ROMFS_ROOT, name + strlen("romfs:/"));
  FILE *f = fopen(path, "rb");
  if (!f)
    return NULL;
  fseek(f, 0, SEEK_END);
  *size = ftell(f);
  rewind(f);
  void *data = malloc(*size);
  if (!data || fread(data, 1, *size, f) != *size)
    exit(1);
  fclose(f);
  return data;
}

/* ---- modelled players. They see the road late, wander, and forget their item for a while. */

typedef struct {
  const char *name;
  int late, wander, turbo, item, drift, start;
  float ahead;
} Person;
enum { SLOW, AVERAGE, GOOD, MODELS };
static const Person models[MODELS] = {
    {"slow", 11, 34, 0, 90, 0, 0, 11}, {"average", 9, 24, 1, 40, 0, 1, 12}, {"good", 7, 14, 1, 20, 1, 1, 13}};
static u32 model_rs;

static float model_random(void)
{
  model_rs ^= model_rs << 13;
  model_rs ^= model_rs >> 17;
  model_rs ^= model_rs << 5;
  return (model_rs & 0xffff) / 65536.f;
}

/* Kart 0's buttons in step n of a race. */
static void model_play(const Person *m, int n)
{
  static float seen[64], lane, lane_to;
  static int burning;
  const Kart *k = &K[0];
  int b = B_GAS;
  if (n == 0) {
    memset(seen, 0, sizeof seen);
    lane = lane_to = burning = 0;
  }
  if (rt < 0) {
    ctl[0] = (Ctl){m->start && rt > -38 ? B_GAS : 0, 0, 0};
    return;
  }
  if (n % 60 == 0)
    lane_to = (model_random() * 2 - 1) * m->wander;
  lane += (lane_to - lane) * .03f;
  float x, y;
  trackpos(k->idx + (int)(m->ahead + k->s * 1.6f), lane, &x, &y);
  seen[n & 63] = wrapa(atan2f(y - k->y, x - k->x) - k->a);
  const float off = seen[(n - m->late) & 63], steer = off > .10f ? 1 : off < -.10f ? -1 : 0;
  if (m->turbo && k->turbo > 70 && fabsf(curv[wrapi(k->idx + 16)]) < .35f)
    burning = 1;
  if (k->turbo < 5)
    burning = 0;
  if (burning)
    b |= B_TURBO;
  if (m->drift && ((fabsf(curv[wrapi(k->idx + 10)]) > .55f && k->s > 2.8f && steer != 0) ||
                   (k->drift && k->dch < 80 && fabsf(curv[wrapi(k->idx + 6)]) > .2f)))
    b |= B_DRIFT;
  if (k->item && !k->roll && model_random() < 1.f / m->item)
    b |= B_ITEM;
  ctl[0] = (Ctl){b, b & ~ctl[0].now, steer};
}

static void race_begin(int track, int level, int seed)
{
  track_load(track);
  rs = 1 + seed * 7919u + track * 31;
  model_rs = 77 + seed * 104729u + track;
  diff = level;
  players = 1;
  mode = MODE_SINGLE;
  auto_all = 0;
  pch[0] = seed % NCH;
  slot[0] = 0;
  memset(ctl, 0, sizeof ctl);
  race_init(track, 1, 8);
}

/* A whole race; the place of kart 0. */
static int race_run(const Person *m, int *steps)
{
  int n = 0;
  for (; n < 200 * 60 && !K[0].fin; n++) {
    if (m)
      model_play(m, n);
    race_step();
  }
  *steps = K[0].fin;
  return K[0].fin ? K[0].rank : NK;
}

/* All karts, as numbers: the same on both kinds of machine. */
static uint64_t race_state(void)
{
  uint64_t h = UINT64_C(14695981039346656037);
  for (int i = 0; i < nk; i++) {
    const Kart *k = &K[i];
    const float f[] = {k->x, k->y, k->a, k->s, k->kx, k->ky, k->slip, k->steer, k->vis, k->lane, k->turbo, k->zoom};
    const int n[] = {k->idx, k->prog, k->item, k->fin, k->rank, k->lapt, k->best, k->boost, k->dch};
    for (unsigned j = 0; j < sizeof f / sizeof f[0] + sizeof n / sizeof n[0]; j++) {
      u32 v;
      if (j < sizeof f / sizeof f[0])
        memcpy(&v, &f[j], 4);
      else
        v = n[j - sizeof f / sizeof f[0]];
      for (int b = 0; b < 32; b += 8)
        h = (h ^ (v >> b & 255)) * UINT64_C(1099511628211);
    }
  }
  return h ^ rs;
}

/* One race on each level, the slow player on EASY to the good one on HARD: the lane's limit is 10 s. strength() plays the others. */
static void races(int track)
{
  static const char *const levels[] = {"EASY", "NORMAL", "HARD"};
  printf("%s: %d places, %d things, line %.3f %.3f\n", tracks[track].name, N, nobjs, cx[N / 2], cy[N / 2]);
  for (int level = 0; level < 3; level++) {
    int steps;
    race_begin(track, level, 4 * level);
    const int place = race_run(&models[level], &steps);
    printf("%s, %s: place %d, %d steps, best lap %d; %016llx\n", levels[level], models[level].name, place, steps, K[0].best,
           (unsigned long long)race_state());
  }
  /* A kart whose pad is out has the level's speed: it wins no more often than a rival. */
  int won = 0;
  for (int seed = 0; seed < 2; seed++) {
    int steps;
    race_begin(track, seed & 1, seed);
    slot[0] = -1;
    won += race_run(NULL, &steps) == 1;
    CHECK(K[0].helped, "the computer drove, and the kart does not know it");
  }
  printf("without a pad: %d of 2 won\n", won);
  CHECK(won < 2, "a kart without its pad is too fast");
}

static void strength(int n, int seed)
{
  static const char *const levels[] = {"EASY", "NORMAL", "HARD"};
  for (int level = 0; level < 3; level++)
    for (int m = 0; m < MODELS; m++) {
      int first = 0, two = 0, track0 = 0;
      for (int track = 0; track < 4; track++)
        for (int i = 0; i < n; i++) {
          int steps;
          race_begin(track, level, seed * 1000 + i);
          const int place = race_run(&models[m], &steps);
          first += place == 1;
          two += place <= 2;
          track0 += track == 0 && place <= 2;
        }
      printf("%s %s won %d first-or-second %d on-the-first-track %d of %d\n", levels[level], models[m].name, first, two, track0, 4 * n);
    }
}

/* ---- the screens, with scripted pads */

enum { CROSS = 1u << SDL_CONTROLLER_BUTTON_A, CIRCLE = 1u << SDL_CONTROLLER_BUTTON_B, SELECT = 1u << SDL_CONTROLLER_BUTTON_BACK,
       START = 1u << SDL_CONTROLLER_BUTTON_START, UP = 1u << SDL_CONTROLLER_BUTTON_DPAD_UP, DOWN = 1u << SDL_CONTROLLER_BUTTON_DPAD_DOWN,
       LEFT = 1u << SDL_CONTROLLER_BUTTON_DPAD_LEFT, RIGHT = 1u << SDL_CONTROLLER_BUTTON_DPAD_RIGHT,
       SQUARE = 1u << SDL_CONTROLLER_BUTTON_X, TRIANGLE = 1u << SDL_CONTROLLER_BUTTON_Y,
       L1 = 1u << SDL_CONTROLLER_BUTTON_LEFTSHOULDER, R1 = 1u << SDL_CONTROLLER_BUTTON_RIGHTSHOULDER };

static void steps(int n)
{
  while (n--) {
    input_poll(st == ST_TITLE);
    update();
  }
}

static void press(int p, unsigned button)
{
  pad[p].buttons |= button;
  steps(1);
  pad[p].buttons &= ~button;
  steps(1);
}

/* Pads 0 to n - 1 are in, as players 1 to n. */
static void pads_in(int n)
{
  for (int i = 0; i < PADS; i++)
    pad[i] = (SDL_GameController){.in = i < n};
  for (int p = 0; p < 4; p++)
    slot[p] = -1;
}

static void title(int n, int row)
{
  to_title();
  pads_in(n);
  steps(2);
  for (int i = 0; i < row; i++)
    press(0, DOWN);
}

/* From the title into a race of n people; they take drivers 0 to n - 1. */
static void begin(int n, int how)
{
  title(n, 0);
  mode = how;
  trk = 0;
  press(0, CROSS);
  for (int p = 0; p < n; p++) {
    pch[p] = p;
    press(p, CROSS);
  }
  if (how != MODE_CUP)
    press(0, CROSS);
  CHECK(st == ST_RACE && players == n, "no race of %d: screen %d, players %d", n, st, players);
}

/* All karts are at the end of the last lap. */
static void finish_all(int at)
{
  for (int i = 0; i < nk; i++) {
    K[i].fin = at + i;
    K[i].best = at / 3;
    K[i].rank = i + 1;
  }
}

static void to_race_end(void)
{
  while (st == ST_RACE)
    steps(1);
}

/* Whether this text is in the picture at this place: writing it there once more changes nothing. */
static int shown(int x, int y, int size, u32 colour, const char *s)
{
  static u32 was[W * H];
  memcpy(was, fb, sizeof was);
  text(x, y, size, colour, s);
  const int same = !memcmp(was, fb, sizeof was);
  memcpy(fb, was, sizeof was);
  return same;
}

static int shown_middle(int y, int size, u32 colour, const char *s)
{
  return shown(W / 2 - textw(s, size) / 2, y, size, colour, s);
}

static void forget_records(void)
{
  memset(besttime, 0, sizeof besttime);
  memset(bestlap, 0, sizeof bestlap);
}

static void check_waits(void)
{
  begin(2, MODE_CUP);
  for (int race = 0; race < 4; race++) {
    int seen = 0;
    CHECK(st == ST_RACE && trk == race, "the cup's race %d is not there", race + 1);
    steps(5);
    rt = 3000;
    finish_all(2900);
    to_race_end();
    for (; st == ST_RESULT && seen < 500; seen++) { /* the second player still presses the accelerator */
      pad[1].buttons = seen / 10 & 1 ? CROSS : 0;
      steps(1);
    }
    CHECK(seen > 60 && seen < 100, "a result stays for %d steps while somebody presses Cross", seen);
  }
  CHECK(st == ST_CUPEND, "no end of the cup");
  for (int i = 0; i < 400; i++) {
    pad[1].buttons = i / 10 & 1 ? CROSS : 0;
    steps(1);
  }
  CHECK(st == ST_CUPEND, "Cross ends the cup's board");
  static const int points[NK] = {10, 8, 6, 5, 4, 3, 2, 1};
  for (int i = 0; i < NK; i++)
    CHECK(gained[i] == points[i] && pts[i] == 4 * points[i], "place %d gets %d points, and %d in a cup", i + 1, gained[i], pts[i]);
  /* Who has as many points as another one is before it when the last race was better. */
  int order[NK];
  pts[2] = pts[6] = 50;
  K[2].rank = 7;
  K[6].rank = 3;
  board_order(1, order);
  CHECK(order[0] == 6 && order[1] == 2 && order[2] == 0, "equal points: %d, %d, %d", order[0], order[1], order[2]);
  pad[1].buttons = 0;
  press(1, START);
  CHECK(st == ST_TITLE, "START does not end the cup's board");
  begin(1, MODE_CUP);
  for (int i = 0; i < NK; i++)
    CHECK(!pts[i], "a second cup begins with %d points", pts[i]);
  screen(ST_CUPEND);
  steps(100);
  press(0, START);
  CHECK(st == ST_CUPEND, "START ends the cup's board at once");
}

static void check_pads(void)
{
  begin(3, MODE_SINGLE);
  steps(300);
  pad[1].in = 0;
  steps(1);
  CHECK(st == ST_PAUSE && !pad_on(1) && pad_on(2), "a pad that is out does not pause the race");
  steps(50);
  CHECK(st == ST_PAUSE, "the pause goes away");
  press(0, CROSS);
  steps(120);
  CHECK(st == ST_RACE && K[1].helped && K[1].s > 1 && !K[0].helped, "the computer does not drive for the missing pad");
  pad[5].in = 1; /* another pad takes the place */
  steps(2);
  CHECK(slot[1] == 5 && slot[2] == 2, "a new pad is not in the empty place");
  /* What the computer drove, for a missing pad or as a rival, counts for no record; what a person drove does. */
  forget_records();
  rt = 3000;
  finish_all(2900);
  K[1].fin = 2000;
  K[1].best = 600;
  K[7].fin = 2500; /* a rival */
  K[7].best = 700;
  to_race_end();
  CHECK(besttime[0] == 2900 && bestlap[0] == 966, "the records are %d and %d", besttime[0], bestlap[0]);

  begin(2, MODE_SINGLE); /* one stands still */
  rt = 3000;
  K[0].fin = 3000;
  int n = 0;
  for (; st == ST_RACE && n < 9000; n++)
    steps(1);
  CHECK(n == 3601, "a race with one who stands still ends after %d steps", n);
  CHECK(st == ST_RESULT && !K[1].fin, "no result");

  begin(1, MODE_SINGLE);
  press(0, START);
  for (int i = 0; i < 3; i++)
    press(0, DOWN);
  CHECK(st == ST_PAUSE && psel == PAUSE_MENU, "the pause has no fourth row");
  press(0, START);
  CHECK(st == ST_RACE, "START does not go on from MAIN MENU");
  steps(300);
  press(0, START);
  press(0, DOWN);
  press(0, CROSS);
  CHECK(st == ST_RACE && rt < -230 && players == 1 && trk == 0 && nk == NK, "START AGAIN: screen %d, step %d", st, rt);
  press(0, START);
  press(0, DOWN);
  press(0, DOWN);
  music_on = 1;
  press(0, CROSS);
  CHECK(st == ST_PAUSE && !music_on, "MUSIC in the pause");
  press(0, CROSS);
  pad[0].buttons = START;
  steps(1);
  pad[0].buttons |= SELECT;
  steps(1);
  CHECK(quit, "START and SELECT do not leave the game");
  quit = 0;
  /* QUIT: also in a picture of two steps, and the PS menu's request stays while the title stands on it. */
  title(1, ROW_QUIT);
  steps(5);
  CHECK(!quit, "the title leaves the game by itself");
  quit = 1;
  steps(3);
  CHECK(quit, "the title on QUIT forgets that the game must end");
  quit = 0;
  pad[0].buttons = CROSS;
  steps(2);
  CHECK(quit, "QUIT does not leave the game in a picture of two steps");
  quit = 0;
}

static void check_buttons(void)
{
  static const struct { int axis, value, now; float steer; } sticks[] = {
      {SDL_CONTROLLER_AXIS_LEFTX, 32767, B_RIGHT, 1}, {SDL_CONTROLLER_AXIS_LEFTX, -32767, B_LEFT, -1},
      {SDL_CONTROLLER_AXIS_LEFTY, 32767, B_DOWN, 0}, {SDL_CONTROLLER_AXIS_LEFTY, -32767, B_UP, 0},
      {SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 32767, B_DRIFT, 0}, {SDL_CONTROLLER_AXIS_TRIGGERLEFT, 32767, B_TURBO, 0}};
  for (unsigned i = 0; i < sizeof sticks / sizeof sticks[0]; i++) {
    pads_in(1);
    pad[0].axis[sticks[i].axis] = sticks[i].value;
    input_poll(0);
    CHECK(ctl[0].now == sticks[i].now && ctl[0].steer == sticks[i].steer, "axis %d at %d: buttons %d, steering %.1f", sticks[i].axis,
          sticks[i].value, ctl[0].now, ctl[0].steer);
  }
  static const struct { unsigned button; int now; float steer; } buttons[] = {
      {CROSS, B_GAS, 0}, {SQUARE, B_BRAKE, 0}, {CIRCLE, B_ITEM, 0}, {TRIANGLE, B_TURBO, 0}, {L1, B_TURBO, 0}, {R1, B_DRIFT, 0},
      {START, B_START, 0}, {SELECT, B_SEL, 0}, {UP, B_UP, 0}, {DOWN, B_DOWN, 0}, {LEFT, B_LEFT, -1}, {RIGHT, B_RIGHT, 1}};
  for (unsigned i = 0; i < sizeof buttons / sizeof buttons[0]; i++) {
    pads_in(1);
    pad[0].buttons = buttons[i].button;
    input_poll(0);
    CHECK(ctl[0].now == buttons[i].now && ctl[0].steer == buttons[i].steer, "button %#x does %d, steering %.1f", buttons[i].button, ctl[0].now,
          ctl[0].steer);
  }
}

/* A record is stored in the step in which a person finishes, once, and is there when the race is left. */
static void check_record(void)
{
  forget_records();
  begin(2, MODE_SINGLE);
  steps(300);
  remove(KEPT);
  K[0].fin = rt;
  K[0].best = 400;
  const int time = K[0].fin;
  steps(1);
  press(1, START);
  press(1, UP);
  press(1, CROSS);
  CHECK(st == ST_TITLE, "MAIN MENU does not go to the title");
  CHECK(besttime[0] == time && bestlap[0] == 400, "a race that is left keeps %d and %d", besttime[0], bestlap[0]);
  /* One write for each finish, none for a worse one, and the result still has the news. */
  begin(2, MODE_SINGLE);
  steps(300);
  rt = 2000;
  besttime[0] = bestlap[0] = 2000;
  K[0].fin = 1900;
  K[0].best = 600;
  steps(1);
  CHECK(access(KEPT, F_OK) == 0, "a record is not written at the finish");
  remove(KEPT);
  K[1].fin = 1950;
  K[1].best = 650;
  to_race_end();
  CHECK(st == ST_RESULT && newrec && besttime[0] == 1900 && bestlap[0] == 600, "the result has record %d: %d, %d", newrec, besttime[0], bestlap[0]);
  CHECK(access(KEPT, F_OK) != 0, "a record is written again");
  /* A better lap in a worse time is written too. */
  begin(1, MODE_SINGLE);
  steps(300);
  rt = 2100;
  K[0].fin = 2000;
  K[0].best = 550;
  steps(1);
  forget_records();
  kept_load();
  CHECK(besttime[0] == 1900 && bestlap[0] == 550, "a better lap in a worse time: the file has %d and %d", besttime[0], bestlap[0]);
}

/* A pad that nobody plays with takes over from one that is out, with a button and after the pause; nobody loses one. */
static void check_spare(void)
{
  title(3, 0);
  mode = MODE_SINGLE;
  players = 2;
  press(0, CROSS);
  press(0, CROSS);
  press(1, CROSS);
  steps(JOIN_WAIT + 2);
  press(0, CROSS);
  CHECK(st == ST_RACE && players == 2, "no race of two with a third pad");
  steps(300);
  press(2, CROSS);
  press(0, START);
  press(2, DOWN);
  CHECK(st == ST_PAUSE && slot[0] == 0 && slot[1] == 1 && slot[2] == 2, "a spare pad takes a place that is not empty");
  press(0, START);
  pad[2].buttons = CROSS;
  pad[0].in = 0;
  steps(1);
  CHECK(st == ST_PAUSE && !pad_on(0), "a spare pad hides that another one is out");
  pad[2].buttons = 0;
  pad[0].in = 1;
  steps(1);
  CHECK(slot[0] == 0 && slot[2] == 2, "a pad that comes back before the spare one is used has no place");
  pad[0].in = 0;
  steps(1);
  press(2, CROSS); /* GO ON */
  CHECK(st == ST_RACE && slot[0] == 2 && slot[1] == 1 && !pad_on(2), "the spare pad does not take over: %d %d %d", slot[0], slot[1], slot[2]);
  steps(5);
  CHECK(st == ST_RACE && !away(&K[0]), "the computer still drives");
  pad[0].in = 1;
  press(0, CROSS);
  CHECK(slot[0] == 2 && slot[1] == 1 && slot[2] == 0, "the first pad takes its place away from the spare one");
  /* Also later in the race, but not on its result. */
  pad[1].in = 0;
  steps(1);
  press(2, START);
  CHECK(st == ST_RACE && !pad_on(1), "no race with a missing pad");
  steps(50);
  press(0, CROSS);
  CHECK(st == ST_RACE && slot[1] == 0 && slot[0] == 2, "the spare pad does not take over in the race");

  /* Who has finished needs no pad: nobody takes that place, and a pad in it is a spare one. */
  begin(2, MODE_SINGLE);
  steps(300);
  K[0].fin = rt;
  K[0].best = 400;
  pad[2].in = 1;
  steps(1);
  pad[0].in = 0;
  steps(1);
  press(2, CROSS);
  CHECK(st == ST_RACE && slot[0] == -1 && slot[2] == 2, "a spare pad takes the place of who has finished");
  pad[2].in = pad[1].in = 0;
  steps(1);
  pad[1].in = 1; /* it comes back, into the first place */
  steps(1);
  CHECK(st == ST_PAUSE && slot[0] == 1 && !pad_on(1), "the second pad is not in the first place: %d %d", slot[0], slot[1]);
  press(1, CROSS);
  CHECK(st == ST_RACE && slot[1] == 1 && !away(&K[1]), "the second player cannot drive from the place of who has finished");
  /* The button goes with the pad: held, it counts once, and only GO ON ends the pause. */
  pad[0].in = 1;
  steps(1);
  pad[1].in = 0;
  steps(1);
  pad[0].buttons = DOWN;
  steps(2);
  CHECK(st == ST_PAUSE && slot[1] == 0 && psel == PAUSE_AGAIN, "taking over with Down: screen %d, pad %d, row %d", st, slot[1], psel);
}

/* The minute after the first finish is for the people who still drive: a kart that the computer brings in does not begin it. */
static void check_minute(void)
{
  begin(2, MODE_SINGLE);
  steps(300);
  pad[1].in = 0;
  steps(1);
  press(0, CROSS);
  rt = 3000;
  K[1].fin = 2999;
  steps(5);
  rt += LAST_WAIT + 10;
  steps(5);
  CHECK(st == ST_RACE, "the computer's finish ends a person's race");
  pad[0].in = 0;
  steps(1);
  press(1, 0);
  CHECK(st == ST_PAUSE, "no pause without a pad");
  screen(ST_RACE);
  int n = 0;
  for (; st == ST_RACE && n < 9000; n++)
    steps(1);
  CHECK(st == ST_RESULT, "a race that the computer drives alone does not end");
}

/* Each player's view has that player's kart, and the signs, boards and screens have the right words. */
static void check_pictures(void)
{
  static u32 whole[W * H];
  char b[40];
  begin(4, MODE_SINGLE);
  steps(300);
  draw();
  memcpy(whole, fb, sizeof whole);
  for (int p = 0; p < 4; p++) {
    const int x = (p & 1) * 201, y = (p >> 1) * 121;
    snprintf(b, sizeof b, "P%d", p + 1);
    CHECK(shown(x + 8, y + 7, 1, player_colour[p], b), "view %d does not say %s", p + 1, b);
    draw_world((View){0, 0, 199, 119}, cam[p], p);
    int other = 0;
    for (int j = 30; j < 90; j++) /* between the signs */
      other += memcmp(whole + (y + j) * W + x, fb + j * W, 150 * sizeof(u32)) != 0;
    CHECK(!other && hypotf(cam[p].x - K[p].x, cam[p].y - K[p].y) < 150, "view %d is not player %d's: %d rows", p + 1, p + 1, other);
    memcpy(fb, whole, sizeof whole);
  }
  /* A result: a time for each that is in, and a line for the others. */
  rt = 3000;
  finish_all(2900);
  for (int i = 4; i < nk; i++)
    K[i].fin = 0;
  to_race_end();
  draw();
  for (int i = 0; i < 8; i++)
    CHECK(shown(180, 44 + i * 21, 1, PALE, i < 4 ? time_text(2900 + i) : "-:--.--"), "the result's row %d has another time", i + 1);
  /* After a single race: the same track again or another one, each with its own record. */
  steps(RESULT_WAIT);
  press(0, CROSS);
  CHECK(st == ST_TRACK && trk == 0, "a single race's result goes to screen %d", st);
  for (int i = 0; i < 4; i++) {
    besttime[i] = 2000 + 100 * i;
    bestlap[i] = 600 + 20 * i;
  }
  for (int i = 0; i < 4; i++) {
    draw();
    char c[40];
    snprintf(b, sizeof b, "BEST TIME %s", time_text(2000 + 100 * i));
    snprintf(c, sizeof c, "BEST LAP  %s", time_text(600 + 20 * i));
    CHECK(shown(16, H - 42, 1, WHITE, b) && shown(16, H - 30, 1, WHITE, c), "track %d shows another one's record", i + 1);
    press(0, RIGHT);
  }
  /* TIME TRIAL: one kart, on the third track. */
  begin(1, MODE_TIME);
  CHECK(nk == 1, "%d karts in TIME TRIAL", nk);
  press(0, START);
  press(0, UP);
  press(0, CROSS);
  press(0, CROSS);
  press(0, CROSS);
  trk = 2;
  press(0, CROSS);
  steps(300);
  draw();
  CHECK(shown(44, 29, 1, SAND, time_text(2200)), "the race shows another track's record");
  rt = 1900;
  K[0].fin = 1850;
  K[0].best = 610;
  to_race_end();
  CHECK(besttime[2] == 1850 && bestlap[2] == 610 && besttime[0] == 2000 && besttime[1] == 2100 && besttime[3] == 2300,
        "the third track's record: %d, %d, %d, %d", besttime[0], besttime[1], besttime[2], besttime[3]);
  draw();
  CHECK(shown_middle(60, 3, WHITE, time_text(1850)) && shown_middle(96, 1, PALE, "BEST LAP 0:10.16") && shown_middle(112, 1, PALE, "RECORD 0:30.83"),
        "the result of TIME TRIAL has other times");
}

static void check_drivers(void)
{
  title(3, 1);
  CHECK(players == 3, "PLAYERS is %d with 3 pads", players);
  press(0, RIGHT); /* 1 */
  press(0, UP);
  CHECK(players == 1, "PLAYERS cannot be set lower");
  mode = MODE_SINGLE;
  press(0, CROSS);
  press(0, CROSS);
  steps(60);
  CHECK(st == ST_CHAR && not_joined() == 1, "the driver screen does not wait for a pad that has not joined");
  press(2, CROSS); /* pad 2 before pad 1: it is the second player */
  CHECK(players == 2 && slot[1] == 2 && slot[2] == 1 && st == ST_CHAR, "a pad does not join as the next player");
  pch[1] = pch[0];
  press(2, CROSS);
  CHECK(!pready[1], "two people have the same driver");
  press(2, RIGHT);
  press(2, CROSS);
  CHECK(pready[1], "the second player cannot take a driver");
  steps(110);
  CHECK(st == ST_CHAR, "the driver screen waits too short");
  steps(20);
  CHECK(st == ST_TRACK, "the driver screen waits too long");
  press(0, CIRCLE);
  CHECK(st == ST_CHAR && !pready[0], "Circle does not go back to the drivers");
  pad[0].in = 0;
  steps(1);
  CHECK(players == 1 && slot[0] == 2, "a player whose pad is out stays on the driver screen");
  title(4, 0);
  mode = MODE_TIME;
  press(0, CROSS);
  press(1, CROSS);
  press(0, CROSS);
  CHECK(st == ST_TRACK && players == 1, "TIME TRIAL is not for one player at once");
  /* PLAYERS is as before: after Circle, and after MAIN MENU. */
  press(0, CIRCLE);
  press(0, CIRCLE);
  CHECK(st == ST_TITLE && players == 4, "PLAYERS is %d after Circle in TIME TRIAL", players);
  press(0, CROSS);
  press(0, CROSS);
  press(0, CROSS);
  CHECK(st == ST_RACE && players == 1, "no TIME TRIAL");
  press(0, START);
  press(0, UP);
  press(0, CROSS);
  CHECK(st == ST_TITLE && players == 4, "PLAYERS is %d after TIME TRIAL", players);
  /* The first pad goes out on the driver screen: the next one is the player. */
  press(0, CROSS);
  pad[0].in = 0;
  steps(1);
  press(1, CROSS);
  CHECK(st == ST_TRACK, "TIME TRIAL: the second pad is dead when the first one is out");
  /* Who comes into the first place like that has not chosen yet. */
  title(2, 0);
  mode = MODE_SINGLE;
  players = 1;
  press(0, CROSS);
  press(0, CROSS);
  CHECK(st == ST_CHAR && pready[0], "the first player is not ready");
  pad[0].in = 0;
  steps(1);
  CHECK(st == ST_CHAR && slot[0] == 1 && !pready[0], "who comes into the first place is ready at once");
  /* Who moves up keeps the driver. */
  title(3, 0);
  mode = MODE_SINGLE;
  press(0, CROSS);
  for (int p = 0; p < 3; p++)
    pch[p] = 5 + p;
  press(2, CROSS);
  pad[1].in = 0;
  steps(1);
  CHECK(players == 2 && slot[1] == 2 && pch[1] == 7 && pready[1] && pch[0] == 5, "who moves up has driver %d", pch[1]);
  /* Four on one driver: each name can be read. */
  title(4, 0);
  press(0, CROSS);
  for (int p = 0; p < 4; p++)
    pch[p] = 2;
  draw();
  for (int p = 0; p < 4; p++) {
    const char name[3] = {'P', '1' + p, 0};
    CHECK(shown(8 + 2 * 97 + 11, 28 + 11 + 9 * p, 1, player_colour[p], name), "%s cannot be read", name);
  }
}

static void check_start(void)
{
  static const struct { int level, from, boost, spin; } cases[] = {
      {0, -60, 1, 0}, {1, -60, 1, 0}, {0, -61, 0, 0}, {0, -240, 0, 0}, {1, -240, 0, 1}, {1, -150, 0, 0}, {2, -151, 0, 1}};
  for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; i++) {
    race_begin(0, cases[i].level, 1);
    while (rt < 0) {
      ctl[0] = (Ctl){rt >= cases[i].from ? B_GAS : 0, 0, 0};
      race_step();
    }
    CHECK((K[0].boost > 0) == cases[i].boost && (K[0].spin > 0) == cases[i].spin, "Cross from %d on level %d: boost %d, spin %d", cases[i].from,
          cases[i].level, K[0].boost, K[0].spin);
  }
  /* A lap counts once: not again after driving back over the line. */
  race_begin(0, 0, 1);
  rt = 0;
  K[0].idx = 2;
  K[0].prog = N + 2;
  K[0].ftime = 1;
  trackpos(2, 0, &K[0].x, &K[0].y);
  K[0].a = ca[2];
  int back = 0;
  for (int i = 0; i < 400; i++) {
    back |= K[0].prog < N;
    ctl[0] = (Ctl){i / 100 & 1 ? B_GAS : B_BRAKE, 0, 0};
    race_step();
  }
  CHECK(back && K[0].prog >= N && !K[0].best, "a lap counts again after driving back over the line: %d, %d of %d, %d", back, K[0].prog, N, K[0].best);
}

static void kept_is(const char *text, int t0, int l0, int music, int level)
{
  FILE *f = fopen(KEPT, "w");
  if (!f)
    exit(1);
  fputs(text, f);
  fclose(f);
  memset(besttime, 0, sizeof besttime);
  memset(bestlap, 0, sizeof bestlap);
  music_on = 1;
  diff = 0;
  kept_load();
  CHECK(besttime[0] == t0 && bestlap[0] == l0 && music_on == music && diff == level, "'%s' is read as %d %d %d %d", text, besttime[0],
        bestlap[0], music_on, diff);
}

static void check_kept(void)
{
  kept_is("3000 900\n0 0\n0 0\n0 0\n0\n2\n", 3000, 900, 0, 2);
  kept_is("1 1\n0 0\n0 0\n0 0\n1\n1\n", 0, 0, 1, 1);
  kept_is("1199 900\n", 0, 0, 1, 0);
  kept_is("1200 300\n", 1200, 300, 1, 0);
  kept_is("3000 299\n", 0, 0, 1, 0);
  kept_is("3000 3001\n", 0, 0, 1, 0);
  kept_is("99999999999999999999 900\n0 0\n0 0\n0 0\n7\n-1\n", 0, 0, 1, 0);
  kept_is("", 0, 0, 1, 0);
  kept_is("3000", 0, 0, 1, 0);
  kept_is("a b\nc\n\n\n\n\n", 0, 0, 1, 0);
  for (int i = 0; i < 4; i++) {
    besttime[i] = 2000 + i;
    bestlap[i] = 600 + i;
  }
  music_on = 0;
  diff = 1;
  kept_save();
  memset(besttime, 0, sizeof besttime);
  music_on = 1;
  diff = 0;
  kept_load();
  CHECK(besttime[3] == 2003 && bestlap[3] == 603 && !music_on && diff == 1, "what is saved does not come back");
  remove(KEPT);
  title(1, 2);
  press(0, RIGHT);
  press(0, DOWN);
  press(0, CROSS);
  diff = music_on = 0;
  kept_load();
  CHECK(diff == 2 && music_on == 1, "a choice on the title is not kept: %d %d", diff, music_on);
}

static void check_luck(void)
{
  begin(1, MODE_SINGLE);
  const u32 first = rs;
  start_race();
  CHECK(rs != first, "the second race on a track has the first one's luck");
}

static int voices(void)
{
  int n = 0;
  for (int k = 0; k < 24; k++)
    n += vox[k].t < vox[k].len;
  return n;
}

static void check_sound(void)
{
  /* The last lap's tune goes on at the same place, and another tune begins at its own beginning. */
  music_on = 1;
  play_song(0);
  play_song(2);
  static int16_t out[2 * BLOCK];
  for (int i = 0; i < 30 * RATE; i += BLOCK)
    mix_audio(out, BLOCK);
  music_fast();
  const Tune *slow = &tunes[0][2], *fast = &tunes[1][2];
  const double was = (double)slow->at / slow->count, is = (double)fast->at / fast->count;
  CHECK(song_fast && slow->at / RATE >= 29 && fabs(was - is) < 1.01 * MARK / fast->count, "the last lap's tune begins at %.3f, not %.3f", is, was);
  play_song(0);
  CHECK(!song_fast && !tunes[0][0].at, "the title's tune does not begin at its beginning");
  /* The motors are silent in a pause. */
  begin(2, MODE_SINGLE);
  steps(300);
  CHECK(eng[0].v > 0 && eng[1].v > 0, "the motors are silent in a race");
  press(0, START);
  CHECK(st == ST_PAUSE && eng[0].v == 0 && eng[1].v == 0, "a motor goes on in the pause");
  /* One effect from two karts in one step sounds once. */
  memset(vox, 0, sizeof vox);
  sfx(S_BOOST, .5f);
  const int one = voices();
  sfx(S_BOOST, 1);
  CHECK(one == 3 && voices() == one && vox[0].vol > .7f, "the same effect sounds twice: %d and %d voices", one, voices());
}

static void screens(void)
{
  check_waits();
  check_pads();
  check_buttons();
  check_record();
  check_spare();
  check_minute();
  check_pictures();
  check_drivers();
  check_start();
  check_kept();
  check_luck();
  check_sound();
  printf("screens: %s\n", bad ? "wrong" : "right");
}

static void no_progress(int done, int all)
{
  (void)done, (void)all;
}

int main(int argc, char **argv)
{
  char dir[300];
  const char *tmp = getenv("TMPDIR");
  snprintf(dir, sizeof dir, "%s/fjordrally.XXXXXX", tmp && *tmp ? tmp : "/tmp");
  if (!mkdtemp(dir) || chdir(dir) != 0) /* the game saves in the folder it runs in */
    return 1;
  sprites_load();
  tracks_load(no_progress);
  songs_load();
  audio_init();
  shadows_init();
  pads_scan();
  if (argc == 4 && !strcmp(argv[1], "strength")) {
    strength(atoi(argv[2]), atoi(argv[3]));
  } else {
    const int part = argc == 3 && !strcmp(argv[1], "part") ? atoi(argv[2]) : -1;
    for (int track = 0; track < 4; track++)
      if (part < 0 || part == track) {
        track_load(track);
        races(track);
      }
    if (part < 0 || part == 4)
      screens();
  }
  remove(KEPT);
  if (chdir("/") != 0 || rmdir(dir) != 0) {
    printf("wrong: %s is not empty\n", dir);
    bad++;
  }
  return bad != 0;
}
