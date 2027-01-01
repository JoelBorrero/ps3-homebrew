/* The menus, the pause, the results, what is kept, and the main loop (ticket 062), in place of the second half of upstream's main.c.
 * The screens are upstream's, in English; README.md lists what is new. update() is one step, 60 a second; draw() is the picture. */
#ifndef FJORDRALLY_SCREENS_H
#define FJORDRALLY_SCREENS_H

enum { ST_TITLE, ST_CHAR, ST_TRACK, ST_RACE, ST_PAUSE, ST_RESULT, ST_CUPEND, ST_HELP };
enum { ROW_RACE, ROW_PLAYERS, ROW_RIVALS, ROW_MUSIC, ROW_HELP, ROW_QUIT, ROWS };
enum { PAUSE_GO_ON, PAUSE_AGAIN, PAUSE_MUSIC, PAUSE_MENU, PAUSE_ROWS };
#define RESULT_WAIT 60   /* steps before a result takes a button: the accelerator is still being pressed */
#define CUPEND_WAIT 180
#define JOIN_WAIT 120    /* how long the driver screen waits for a pad that has not joined */
#define LAST_WAIT 3600   /* how long a race goes on after the first person's finish */

static int st = ST_TITLE, sel, psel, endt, quit, tick, newrec;
static int waited;       /* steps on this result, or with everybody ready on the driver screen */
static int had_pad[4];   /* who had a pad in the last step of the race */
static int over[4];      /* who has finished: 1 when the computer brought the kart in, 2 when the person did */
static int people = 1;   /* PLAYERS as the title has it: TIME TRIAL is for one, and leaves it alone */

/* ---- what is kept: for each track the best time and lap in steps, then the music, then the level, in a file of the program's saves.
 * The runtime writes the file at fclose, whole and beside the old one: when that fails, the old one stays. */

#define KEPT "fjordrally.txt"

static void kept_load(void)
{
  int v[10] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 0};
  FILE *f = fopen(KEPT, "r");
  if (!f)
    return;
  char line[64];
  for (int i = 0; i < 6 && fgets(line, sizeof line, f); i++) {
    char *end;
    const long a = strtol(line, &end, 10), b = end != line && i < 4 ? strtol(end, NULL, 10) : 0;
    if (i < 4 && a >= 20 * 60 && a < 1000000 && b >= 5 * 60 && b <= a) { /* no race is under 20 s and no lap under 5 s */
      v[2 * i] = a;
      v[2 * i + 1] = b;
    }
    if (i >= 4 && end != line && a >= 0 && a <= (i == 4 ? 1 : 2))
      v[4 + i] = a;
  }
  fclose(f);
  for (int i = 0; i < 4; i++) {
    besttime[i] = v[2 * i];
    bestlap[i] = v[2 * i + 1];
  }
  music_on = v[8];
  diff = v[9];
}

static void kept_save(void)
{
  FILE *f = fopen(KEPT, "w");
  if (!f)
    return;
  for (int i = 0; i < 4; i++)
    fprintf(f, "%d %d\n", besttime[i], bestlap[i]);
  fprintf(f, "%d\n%d\n", music_on, diff);
  fclose(f);
}

static void music_switch(void)
{
  music_on = !music_on;
  kept_save();
}

static void level_change(int by)
{
  diff = (diff + by + 3) % 3;
  kept_save();
}

/* ---- from one screen to the next */

static void screen(int to)
{
  st = to;
  waited = 0;
}

/* Upstream's random numbers begin anew with each track. The clock makes the next race on it another one. */
static void luck(void)
{
  rs ^= SDL_GetTicks() * 2654435761u;
  if (!rs)
    rs = 1;
}

/* The race behind the title: the computer drives all. */
static void demo(void)
{
  const int m = mode;
  mode = MODE_SINGLE;
  auto_all = 1;
  luck();
  const int t = rnd() % 4;
  track_load(t);
  luck();
  race_init(t, 1, 8);
  mode = m;
  rt = 0;
  for (int i = 0; i < nk; i++)
    K[i].aiw = 200;
  cam_follow(0, 1);
  play_song(0);
}

