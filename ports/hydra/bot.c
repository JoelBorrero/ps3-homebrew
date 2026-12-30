/* The computer's heads (ticket 060), in place of upstream's hydra_ai: for each note that comes near, once, a head decides whether it
 * goes for it, and how badly it times the bite. */
#include "hydra.h"
#include "notes.h"

const Skill bot_levels[3] = {
    [DIFF_EASY] = {.take = 28, .off = 20, .dodge = 20, .sour = 35, .wrong = 8},
    [DIFF_MEDIUM] = {.take = 44, .off = 16, .dodge = 36, .sour = 21, .wrong = 3},
    [DIFF_HARD] = {.take = 86, .off = 8, .dodge = 90, .sour = 3, .wrong = 0},
};

#define SEES 60                 /* px before the mouth's middle */
#define PAST (-14)
#define LATEST (-8)
#define BITES 16                /* the best place to start a bite */

static struct {
    int off, beat, row;         /* of the note it goes for */
    int rest;                   /* the row it waits in */
} minds[PLAYER_MAX];

void bot_reset(void)
{
    for (int i = 0; i < PLAYER_MAX; i++) {
        minds[i].beat = -1;
        minds[i].rest = STATE_MID;
    }
}

static bool chance(int percent)
{
    return rand() % 100 < percent;
}

void bot_think(int head, const Skill *skill, port_input_t *in)
{
    const int bit = 1 << head;
    in->bite = false;
    in->row = minds[head].rest;
    for (note_t *n = notes_get_first(); n; n = n->next) {
        const int dx = (int)(n->x - hydras[head].x) - 36;
        const bool mine = n->player == (PlyNum)head || n->player == PLAYER_MAX, sour = n->type == NOTES_TYPE_SOUR;
        if (dx > SEES || dx < PAST)
            continue;
        if (!(n->seen & bit)) {
            n->seen |= bit;
            const int want = mine ? (sour ? skill->sour : skill->take) : (sour ? 0 : skill->wrong);
            if (chance(want) && minds[head].beat != n->beat) {
                n->take |= bit;
                minds[head].beat = n->beat;
                minds[head].row = n->state;
                minds[head].off = rand() % (2 * skill->off + 1) - skill->off;
            } else if ((!mine || sour) && (int)n->state == minds[head].rest && chance(skill->dodge)) {
                minds[head].rest = (minds[head].rest + 1 + rand() % 2) % STATE_COUNT;
            }
            in->row = minds[head].rest;
        }
        if (n->take & bit) {
            in->row = minds[head].row;
            if (dx <= BITES + minds[head].off) {
                in->bite = true;
                if (dx < LATEST)
                    n->take &= ~bit;
            }
        }
    }
}
