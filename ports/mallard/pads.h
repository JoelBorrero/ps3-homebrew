/* Controllers and who plays with them (ticket 063, from ports/hydra/main.c), without the game. A player is a place, 0 to 3; the computer
 * plays the places without a pad. */
#ifndef MALLARD_PADS_H
#define MALLARD_PADS_H

#include <stdbool.h>

#define PLAYERS 4

typedef struct {
    int x, y;                   /* -1, 0 or 1: the D-pad, or the left stick in eight directions */
    bool run;                   /* Square or Circle */
} pad_held_t;

extern unsigned pads_out;       /* a bit for each player whose pad was pulled out and who is still named */

void pads_plug(int pad);        /* SDL says that it is there */
bool person(int player);
int player_of(int pad);         /* -1: nobody plays with it */

/* Gives the pad a place: the one that it had when it was pulled out, or the one with the pad's own number, which its light shows;
 * another free one if that is taken, but not one that pads_out still names. -1 when there is none. */
int pads_join(int pad);
/* When nobody plays, this frees the named places and takes one. */
int pads_join_anyway(int pad);

/* Whether this player's pad was pulled out since the last picture. Then the computer plays. */
bool pads_lost(int player);
pad_held_t pads_held(int player);       /* all 0 for the computer */

#endif
