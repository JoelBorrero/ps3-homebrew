/* See round.h. */
#include "round.h"

#include "sequence_game.h"
#include "sequence_game_duck.h"
#include "sequence_game_graphics.h"
#include "sequence_game_input.h"
#include "sequence_game_snowman.h"

#define FIRST_SNOWMEN 4         /* upstream's first one comes after 1.5 s */

port_input_t port_input[DUCKS];
bool port_human[DUCKS];
AiDiff port_level;
/* Measured against models of people: docs/mallard.md, "The computer players". */
const Skill bot_levels[3] = {{3.75f, 0.75f, 3}, {2, 1, 8}, {0.5f, 1.25f, 20}};

/* Upstream's variables from files that are not here. */
Duck *ducks;
Snowman *snowmen;
bool sequence_game_paused;
sprite_t *sequence_game_snowman_idle_sprite, *sequence_game_snowman_damage_sprite, *sequence_game_snowman_jump_sprite;
extern float time_elapsed_since_last_snowman_spawn;
extern int snowman_uuid;

static uint32_t dice;
static int ticks;

void port_srand(uint32_t seed)
{
    dice = seed * 2654435769u + 1;
}

int port_rand(void)
{
    dice = dice * 1664525u + 1013904223u;
    return (int)(dice >> 16 & 0x7fff);
}

void round_start(uint32_t seed)
{
    free_ducks();
    free_snowmen();
    port_srand(seed);
    ticks = 0;
    snowman_uuid = 0;
    time_elapsed = GAME_FADE_IN_DURATION;       /* upstream fades in for a second */
    time_elapsed_since_last_snowman_spawn = 0;
    initialize_ducks();
    for (int i = 0; i < FIRST_SNOWMEN; i++)
        add_snowman();
}

bool round_step(void)
{
    if (ticks == ROUND_COUNT) {
        time_elapsed = GAME_FADE_IN_DURATION + GAME_COUNTDOWN_DURATION; /* exactly, and not the sum of 180 rounded steps */
        end_slaps();
    }
    if (ticks < ROUND_COUNT + ROUND_PLAYS)
        sequence_game_update(1.0f / 60);
    return ++ticks < ROUND_COUNT + ROUND_PLAYS + ROUND_OVER;
}

int round_ticks(void)
{
    return ticks;
}

int round_points(int duck)
{
    return (int)get_duck_by_id(duck)->score;
}