static void start_race(void)
{
  auto_all = 0;
  track_load(trk);
  luck();
  race_init(trk, players, mode == MODE_TIME ? 1 : 8);
  for (int i = 0; i < players; i++) {
    cam_follow(i, 1);
    had_pad[i] = 1;
    over[i] = 0;
  }
  play_song(T->song);
  endt = 0;
  newrec = 0;
  screen(ST_RACE);
}

static void title_on(void)
{
  screen(ST_TITLE);
  if (mode == MODE_TIME)
    players = people;
}

static void to_title(void)
{
  title_on();
  sel = 0;
  demo();
}

static void to_drivers(void)
{
  screen(ST_CHAR);
  memset(pready, 0, sizeof pready);
}

static void to_tracks(void)
{
  screen(ST_TRACK);
  auto_all = 1;
  track_load(trk);
  nk = 0;
  memset(shots, 0, sizeof shots);
  memset(parts, 0, sizeof parts);
}

/* A person's kart has just finished: its time and lap are kept at once, whatever happens to the race afterwards. */
static int record(int i)
{
  const Kart *k = &K[i];
  int better = 0;
  if (k->helped) /* the computer drove a part of it */
    return 0;
  if (!besttime[trk] || k->fin < besttime[trk]) {
    besttime[trk] = k->fin;
    better = newrec = 1;
  }
  if (!bestlap[trk] || k->best < bestlap[trk]) {
    bestlap[trk] = k->best;
    better = 1;
  }
  return better;
}

static void finish_race(void)
{
  static const int points[NK] = {10, 8, 6, 5, 4, 3, 2, 1};
  screen(ST_RESULT);
  for (int i = 0; i < nk; i++) {
    gained[i] = points[K[i].rank - 1];
    if (mode == MODE_CUP)
      pts[i] += gained[i];
  }
  play_song(0);
#ifdef FJ_DRIVE /* only for the ticket's counted races: count.c learns from this file that the race is over */
  FILE *f = fopen("race-over", "w");
  if (f) {
    fputs("1", f);
    fclose(f);
  }
#endif
}

/* ---- the sound of the motors: upstream's, with four gears; light drivers have a higher one */
static void engines(void)
{
  if (!adev)
    return;
  SDL_LockAudioDevice(adev);
  music_gain = st == ST_PAUSE ? .35f : st == ST_RACE ? .85f : 1;
  for (int i = 0; i < 4; i++) {
    const Kart *k = &K[i];
    Engine *e = &eng[i];
    const float vol = .21f / sqrtf(players);
    e->v = e->skid = e->rough = 0;
    if (st != ST_RACE || i >= players || k->resp)
      continue;
    const float gas = away(k) || ctl[i].now & B_GAS ? 1 : 0;
    const float g = rt < 0 ? gas * (.2f + .03f * (rt & 3)) : fabsf(k->s) / VMAX, q = g * 3.7f;
    const int gear = q > 3 ? 3 : (int)q, on = surf(k->x, k->y);
    e->f = (44 + gear * 8 + (q - gear) * 34 + (k->boost ? 14 : 0)) * (1 + (chars[k->ch].acc - .0155f) * 36);
    e->load = clampf(.25f + gas * .4f + g * .25f + (k->boost ? .3f : 0), 0, 1);
    e->v = vol * (.55f + .45f * e->load);
    e->pan = players == 1 ? 0 : players == 2 ? (i ? .35f : -.35f) : i & 1 ? .45f : -.45f;
    if (k->drift && k->hop < 4 && on != M_ICE)
      e->skid = vol * 1.15f;
    if (k->spin)
      e->skid = vol * 1.4f;
    if (!k->ski && g > .12f && (on == M_OUT || on == M_ROUGH || on == M_SHORE))
      e->rough = 1.7f * vol * clampf(g * 1.6f, 0, 1);
  }
  SDL_UnlockAudioDevice(adev);
}

/* ---- a step of each screen. e: the buttons that somebody pressed in it */

