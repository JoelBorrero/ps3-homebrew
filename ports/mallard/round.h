/* A round (ticket 063): its start, its steps and its end around upstream's rules, without SDL. The game (main.c) and
 * tests/host/mallard_rules use it. */
#ifndef MALLARD_ROUND_H
#define MALLARD_ROUND_H

#include "port.h"

/* In steps, 60 a second. */
#define ROUND_COUNT 180         /* 3, 2, 1: people may walk, and no slap counts */
#define ROUND_PLAYS 3600        /* from GO on */
#define ROUND_OVER 75           /* TIME! stays so long */

void round_start(uint32_t seed);        /* the same seed gives the same round */
bool round_step(void);                  /* with port_input and port_human. False when it was the last one */
int round_ticks(void);                  /* the steps made since the start */
int round_points(int duck);

#endif
