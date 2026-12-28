/* Who drives which kart (game/kart/src/lineup.c): the players and their pads, each kart's driver, a pad that joins, and
 * two questions that the program asks during a race, and who may change the track and the rivals' level. Karts 0 to
 * players - 1 are the players', in this order, and the rest are rivals (bot.h). Drivers and pads are plain numbers here:
 * an index in the program's list of drivers, and a pad from 0. Portable C11, integers only; it is apart from the program
 * so that the host can test it, since the emulator lane has no pads.
 * Byte order: plain integers in the machine's own order. */
#ifndef KART_LINEUP_H
#define KART_LINEUP_H

#include <stdint.h>

#include "race.h"

#define LINEUP_PADS 4

struct lineup {
  int players;                 /* 1 to RACE_MAX_KARTS */
  int pad[RACE_MAX_KARTS];     /* the pad that drives each player */
  int choice[RACE_MAX_KARTS];  /* the driver each player chose last; kept between races, also of players who left */
  int driver[RACE_MAX_KARTS];  /* the driver of each of the 4 karts in this race */
};

/* The players of a new select: every connected pad, in order (pad 0 alone when there is none). Choices stay. */
void lineup_begin(struct lineup *l, const int connected[LINEUP_PADS]);

/* Pads that connect during the select join after the players already in, with driver 0. No player moves to another pad,
 * except that the first pads to connect replace pad 0 when it only stood in for no pad at all. Returns the number of
 * players before, or -1 when nothing changed. */
int lineup_join_select(struct lineup *l, const int connected[LINEUP_PADS]);

/* The race starts: players get the drivers they chose, rivals the first drivers that no player and no other rival
 * has. drivers is how many there are (1 or more); with fewer than 4 some may drive twice. */
void lineup_start(struct lineup *l, int drivers);

/* Pads that connect during the countdown join as in the select, each taking over the next rival's kart. The new player
 * keeps the driver it chose last when no other kart has that one, and else takes the rival's. Returns as
 * lineup_join_select. */
int lineup_join_race(struct lineup *l, const int connected[LINEUP_PADS]);

/* 1 when each of the first players karts has finished (rivals may still drive), else 0. */
int lineup_all_finished(const struct race *r, int players);

/* The seconds, rounded up, until the race ends for a kart that still drives: 60 to 1 after the first finish. 0 when
 * nobody has finished or the race is over. */
int lineup_seconds_left(const struct race *r);

/* One frame of the select: the track (0 to tracks - 1) after it. It is one for all players. Each player who has pressed
 * the button and is not ready moves it to the next one, and from the last to the first. */
int lineup_next_track(int track, int tracks, int players, const int ready[RACE_MAX_KARTS],
                      const int pressed[RACE_MAX_KARTS]);

/* One frame of the select: the rivals' level (0 to levels - 1) after it. It is one for all players. Each player who is not
 * ready moves it by step: 1 is harder, -1 easier, 0 nothing. It stops at both ends, so that easier on the easiest level
 * never gives the hardest. With RACE_MAX_KARTS players there are no rivals, and it stays. */
int lineup_next_level(int level, int levels, int players, const int ready[RACE_MAX_KARTS], const int step[RACE_MAX_KARTS]);

/* A stick (-1000 to 1000, x right, y down) as one direction: only the larger axis counts, and it counts past edge. */
enum { LINEUP_CENTRE = 0, LINEUP_LEFT, LINEUP_RIGHT, LINEUP_UP, LINEUP_DOWN };
int lineup_stick(int x, int y, int edge);

/* One frame of a stick used as buttons: returns the direction it has just been pushed in, else LINEUP_CENTRE, and keeps
 * its direction in *last (LINEUP_CENTRE at first). A push counts only from the centre, so a stick that trembles on the
 * diagonal is one press, and a new press needs a return to the centre. */
int lineup_stick_press(int *last, int x, int y, int edge);

#endif