static int moved(int e, int *row, int rows)
{
  const int was = *row;
  if (e & B_UP)
    *row = (*row + rows - 1) % rows;
  if (e & B_DOWN)
    *row = (*row + 1) % rows;
  if (was != *row)
    sfx(S_MOVE, 1);
  return was != *row;
}

static void title_step(int e)
{
  static int had;
  const int most = npads ? npads : 1;
  if (npads != had) { /* PLAYERS follows the pads */
    players = most;
    had = npads;
  }
  race_step();
  cam_follow(0, 0);
  if (rt > LAST_WAIT)
    demo();
  moved(e, &sel, ROWS);
  const int by = (e & B_RIGHT ? 1 : 0) - (e & B_LEFT ? 1 : 0), ok = e & B_OK;
  if (by && sel <= ROW_MUSIC)
    sfx(S_MOVE, 1);
  if (ok)
    sfx(S_OK, 1);
  switch (sel) {
  case ROW_RACE:
    mode = (mode + by + 3) % 3;
    if (ok) {
      people = players;
      if (mode == MODE_TIME)
        players = 1;
      to_drivers();
    }
    break;
  case ROW_PLAYERS:
    if (by || ok)
      players = (players - 1 + (by ? by : 1) + most) % most + 1;
    break;
  case ROW_RIVALS:
    if (by || ok)
      level_change(by ? by : 1);
    break;
  case ROW_MUSIC:
    if (by || ok)
      music_switch();
    break;
  case ROW_HELP:
    if (ok)
      screen(ST_HELP);
    break;
  default:
    if (ok)
      quit = 1;
  }
}

/* The first pad that is in and has not joined, or -1. One player is alone against the clock. */
static int not_joined(void)
{
  for (int p = players; p < 4 && mode != MODE_TIME; p++)
    if (pad_on(p))
      return p;
  return -1;
}

/* A player whose pad is out leaves the driver screen, and those behind move up. One is always there, with the first pad that is in. */
static void drivers_leave(void)
{
  for (int p = 0; p < players && players > 1; p++)
    if (!pad_on(p)) {
      const int driver = pch[p];
      for (int q = p; q < 3; q++) {
        slots_swap(q, q + 1);
        pch[q] = pch[q + 1];
        pready[q] = pready[q + 1];
      }
      pch[3] = driver;
      pready[3] = 0;
      players--;
      p--;
    }
  for (int q = 1; q < 4 && !pad_on(0); q++)
    if (pad_on(q)) {
      slots_swap(0, q);
      pready[0] = 0;
    }
}

static void drivers_join(void)
{
  for (int p = players; p < 4 && mode != MODE_TIME; p++)
    if (ctl[p].edge & B_GAS) {
      slots_swap(p, players);
      ctl[players].edge = 0;
      pready[players] = 0;
      players++;
      waited = 0;
      sfx(S_OK, 1);
    }
}

static void drivers_step(void)
{
  drivers_leave();
  drivers_join();
  int all = 1;
  for (int p = 0; p < players; p++) {
    const int e = ctl[p].edge;
    if (pready[p]) {
      if (e & B_BACK) {
        pready[p] = 0;
        all = 0;
      }
      continue;
    }
    all = 0;
    int c = pch[p];
    if (e & B_LEFT)
      c = (c & 4) | ((c + 3) & 3);
    if (e & B_RIGHT)
      c = (c & 4) | ((c + 1) & 3);
    if (e & (B_UP | B_DOWN))
      c ^= 4;
    if (c != pch[p]) {
      pch[p] = c;
      sfx(S_MOVE, 1);
    }
    if (e & B_OK) {
      int taken = 0;
      for (int q = 0; q < players; q++)
        taken |= q != p && pready[q] && pch[q] == c;
      pready[p] = !taken;
      sfx(taken ? S_BUMP : S_OK, 1);
    } else if (e & B_BACK) {
      sfx(S_BACK, 1);
      title_on();
      return;
    }
  }
  waited = all ? waited + 1 : 0;
  if (!all || (not_joined() >= 0 && waited <= JOIN_WAIT))
    return;
  if (mode == MODE_CUP) {
    cuprace = 0;
    trk = 0;
    memset(pts, 0, sizeof pts);
    start_race();
  } else {
    to_tracks();
  }
}

