/* Host test for who drives which kart (game/kart/src/lineup.c): the players of a select and of a countdown for every set
 * of pads, the rivals' drivers for every number of players and choice, what a joining player drives, when all players
 * have finished, the seconds left, who may change the track, and the stick. Integers only; prints one line per failure
 * and a summary; exits 0 only when every check passes. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../../game/kart/src/lineup.c"

#define KARTS RACE_MAX_KARTS

static int failures, checks;

static void expect(int ok, const char *what) {
  checks++;
  if (!ok) {
    failures++;
    printf("FAIL %s\n", what);
  }
}

static void pads_of(unsigned mask, int out[LINEUP_PADS]) {
  for (int i = 0; i < LINEUP_PADS; i++) out[i] = (int)(mask >> i & 1);
}

static int count_of(unsigned mask) {
  int n = 0;
  for (int i = 0; i < LINEUP_PADS; i++) n += (int)(mask >> i & 1);
  return n;
}

static int all_differ(const int *v, int n) {
  for (int i = 0; i < n; i++)
    for (int j = i + 1; j < n; j++)
      if (v[i] == v[j]) return 0;
  return 1;
}

/* Every set of pads at the select, then every other set in the select or the countdown. */
static void joining(void) {
  for (unsigned before = 0; before < 16; before++)
    for (unsigned after = 0; after < 16; after++)
      for (int racing = 0; racing < 2; racing++) {
        struct lineup l = {0, {0}, {0, 1, 2, 3}, {0}};
        int pads[LINEUP_PADS];
        pads_of(before, pads);
        lineup_begin(&l, pads);
        expect(l.players == (before == 0 ? 1 : count_of(before)), "one player for each pad, and one with no pad");
        expect(all_differ(l.pad, l.players), "no pad drives two players");
        lineup_start(&l, 4);
        const struct lineup old = l;
        pads_of(after, pads);
        const int from = racing ? lineup_join_race(&l, pads) : lineup_join_select(&l, pads);
        const int stand_in = old.players == 1 && !(after >> old.pad[0] & 1);
        expect(all_differ(l.pad, l.players), "no pad drives two players after a join");
        int same = 1;
        for (int p = 0; p < old.players; p++) same &= l.pad[p] == old.pad[p];
        expect(same || (stand_in && after != 0), "a join moves no player to another pad");
        same = 1;
        for (int p = 0; p < old.players; p++) same &= l.choice[p] == old.choice[p] && l.driver[p] == old.driver[p];
        expect(same, "a join changes no other player's driver");
        /* A lone player without a pad gives its place to the first pad; else every new pad is a new player. */
        const int players = stand_in ? (after == 0 ? 1 : count_of(after)) : count_of(before | after);
        expect(l.players == players, "every new pad is a player");
        expect((from == -1) == (memcmp(&l, &old, sizeof l) == 0), "-1 only when nothing changed");
        expect(from == -1 || from == old.players, "the number of players before is returned");
        for (int p = 0; p < l.players; p++) {
          int waiting = 1;
          for (int q = 0; q < l.players; q++) waiting &= l.pad[q] != l.pad[p] || q == p;
          expect(waiting && (after >> l.pad[p] & 1 || before >> l.pad[p] & 1 || (before | after) == 0), "a player has a real pad");
        }
        expect(!racing || all_differ(l.driver, KARTS), "4 karts, 4 drivers, after a join in the countdown");
      }
}

