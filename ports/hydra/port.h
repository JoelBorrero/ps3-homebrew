/* What upstream's files need from the game jam's core, and what the port's own files share (ticket 060). hydraharmonics.h
 * includes this in place of upstream's core.h. */
#ifndef HYDRA_PORT_H
#define HYDRA_PORT_H

#include <libdragon.h>

#define MAXPLAYERS 4

typedef enum { PLAYER_1, PLAYER_2, PLAYER_3, PLAYER_4 } PlyNum;
typedef enum { DIFF_EASY, DIFF_MEDIUM, DIFF_HARD } AiDiff;

/* What a head's player, or the computer, wants in this step: the row (0 is up, 2 is down) and a bite. */
typedef struct {
    int row;
    bool bite;
} port_input_t;

extern port_input_t port_input[MAXPLAYERS];
extern AiDiff port_level;

static inline AiDiff core_get_aidifficulty(void)
{
    return port_level;
}

/* The same numbers on every machine, 0 to 32767; the C library's differ. Upstream's files call rand(). */
void port_srand(uint32_t seed);
int port_rand(void);
#define rand() port_rand()

/* A computer player, or a model of a person: how often it goes for a note that it may eat (percent), how many pixels at most it
 * bites early or late, how often it leaves the row of a note that hurts, and how often it goes for its own sour note and for
 * another colour's note (percent). */
typedef struct { int take, off, dodge, sour, wrong; } Skill;
extern const Skill bot_levels[3];
void bot_reset(void);
void bot_think(int head, const Skill *skill, port_input_t *in);

#endif