static void tracks_step(int e)
{
  const int was = trk;
  if (e & (B_LEFT | B_UP))
    trk = (trk + 3) & 3;
  if (e & (B_RIGHT | B_DOWN))
    trk = (trk + 1) & 3;
  if (trk != was) {
    sfx(S_MOVE, 1);
    track_load(trk);
  }
  rt++;
  if (e & B_OK) {
    sfx(S_OK, 1);
    start_race();
  } else if (e & B_BACK) {
    sfx(S_BACK, 1);
    demo();
    to_drivers();
  }
}

static void pause_on(void)
{
  screen(ST_PAUSE);
  psel = PAUSE_GO_ON;
  sfx(S_MOVE, 1);
}

/* A pad that nobody plays with, or whose player has finished, takes the place of a player whose pad is out, with its first button. Until
 * then that one can come back, and the race has paused first. */
static void spare_pad(void)
{
  for (int p = 0; p < players; p++)
    for (int q = 0; q < 4 && !pad_on(p) && !K[p].fin && (st == ST_PAUSE || !had_pad[p]); q++)
      if ((q >= players || K[q].fin) && ctl[q].edge)
        slots_swap(p, q);
}

static void race_screen_step(int e)
{
  spare_pad();
  race_step();
  int all = 1, first = 0, lost = 0, better = 0;
  for (int i = 0; i < players; i++) {
    const int f = K[i].fin;
    cam_follow(i, 0);
    all &= f != 0;
    if (f && !over[i]) {
      over[i] = pad_on(i) ? 2 : 1;
      better |= record(i);
    }
    if (over[i] == 2 && (!first || f < first))
      first = f;
    lost |= had_pad[i] && !pad_on(i) && !f;
    had_pad[i] = pad_on(i);
  }
  if (better)
    kept_save();
  /* With others waiting, a race ends a minute after the first person's finish. A kart that the computer brings in does not count. */
  if ((all && ++endt > 240) || (first && !all && rt - first > LAST_WAIT))
    finish_race();
  else if (lost || e & B_START)
    pause_on();
}

static void pause_step(int e)
{
  spare_pad();
  moved(e, &psel, PAUSE_ROWS);
  if (e & (B_START | B_BACK)) {
    screen(ST_RACE);
  } else if (e & (B_LEFT | B_RIGHT) && psel == PAUSE_MUSIC) {
    sfx(S_MOVE, 1);
    music_switch();
  } else if (e & B_GAS) {
    sfx(S_OK, 1);
    if (psel == PAUSE_GO_ON)
      screen(ST_RACE);
    else if (psel == PAUSE_AGAIN)
      start_race();
    else if (psel == PAUSE_MUSIC)
      music_switch();
    else
      to_title();
  }
}

static void result_step(int e)
{
  if (++waited <= RESULT_WAIT)
    return;
  if (e & B_OK) {
    sfx(S_OK, 1);
    if (mode != MODE_CUP) {
      to_tracks();
    } else if (++cuprace < 4) {
      trk = cuprace;
      start_race();
    } else {
      screen(ST_CUPEND);
      sfx(S_WIN, 1);
    }
  } else if (e & B_BACK && mode != MODE_CUP) {
    to_title();
  }
}

static void update(void)
{
  tick++;
  int e = 0;
  for (int i = 0; i < 4; i++) {
    e |= ctl[i].edge;
    if ((ctl[i].now & B_START) && (ctl[i].now & B_SEL)) {
      quit = 1;
      return;
    }
  }
  switch (st) {
  case ST_TITLE: title_step(e); break;
  case ST_CHAR: drivers_step(); break;
  case ST_TRACK: tracks_step(e); break;
  case ST_RACE: race_screen_step(e); break;
  case ST_PAUSE: pause_step(e); break;
  case ST_RESULT: result_step(e); break;
  case ST_CUPEND:
    if (++waited > CUPEND_WAIT && e & B_START)
      to_title();
    break;
  default: /* HOW TO PLAY: any button */
    if (e) {
      sfx(S_OK, 1);
      screen(ST_TITLE);
    }
  }
  engines();
}