/* Every number of players and every choice among 6 drivers. */
static void drivers(void) {
  for (int players = 1; players <= KARTS; players++)
    for (int code = 0; code < 6 * 6 * 6 * 6; code++) {
      struct lineup l = {players, {0, 1, 2, 3}, {code % 6, code / 6 % 6, code / 36 % 6, code / 216}, {-1, -1, -1, -1}};
      const struct lineup old = l;
      lineup_start(&l, 6);
      int own = 1, apart = 1;
      for (int p = 0; p < players; p++) own &= l.driver[p] == old.choice[p];
      for (int i = players; i < KARTS; i++) {
        apart &= l.driver[i] >= 0 && l.driver[i] < 6;
        for (int j = 0; j < KARTS; j++) apart &= j == i || l.driver[j] != l.driver[i];
      }
      expect(own, "players get the drivers they chose");
      expect(apart, "a rival has a driver that nobody else has");
      expect(memcmp(l.choice, old.choice, sizeof l.choice) == 0, "the start changes nobody's choice, also of players who left");
      if (players == KARTS) continue;

      /* Pads 0 to players join: the new player keeps its choice when it is free. */
      const struct lineup start = l;
      const int pads[LINEUP_PADS] = {1, players >= 1, players >= 2, players >= 3};
      int is_free = 1;
      for (int j = 0; j < KARTS; j++) is_free &= j == players || start.driver[j] != old.choice[players];
      expect(lineup_join_race(&l, pads) == players && l.players == players + 1, "one pad joins");
      expect(l.driver[players] == (is_free ? old.choice[players] : start.driver[players]),
             "the new player keeps its last driver when it is free, and else takes the rival's");
      expect(l.choice[players] == l.driver[players], "and that is its choice from now on");
    }
  for (int n = 1; n < 4; n++) {
    struct lineup l = {1, {0}, {0}, {0}};
    lineup_start(&l, n);
    int in_range = 1;
    for (int i = 0; i < KARTS; i++) in_range &= l.driver[i] >= 0 && l.driver[i] < n;
    expect(in_range, "fewer than 4 drivers: every kart still has one");
  }
  struct lineup l = {1, {0}, {2, 5, 5, 5}, {0}};
  const int two[LINEUP_PADS] = {1, 1, 0, 0};
  expect(lineup_join_select(&l, two) == 1 && l.choice[0] == 2 && l.choice[1] == 0, "a pad that joins the select starts on driver 0");
}

static void questions(void) {
  struct race r;
  memset(&r, 0, sizeof r);
  r.karts[3].finished = 1;
  expect(!lineup_all_finished(&r, 1), "a rival's finish is not a player's");
  r.karts[0].finished = 1;
  expect(lineup_all_finished(&r, 1), "the only player has finished");
  expect(!lineup_all_finished(&r, 2), "one of two players still drives");
  r.karts[1].finished = 1;
  expect(lineup_all_finished(&r, 2), "both players have finished");

  r.state = RACE_RACING;
  r.first_finish = -1;
  r.timer = 100;
  expect(lineup_seconds_left(&r) == 0, "no limit before the first finish");
  r.first_finish = 100;
  expect(lineup_seconds_left(&r) == 60, "60 seconds at the first finish");
  r.timer = 100 + 60;
  expect(lineup_seconds_left(&r) == 59, "59 a second later");
  r.timer = 100 + RACE_OVER_AFTER_TICKS - 1;
  expect(lineup_seconds_left(&r) == 1, "1 on the last tick");
  r.state = RACE_OVER;
  expect(lineup_seconds_left(&r) == 0, "none when the race is over");
}

/* Triangle in the select, for every number of players, every set of ready and of pressing players, 1 to 3 tracks. */
static void next_track(void) {
  for (int tracks = 1; tracks <= 3; tracks++)
    for (int players = 1; players <= KARTS; players++) {
      int right = 1;
      for (unsigned code = 0; code < 256; code++)
        for (int track = 0; track < tracks; track++) {
          int ready[KARTS], pressed[KARTS], steps = 0;
          for (int p = 0; p < KARTS; p++) {
            ready[p] = (int)(code >> p & 1);
            pressed[p] = (int)(code >> (4 + p) & 1);
            steps += p < players && pressed[p] && !ready[p];
          }
          right &= lineup_next_track(track, tracks, players, ready, pressed) == (track + steps) % tracks;
        }
      expect(right, "each player who presses and is not ready moves the track by one, round the end");
    }
  const int pressed[KARTS] = {1, 0, 0, 0}, both[KARTS] = {1, 1, 0, 0}, all[KARTS] = {1, 1, 1, 1};
  int ready[KARTS] = {0, 0, 0, 0};
  expect(lineup_next_track(0, 2, 1, ready, pressed) == 1, "one press is the next track");
  expect(lineup_next_track(1, 2, 1, ready, pressed) == 0, "after the last track comes the first");
  expect(lineup_next_track(0, 3, 2, ready, both) == 2, "two players in one frame move two steps");
  expect(lineup_next_track(0, 3, 4, ready, both) == 2, "also with 4 players");
  ready[0] = 1;
  expect(lineup_next_track(0, 2, 1, ready, pressed) == 0, "a player who has confirmed changes nothing");
  expect(lineup_next_track(0, 3, 4, ready, both) == 1, "but the others still can");
  ready[0] = 0;
  expect(lineup_next_track(0, 2, 1, ready, pressed) == 1, "a player who takes it back can again");
  expect(lineup_next_track(0, 9, 2, ready, all) == 2, "who is no player changes nothing");
}

