/* A match (ticket 061): rounds whose points add up, without SDL. The points belong to the heads, whoever plays them. The game (main.c)
 * and tests/host/hydra_rules use it. */
#ifndef HYDRA_MATCH_H
#define HYDRA_MATCH_H

#include "hydraharmonics.h"

#define MATCH_LONGEST 5

extern int match_length;        /* rounds: 1, 3 or 5. 1 is a single round, not a match */
extern int match_round;         /* the present one, from 1 on */
extern int match_points[PLAYER_MAX];    /* of the rounds that match_add has seen */

void match_start(void);         /* before the first round */
bool match_last(void);          /* the present round is the last one */
int match_factor(void);         /* what a point counts in it: 2 in the last round of a match, so that who is behind can still win */
void match_add(void);           /* at a round's end: its scores */
bool match_wins(int head);      /* nobody has more points: equal heads win together */

#endif