/* ---- the pictures */

#define GOLD 0xffffd23e
#define PALE 0xffc8d8ea
#define SAND 0xffb8c8e0
#define SKY 0xffffe08a
#define NAVY 0xff0e1730
#define RED 0xffe8483c
#define WHITE 0xffffffff

static void panel(int x, int y, int w, int h)
{
  rect_a(x, y, w, h, NAVY, 205);
  frame(x, y, w, h, 0xffe8a030);
}

/* The menus' ground, with a panel on it if there is one: panel()'s, but copied, because the ground repeats. */
static void backdrop(int x, int y, int w, int h)
{
  static u32 row[2][W + 32];
  if (!row[0][0]) {
    for (int i = 0; i < W + 32; i++)
      row[0][i] = i & 16 ? 0xff1b2b4e : 0xff1f3158;
    memcpy(row[1], row[0], sizeof row[1]);
    tint(row[1], W + 32, NAVY, 205);
  }
  for (int j = 0; j < H; j++) {
    const int at = (j + tick / 3) & 31;
    memcpy(fb + j * W, row[0] + at, W * sizeof(u32));
    if (j >= y && j < y + h)
      memcpy(fb + j * W + x, row[1] + at + x, w * sizeof(u32));
  }
  if (w)
    frame(x, y, w, h, 0xffe8a030);
}

static void title_draw(void)
{
  static const u32 colours[3] = {GOLD, 0xffff9a3e, RED};
  static const char *const modes[3] = {"CUP", "SINGLE RACE", "TIME TRIAL"}, *const levels[3] = {"EASY", "NORMAL", "HARD"};
  const char *const name = "FJORDRALLY";
  char rows[ROWS][40], pads_line[40];
  draw_race();
  for (int i = 0; i < 10; i++) {
    const char c[2] = {name[i], 0};
    text(W / 2 - 149 + i * 30, 20 + 3 * sinf(tick * .06f + i * .6f), 5, colours[i % 3], c);
  }
  panel(105, 84, 190, 122);
  snprintf(rows[ROW_RACE], sizeof rows[0], "RACE: < %s >", modes[mode]);
  snprintf(rows[ROW_PLAYERS], sizeof rows[0], "PLAYERS: < %d >", mode == MODE_TIME ? 1 : players);
  snprintf(rows[ROW_RIVALS], sizeof rows[0], "RIVALS: < %s >", levels[diff]);
  snprintf(rows[ROW_MUSIC], sizeof rows[0], "MUSIC: < %s >", music_on ? "ON" : "OFF");
  strcpy(rows[ROW_HELP], "HOW TO PLAY");
  strcpy(rows[ROW_QUIT], "QUIT");
  for (int i = 0; i < ROWS; i++) {
    if (i == sel)
      rect_a(109, 91 + i * 18, 182, 15, RED, 200);
    textc(W / 2, 95 + i * 18, 1, i == sel ? WHITE : 0xffc8d4e8, rows[i]);
  }
  if (npads)
    snprintf(pads_line, sizeof pads_line, "%d CONTROLLER%s", npads, npads > 1 ? "S" : "");
  else
    strcpy(pads_line, "NO CONTROLLER");
  textc(W / 2, 222, 1, 0xfff0f4fa, pads_line);
}

