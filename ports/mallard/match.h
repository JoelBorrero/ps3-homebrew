/* A match (ticket 063, from ports/hydra/match.h): rounds whose points add up, without SDL and without the game. The points belong to the
 * places 0 to 3, whoever plays them. */
#ifndef MALLARD_MATCH_H
#define MALLARD_MATCH_H

#include <stdbool.h>

#define MATCH_PLAYERS 4
#define MATCH_LONGEST 5

extern int match_length;        /* rounds: 1, 3 or 5. 1 is a single round, not a match */
extern int match_round;         /* the present one, from 1 on */
extern int match_points[MATCH_PLAYERS]; /* of the rounds that match_add has seen */

void match_start(void);         /* before the first round */
bool match_last(void);          /* the present round is the last one */
int match_factor(void);         /* what a point counts in it: 2 in the last round of a match, so that who is behind can still win */
void match_add(const int points[MATCH_PLAYERS]);        /* at a round's end */
bool match_wins(int player);    /* nobody has more points: equal players win together */

#endif
