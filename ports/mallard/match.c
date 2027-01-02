/* See match.h. */
#include "match.h"

#include <string.h>

int match_length = 3, match_round = 1, match_points[MATCH_PLAYERS];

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

void match_add(const int points[MATCH_PLAYERS])
{
    for (int i = 0; i < MATCH_PLAYERS; i++)
        match_points[i] += points[i] * match_factor();
}

bool match_wins(int player)
{
    for (int i = 0; i < MATCH_PLAYERS; i++)
        if (match_points[i] > match_points[player])
            return false;
    return true;
}