static void help_draw(void)
{
  static const char *const keys[][2] = {
      {"CROSS", "ACCELERATE"}, {"SQUARE", "BRAKE, REVERSE"}, {"CIRCLE", "USE YOUR ITEM"}, {"R1", "HOP, HOLD TO DRIFT"},
      {"L1 OR TRIANGLE", "TURBO, HOLD"}, {"START", "PAUSE"}, {"START + SELECT", "LEAVE THE GAME"}};
  static const char *const does[I_N] = {"", "BOOST", "THROW", "TRAP BEHIND", "HUNTS", "SHIELD", "FULL TURBO", "3 THROWS", "PUSHES ALL", "ANY GROUND"};
  backdrop(20, 8, 360, 224);
  textc(W / 2, 15, 2, GOLD, "HOW TO PLAY");
  for (int i = 0; i < 7; i++) {
    text(34, 35 + i * 10, 1, 0xff9fd0ff, keys[i][0]);
    text(220, 35 + i * 10, 1, WHITE, keys[i][1]);
  }
  textc(W / 2, 109, 1, SKY, "CROSS AT 1: A FAST START");
  textc(W / 2, 120, 1, SKY, "DRIFT UNTIL THE SPARKS TURN BLUE OR ORANGE, LET GO.");
  textc(W / 2, 131, 1, SKY, "DRIFTING AND CLOUDBERRIES FILL THE TURBO.");
  for (int i = 1; i < I_N; i++) {
    const int q = i - 1, x = q < 5 ? 60 + q * 70 : 95 + (q - 5) * 70, y = q < 5 ? 143 : 186;
    const View v = {x - 30, y, 60, 26};
    blit(&v, &isp[i], 30, 23, .55f, 0, 0, 0);
    textc(x, y + 29, 1, WHITE, does[i]);
  }
}

static void drivers_draw(void)
{
  char b[80];
  backdrop(0, 0, 0, 0);
  textc(W / 2, 8, 2, GOLD, "CHOOSE YOUR DRIVER");
  for (int i = 0; i < NCH; i++) {
    const int x = 8 + (i & 3) * 97, y = 28 + (i >> 2) * 86;
    int here = 0;
    rect_a(x, y, 93, 82, NAVY, 190);
    for (int p = 0; p < players; p++)
      if (pch[p] == i) {
        const int in = here * 2;
        frame(x + in, y + in, 93 - 2 * in, 82 - 2 * in, player_colour[p]);
        frame(x + 1 + in, y + 1 + in, 91 - 2 * in, 80 - 2 * in, player_colour[p]);
        here++;
      }
    const View v = {x + 2, y + 2, 89, 78};
    const int turn = here ? (tick / 6) % 24 : 10;
    blit(&v, &kart[i][turn > 12 ? 24 - turn : turn], 44, 62, .72f, turn > 12, 0, 0);
    textc(x + 46, y + 70, 1, WHITE, chars[i].name);
    for (int p = 0, line = 0; p < players; p++) /* inside all the frames */
      if (pch[p] == i) {
        snprintf(b, sizeof b, pready[p] ? "P%d OK" : "P%d", p + 1);
        text(x + 3 + 2 * here, y + 3 + 2 * here + 9 * line++, 1, player_colour[p], b);
      }
  }
  const int join = not_joined();
  const Char *c = &chars[pch[0]];
  if (join >= 0) {
    snprintf(b, sizeof b, "P%d: CROSS TO JOIN", players + 1);
    textc(W / 2, 203, 1, (tick / 20) & 1 ? WHITE : player_colour[players], b);
  } else {
    snprintf(b, sizeof b, "%s THE %s", c->name, c->kind);
    textc(W / 2, 203, 1, PALE, b);
  }
  static const char *const names[3] = {"TOP SPEED", "ACCELERATION", "HANDLING"};
  const float values[3] = {(c->spd - .97f) / .07f, (c->acc - .012f) / .0085f, (c->hnd - .88f) / .22f};
  for (int i = 0; i < 3; i++) {
    const int x = 14 + i * 130;
    text(x, 216, 1, SAND, names[i]);
    rect(x, 226, 110, 5, NAVY);
    rect(x, 226, 110 * clampf(values[i], .05f, 1), 5, 0xffe8a030);
  }
}

