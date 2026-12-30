/* A round (ticket 060): its clock, its start, its steps and its end, without SDL. The game (main.c) and tests/host/hydra_rules use it. */
#ifndef HYDRA_ROUND_H
#define HYDRA_ROUND_H

#include "hydraharmonics.h"

#define ROUND_TICKS 60          /* steps a second */

/* Makes a new round. The same seed gives the same one. */
void round_start(uint32_t seed);

/* Which heads people play; the computer plays the others. It may change in a round. */
extern bool round_human[PLAYER_MAX];
void round_hold(int head, int row);     /* the row that this person holds: 0 up, 1 none, 2 down */
void round_press(int head);             /* a bite, in the next step; nothing in a pause */

void round_pause(bool on);
bool round_paused(void);

/* How many steps this picture has to make, 0 to 4. *at is how many of the tune's samples the sound device has taken. When a device
 * that had stopped takes samples again, this moves *at to the round's place. NULL: there is no device. Not called in a pause. */
int round_clock(uint32_t *at);

/* One step. False when it was the last one. */
bool round_step(void);

int round_ticks(void);          /* the steps made since the start */
int round_beat(void);           /* the tune's place at this step, in 1/256 of a beat */
uint32_t round_samples(void);   /* the whole tune's */

#endif
