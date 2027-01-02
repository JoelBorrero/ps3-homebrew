/* See pads.h. */
#include "pads.h"

#include <SDL.h>
#include <stdlib.h>

#define PADS 8                  /* what SDL has on a Switch, plugged in or not */
#define DEAD 12000              /* of 32767: a stick nearer to its middle than this is not moved */

unsigned pads_out;
static int player_pads[PLAYERS] = {-1, -1, -1, -1};
static int gone[PLAYERS];       /* which pad the players in pads_out had */
static SDL_GameController *pads[PADS];

void pads_plug(int pad)
{
    if (pad < PADS)
        pads[pad] = SDL_GameControllerOpen(pad);
}

bool person(int player)
{
    return player_pads[player] >= 0;
}

int player_of(int pad)
{
    for (int i = 0; i < PLAYERS; i++)
        if (player_pads[i] == pad)
            return i;
    return -1;
}

int pads_join(int pad)
{
    int player = -1;
    for (int i = 0; i < PLAYERS; i++)
        if (pads_out >> i & 1 && gone[i] == pad)
            player = i;
    if (player < 0 && pad < PLAYERS && !person(pad))
        player = pad;
    for (int i = 0; i < PLAYERS && player < 0; i++)
        if (!person(i) && !(pads_out >> i & 1))
            player = i;
    if (player >= 0) {
        player_pads[player] = pad;
        pads_out &= ~(1u << player);
    }
    return player;
}

int pads_join_anyway(int pad)
{
    for (int i = 0; i < PLAYERS; i++)
        if (person(i))
            return -1;
    pads_out = 0;
    return pads_join(pad);
}

bool pads_lost(int player)
{
    if (!person(player) || SDL_GameControllerGetAttached(pads[player_pads[player]]))
        return false;
    gone[player] = player_pads[player];
    player_pads[player] = -1;
    return true;
}

/* Which way a stick's axis goes, when the other one is at this place. A quarter of the circle is cut into eight directions of 45
 * degrees: an axis counts from 22.5 degrees on, which is about 2 to 5. */
static int way(int axis, int other)
{
    return abs(axis) <= DEAD || 5 * abs(axis) <= 2 * abs(other) ? 0 : axis > 0 ? 1 : -1;
}

pad_held_t pads_held(int player)
{
    if (!person(player))
        return (pad_held_t){0};
    SDL_GameController *pad = pads[player_pads[player]];
    const int x = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX), y = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY);
    const int left = SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_LEFT);
    const int right = SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_RIGHT);
    const int up = SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_UP);
    const int down = SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_DOWN);
    pad_held_t held = {way(x, y), way(y, x), false};
    if (left || right || up || down) {
        held.x = right - left;
        held.y = down - up;
    }
    held.run = SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_X) || SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_B);
    return held;
}