static void tracks_draw(void)
{
  char b[40];
  const int i = wrapi(rt / 2);
  const Cam c = {cx[i], cy[i], ca[wrapi(i + 8)]};
  draw_world((View){0, 0, W, H}, c, -1);
  rect_a(0, 0, W, 46, NAVY, 190);
  textc(W / 2, 8, 2, GOLD, T->name);
  textc(W / 2, 30, 1, PALE, T->desc);
  panel(W - 78, H - 90, 72, 72);
  for (int y = 0; y < 64; y++)
    for (int x = 0; x < 64; x++)
      if (mini[y * 64 + x])
        fb[(H - 86 + y) * W + W - 74 + x] = mini[y * 64 + x];
  panel(8, H - 50, 180, 42);
  snprintf(b, sizeof b, "BEST TIME %s", time_text(besttime[trk]));
  text(16, H - 42, 1, WHITE, b);
  snprintf(b, sizeof b, "BEST LAP  %s", time_text(bestlap[trk]));
  text(16, H - 30, 1, WHITE, b);
  text(16, H - 18, 1, SKY, "< CHOOSE A TRACK >");
}

/* The race stays behind the pause, and gets dark in 8 pictures. */
static void pause_draw(void)
{
  static u32 held[W * H];
  static const char *const rows[PAUSE_ROWS] = {"GO ON", "START AGAIN", "", "MAIN MENU"};
  if (!waited) {
    draw_race();
    memcpy(held, fb, sizeof held);
    waited = 1;
  } else {
    memcpy(fb, held, sizeof held);
    if (waited < 9) {
      rect_a(0, (waited - 1) * 30, W, 30, 0xff0a1020, 110);
      memcpy(held, fb, sizeof held);
      waited++;
    }
  }
  panel(100, 56, 200, 128);
  textc(W / 2, 66, 2, GOLD, "PAUSE");
  for (int i = 0; i < PAUSE_ROWS; i++) {
    if (i == psel)
      rect_a(104, 87 + i * 19, 192, 15, RED, 200);
    textc(W / 2, 91 + i * 19, 1, WHITE, i == PAUSE_MUSIC ? music_on ? "MUSIC: < ON >" : "MUSIC: < OFF >" : rows[i]);
  }
  textc(W / 2, 170, 1, SAND, "START + SELECT: LEAVE THE GAME");
  for (int p = 0, y = 192; p < players; p++)
    if (!pad_on(p) && !K[p].fin) {
      const char name[4] = {'P', '1' + p, ':', 0};
      rect_a(130, y - 3, 140, 12, NAVY, 230);
      text(136, y, 1, player_colour[p], name);
      text(160, y, 1, WHITE, "CONTROLLER OFF");
      y += 12;
    }
}

/* The karts from the first to the last: of a race by place, of a cup by points, then by the last race. */
static void board_order(int cup, int *order)
{
  for (int i = 0; i < nk; i++) {
    int at = i;
    for (; at > 0; at--) {
      const int a = order[at - 1];
      if (cup ? pts[a] > pts[i] || (pts[a] == pts[i] && K[a].rank < K[i].rank) : K[a].rank < K[i].rank)
        break;
      order[at] = a;
    }
    order[at] = i;
  }
}

static void board_row(int cup, int place, int i)
{
  const Kart *k = &K[i];
  const int y = 38 + place * 21;
  const View v = {70, y - 3, 30, 24};
  char b[24];
  if (k->human)
    rect_a(44, y - 1, 312, 20, player_colour[i], 60);
  snprintf(b, sizeof b, "%d.", place + 1);
  text(52, y + 6, 1, place ? WHITE : GOLD, b);
  blit(&v, &kart[k->ch][11], 15, 20, .24f, 0, 0, 0);
  text(108, y + 6, 1, WHITE, chars[k->ch].name);
  if (k->human && players > 1) {
    snprintf(b, sizeof b, "P%d", i + 1);
    text(150, y + 6, 1, player_colour[i], b);
  }
  if (!cup)
    text(180, y + 6, 1, PALE, time_text(k->fin));
  if (mode != MODE_CUP)
    return;
  if (!cup) {
    snprintf(b, sizeof b, "+%d", gained[i]);
    text(250, y + 6, 1, 0xff7cf08c, b);
  }
  snprintf(b, sizeof b, "%d P", pts[i]);
  text(300, y + 6, 1, SKY, b);
}

