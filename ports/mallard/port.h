/* What upstream's files need from the game jam's core, and what the port's own files share (ticket 063). sequence_game_input.h includes
 * this in place of upstream's core.h. */
#ifndef MALLARD_PORT_H
#define MALLARD_PORT_H

#include <libdragon.h>

#define DUCKS 4

typedef enum { DIFF_EASY, DIFF_MEDIUM, DIFF_HARD } AiDiff;

/* What a duck's player wants in this step: where to, each -1, 0 or 1, and whether it runs and slaps. */
typedef struct {
    int x, y;
    bool run, slap;
} port_input_t;

extern port_input_t port_input[DUCKS];
extern bool port_human[DUCKS];  /* which ducks people play; the computer plays the others. It may change in a round */
extern AiDiff port_level;

/* A computer's duck: how many seconds it rests after a snowman, how many pixels it walks in a step, and in how many of 100 steps it
 * slaps when a snowman is in reach. */
typedef struct {
    float rest, speed;
    int ready;
} Skill;
extern const Skill bot_levels[3];

/* What happened to this duck, for the sounds and the numbers that rise. It slaps, it hit a snowman, which breaks or falls, it was
 * slapped, and lost a point by that. */
typedef enum { PORT_SWING, PORT_HIT, PORT_DOWN, PORT_QUACK, PORT_LOST } port_event_t;
void port_event(port_event_t what, int duck);

/* The same numbers on every machine, 0 to 32767; the C library's differ. Upstream's files call rand(). */
void port_srand(uint32_t seed);
int port_rand(void);
#define rand() port_rand()

#endif
