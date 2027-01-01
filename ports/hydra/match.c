/* See match.h. */
#include "match.h"

#include "logic.h"

int match_length = 3, match_round = 1, match_points[PLAYER_MAX];

void match_start(void)
{
    match_round = 1;
    memset(match_points, 0, sizeof match_points);
}

bool match_last(void)
{
    return match_round >= match_length;
}

int match_factor(void)
{
    return match_length > 1 && match_last() ? 2 : 1;
}

void match_add(void)
{
    for (int i = 0; i < PLAYER_MAX; i++)
        match_points[i] += scores_get((uint8_t)i) * match_factor();
}

bool match_wins(int head)
{
    for (int i = 0; i < PLAYER_MAX; i++)
        if (match_points[i] > match_points[head])
            return false;
    return true;
}