static void board_draw(void)
{
  const int cup = st == ST_CUPEND;
  int order[NK];
  char b[40];
  backdrop(40, 8, 320, 224);
  textc(W / 2, 16, 2, GOLD, cup ? "THE CUP IS DECIDED!" : T->name);
  if (nk == 1) {
    textc(W / 2, 60, 3, WHITE, time_text(K[0].fin));
    snprintf(b, sizeof b, "BEST LAP %s", time_text(K[0].best));
    textc(W / 2, 96, 1, PALE, b);
    snprintf(b, sizeof b, "RECORD %s", time_text(besttime[trk]));
    textc(W / 2, 112, 1, PALE, b);
  } else {
    board_order(cup, order);
    for (int i = 0; i < nk; i++)
      board_row(cup, i, order[i]);
  }
  if (newrec && !cup && (tick / 20) & 1)
    textc(W / 2, nk == 1 ? 140 : 210, nk == 1 ? 2 : 1, 0xff7cf08c, "NEW TRACK RECORD!");
  if (waited >= (cup ? CUPEND_WAIT : RESULT_WAIT))
    textc(W / 2, 221, 1, SAND, cup ? "START: GO ON" : "CROSS: GO ON");
}

static void draw(void)
{
  switch (st) {
  case ST_TITLE: title_draw(); break;
  case ST_HELP: help_draw(); break;
  case ST_CHAR: drivers_draw(); break;
  case ST_TRACK: tracks_draw(); break;
  case ST_RACE: draw_race(); break;
  case ST_PAUSE: pause_draw(); break;
  default: board_draw();
  }
}

/* ---- the main loop */

static SDL_Renderer *ren;
static SDL_Texture *tex;

/* The picture three times larger in the middle: the RSX does it (042). */
static void present(void)
{
  const SDL_Rect where = {(1280 - W * 3) / 2, 0, W * 3, H * 3};
  SDL_UpdateTexture(tex, NULL, fb, W * 4);
  SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
  SDL_RenderClear(ren);
  SDL_RenderCopy(ren, tex, NULL, &where);
  SDL_RenderPresent(ren);
}

static void loading(int done, int all)
{
  rect(0, 0, W, H, 0xff14203a);
  textc(W / 2, 90, 4, GOLD, "FJORDRALLY");
  textc(W / 2, 132, 1, PALE, "WARMING UP THE ENGINES...");
  rect(100, 150, 200, 8, 0xff26365a);
  rect(100, 150, 200 * done / all, 8, RED);
  present();
  SDL_PumpEvents();
}

/* One picture, and the steps since the last one: 60 a second by the clock, at most 4. A picture that comes nearly one or two steps
 * after the last one is just that, so a screen of 59.94 Hz does not stutter. */
static void frame_step(void)
{
  static double due;
  static Uint64 last;
  SDL_Event event;
  while (SDL_PollEvent(&event))
    if (event.type == SDL_QUIT)
      quit = 1;
  const Uint64 now = SDL_GetPerformanceCounter();
  double steps = last ? (double)(now - last) / SDL_GetPerformanceFrequency() * 60 : 1;
  last = now;
  if (steps > .75 && steps < 1.25)
    steps = 1;
  else if (steps > 1.75 && steps < 2.25)
    steps = 2;
  due += steps;
  if (due > 4)
    due = 4;
  if (due < 1)
    due = 1;
  for (; due >= 1; due -= 1) {
    input_poll(st == ST_TITLE);
    update();
  }
  draw();
  present();
}

#ifdef __SWITCH__
uint32_t romfsMountSelf(const char *name);
#endif

int main(void)
{
#ifdef __SWITCH__
  if (romfsMountSelf("romfs"))
    return 1;
#endif
  if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER))
    return 1;
  SDL_Window *window = SDL_CreateWindow("Fjordrally", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, 1280, 720, 0);
  ren = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
  tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, W, H);
  kept_load();
  loading(0, 5);
  sprites_load();
  tracks_load(loading);
  songs_load();
  loading(5, 5);
  audio_init();
  shadows_init();
  pads_scan();
  input_poll(1);
  to_title();
  while (!quit)
    frame_step();
  if (adev)
    SDL_CloseAudioDevice(adev);
  SDL_Quit();
  return 0;
}

#endif