/* Up and down in the select, for every number of players, every set of ready players and every step of each. */
static void next_level(void) {
  for (int players = 1; players <= KARTS; players++) {
    int right = 1;
    for (int code = 0; code < 16 * 81; code++)
      for (int level = 0; level < 3; level++) {
        int ready[KARTS], step[KARTS], want = level;
        for (int p = 0, steps = code / 16; p < KARTS; p++, steps /= 3) {
          ready[p] = code >> p & 1;
          step[p] = steps % 3 - 1;
          if (p >= players || players == KARTS || ready[p]) continue;
          want += step[p];
          if (want < 0) want = 0;
          if (want > 2) want = 2;
        }
        right &= lineup_next_level(level, 3, players, ready, step) == want;
      }
    expect(right, "each player who is not ready moves the level by one, and it stops at the ends");
  }
  const int easier[KARTS] = {-1, 0, 0, 0}, harder[KARTS] = {1, 0, 0, 0}, both[KARTS] = {1, 1, 0, 0};
  int ready[KARTS] = {0, 0, 0, 0};
  expect(lineup_next_level(0, 3, 1, ready, easier) == 0, "easier on the easiest level is not the hardest");
  expect(lineup_next_level(2, 3, 1, ready, harder) == 2, "harder on the hardest level is not the easiest");
  expect(lineup_next_level(0, 3, 1, ready, harder) == 1, "harder is the next level");
  expect(lineup_next_level(2, 3, 1, ready, easier) == 1, "easier is the one before");
  expect(lineup_next_level(0, 3, 2, ready, both) == 2, "two players in one frame move two steps");
  expect(lineup_next_level(0, 3, 4, ready, harder) == 0, "with 4 players there are no rivals, and nothing changes");
  ready[0] = 1;
  expect(lineup_next_level(0, 3, 1, ready, harder) == 0, "a player who has confirmed does not change the level");
}

static void stick(void) {
  expect(lineup_stick(0, 0, 600) == LINEUP_CENTRE, "the stick at rest");
  expect(lineup_stick(600, 0, 600) == LINEUP_CENTRE && lineup_stick(601, 0, 600) == LINEUP_RIGHT, "past the edge only");
  expect(lineup_stick(-1000, 0, 600) == LINEUP_LEFT, "left");
  expect(lineup_stick(0, -1000, 600) == LINEUP_UP && lineup_stick(0, 1000, 600) == LINEUP_DOWN, "up and down");
  expect(lineup_stick(710, 690, 600) == LINEUP_RIGHT && lineup_stick(690, -710, 600) == LINEUP_UP, "a diagonal push is one direction");

  /* Held on the diagonal for a second, trembling so that the larger axis changes every frame. */
  int last = LINEUP_CENTRE, presses = 0;
  for (int frame = 0; frame < 60; frame++)
    presses += lineup_stick_press(&last, 720 + frame % 2 * 10, 725, 600) != LINEUP_CENTRE;
  expect(presses == 1, "a trembling diagonal is one press in 60 frames");
  expect(lineup_stick_press(&last, 0, 0, 600) == LINEUP_CENTRE, "letting go is no press");
  expect(lineup_stick_press(&last, 0, -1000, 600) == LINEUP_UP, "a new push after the centre counts");
  expect(lineup_stick_press(&last, 0, -1000, 600) == LINEUP_CENTRE, "holding it is no second press");
}

int main(void) {
  joining();
  drivers();
  questions();
  next_track();
  next_level();
  stick();
  printf("kart_lineup: %d checks, %d failed\n", checks, failures);
  return failures == 0 ? 0 : 1;
}
