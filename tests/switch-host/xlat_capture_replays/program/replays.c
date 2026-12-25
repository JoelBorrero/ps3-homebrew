/* Plays upstream's recorded matches through the game's rules (ticket 053), written for this project: a libnx program that
 * ../generate.sh builds with the patched core/ and platform/common/cpu.c and translates. For each replay it prints how many
 * steps it has, what game_hash gives after them, and PASS when that is what upstream recorded. replays.h is made by
 * replays.py. */
#include <stdio.h>
#include <string.h>

#include "cpu.h"
#include "game.h"
#include "selftest.h"

typedef struct {
    const char *field;
    int32_t value;
} Tune;

typedef struct {
    int frames;
    InputState in[MAX_PLAYERS];
} Run;

typedef struct {
    const char *name, *level_name;
    const uint8_t *level, *nav;
    uint32_t level_size, nav_size;
    uint8_t abilities, players, cpu;
    const Tune *tune;
    int tunes;
    const Run *runs;
    int run_count;
    uint32_t hash;
} Replay;

#include "replays.h"

static bool set(PlayerTuning *t, const Tune *tune)
{
    for (int i = 0; i < tuning_field_count; i++)
        if (!strcmp(tuning_fields[i].name, tune->field)) {
            memcpy((char *)t + tuning_fields[i].offset, &tune->value, sizeof tune->value);
            return true;
        }
    return false;
}

static bool play(const Replay *r)
{
    static Game g;
    static Level level;
    PlayerTuning t;
    long steps = 0;
    tuning_defaults(&t);
    for (int i = 0; i < r->tunes; i++)
        if (!set(&t, &r->tune[i])) {
            printf("%s: no field %s\n", r->name, r->tune[i].field);
            return false;
        }
    if (level_load(&level, r->level, r->level_size)) {
        printf("%s: not a level\n", r->name);
        return false;
    }
    level.name = r->level_name;
    game_init(&g, &level, &t, r->abilities);
    if (r->players != g.player_count)
        game_set_players(&g, r->players);
    if (r->cpu) {
        if (!cpu_set_level(&level, &t, r->nav, r->nav_size)) {
            printf("%s: the routes do not fit the level\n", r->name);
            return false;
        }
        cpu_seed(1);
    }
    for (int i = 0; i < r->run_count; i++)
        for (int n = 0; n < r->runs[i].frames; n++, steps++) {
            InputState in[MAX_PLAYERS];
            memcpy(in, r->runs[i].in, sizeof in);
            cpu_play(&g, r->cpu, in);
            game_tick(&g, in);
        }
    uint32_t hash = game_hash(&g);
    printf("%s: %ld steps, hash %08x, %s\n", r->name, steps, (unsigned)hash, hash == r->hash ? "PASS" : "FAIL");
    return hash == r->hash;
}

int main(void)
{
    const int count = sizeof replays / sizeof replays[0];
    int passed = 0;
    printf("selftest %s\n", core_selftest() == CORE_SELFTEST_EXPECTED ? "PASS" : "FAIL");
    for (int i = 0; i < count; i++)
        passed += play(&replays[i]);
    printf("%d of %d replays passed\n", passed, count);
    return 0;
}
