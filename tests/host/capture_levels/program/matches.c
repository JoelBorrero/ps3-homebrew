/* Matches of Capture the Flag's computer players against each other and against a model of a player (ticket 059), without pictures.
 * generate.sh builds it with the patched rules in a build folder; the ticket's checks use it with more matches.
 *   matches <levels folder> <matches a stage> <first seed> <pair>...
 * A pair is two letters: the computer's level (E, N or H), which plays through platform/common/cpu.c as in the game, and who plays
 * against it: a level again; 3 or 6, the model; - somebody who stands still; or X, the level itself, but the first side's place is
 * given to somebody who stands still for 10 of every 30 seconds.
 * The model is HARD with late hands: each change on the pad comes 0 to 3 (or 6) pictures late. It puts the levels in order; it is
 * no person. For each stage a line has the rounds and the flags of both sides, a hash of all matches, and what the first side looked
 * like: fell (of its climbs, percent that ended below the ledge), stands (percent of the time that it stood for a second or longer
 * though it had something to do), the longest such stand and the longest time without a flag (seconds), and the most falls in a row
 * at one ledge. The two sides change places in every match. A match ends after three rounds or after ten minutes. Whole numbers
 * only, so every machine prints the same. The environment's STAGES=6 leaves out Forest, which has Arena's routes. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpu.h"
#include "game.h"

#define MATCH_FRAMES (10 * 3600)

static const char *const stages[] = {"arena", "desert", "snow", "lava", "sky", "factory", "forest"};
#define STAGES (sizeof stages / sizeof stages[0])

static BotNav nav;                  /* the model's; cpu.c has its own */

typedef struct {
    Bot bot;
    uint32_t rng;
    uint16_t past[8];
    int late, delay;
} Model;

typedef struct {
    long frames, stood, longest, dry, climbs, fell, row;
} Look;

typedef struct {
    int still, x, y, from, row_from, row, climb_to;
    bool air;
    long flag_at;
} Eye;

static uint8_t *load(const char *dir, const char *name, const char *ext, uint32_t *size)
{
    char path[512];
    snprintf(path, sizeof path, "%s/%s.%s", dir, name, ext);
    FILE *f = fopen(path, "rb");
    uint8_t *d = malloc(1 << 20);
    if (!f || !d) {
        printf("cannot read %s\n", path);
        exit(1);
    }
    *size = (uint32_t)fread(d, 1, 1 << 20, f);
    fclose(f);
    return d;
}

static uint32_t draw(uint32_t *r)
{
    *r ^= *r << 13;
    *r ^= *r >> 17;
    return *r ^= *r << 5;
}

/* What player m does: as a computer player of that skill would, with late hands. */
static InputState play(Model *m, const Game *g, int skill)
{
    static Game own;
    own = *g;
    own.skill = (uint8_t)skill;
    InputState in = bot_input(&m->bot, &nav, &own);
    if (!m->late)
        return in;
    memmove(m->past + 1, m->past, sizeof m->past - sizeof m->past[0]);
    m->past[0] = in.buttons;
    if (m->past[0] != m->past[1])
        m->delay = (int)(draw(&m->rng) % (unsigned)(m->late + 1));
    in.buttons = m->past[m->delay];
    return in;
}

/* The node under a body that stands, or -1. */
static int node_at(const Body *b)
{
    int best = -1, near = 13;
    for (int i = 0; i < nav.node_count; i++) {
        int d = abs(nav.node_x[i] - b->x);
        if (nav.node_y[i] == b->y && d < near) {
            near = d;
            best = i;
        }
    }
    return best;
}

/* Is there something for player t to do? With all its flags at home and no other to fetch it guards, and rightly stands. */
static bool busy(const Game *g, int t)
{
    bool any = g->carrying[t] >= 0;
    for (int i = 0; i < g->flag_count; i++) {
        const Flag *f = &g->flags[i];
        any |= f->team != game_team(t) ? f->state == FS_HOME || f->state == FS_DROPPED : f->state != FS_HOME;
    }
    return any;
}

/* What somebody who looks at player t sees. A miss is a jump upwards that ends lower than it began, or on the same row near
 * where it began: that needs no look into the bot. */
static void look(Look *l, Eye *e, const Game *g, int t)
{
    const Player *p = &g->players[t];
    const Body *b = &p->body;
    l->frames++;
    if (b->x == e->x && b->y == e->y && !p->dead && p->state != PS_HURT && busy(g, t)) {
        e->still++;
        l->stood += e->still == 60 ? 60 : e->still > 60;
        if (e->still > l->longest)
            l->longest = e->still;
    } else {
        e->still = 0;
    }
    e->x = b->x;
    e->y = b->y;
    if (p->dead || p->state == PS_HURT || g->caught[t]) {
        e->from = -1;
        e->air = false;
    } else if (!p->grounded) {
        if (!e->air)
            e->climb_to = b->y;     /* the highest that it comes */
        e->air = true;
        if (b->y < e->climb_to)
            e->climb_to = b->y;
    } else {
        int n = node_at(b);
        if (e->air && e->from >= 0 && n >= 0 && nav.node_y[e->from] - e->climb_to >= 16) {
            l->climbs++;
            if (nav.node_y[n] > nav.node_y[e->from] ||
                (nav.node_y[n] == nav.node_y[e->from] && abs(nav.node_x[n] - nav.node_x[e->from]) <= 2 * TILE_W)) {
                l->fell++;
                e->row = e->row_from == e->from ? e->row + 1 : 1;
                e->row_from = e->from;
                if (e->row > l->row)
                    l->row = e->row;
            } else {
                e->row_from = -1;
            }
        }
        e->air = false;
        e->from = n;
    }
}

static int placed(const Game *g, int team)
{
    int n = 0;
    for (int i = 0; i < g->flag_count; i++)
        n += g->flags[i].state == FS_PLACED && g->flags[i].holder == team;
    return n;
}

static int skill_of(char c)
{
    return c == 'E' ? SKILL_EASY : c == 'N' ? SKILL_NORMAL : SKILL_HARD;
}

static void stage(const char *dir, const char *name, int matches, uint32_t seed, const char *pair)
{
    static Level level;
    static Game g;
    uint32_t size, nav_size, hash = 0x811c9dc5u;
    uint8_t *data = load(dir, name, "lvl", &size), *routes = load(dir, name, "nav", &nav_size);
    PlayerTuning tuning;
    tuning_defaults(&tuning);
    if (level_load(&level, data, size) || !cpu_set_level(&level, &tuning, routes, nav_size) ||
        bot_nav_read(&nav, &level, &tuning, routes, nav_size)) {
        printf("%s: the routes do not fit\n", name);
        exit(1);
    }
    long rounds[2] = {0}, flags[2] = {0};
    Look l = {0};
    char other = pair[1];
    for (int k = 0; k < matches; k++) {
        uint32_t s = (seed + (uint32_t)k) * 0x9e3779b9u + 1;
        int me = k & 1;             /* the computer's place, and its team */
        Model m = {.rng = s ^ 0x5bd1e995u, .late = other == '3' ? 3 : other == '6' ? 6 : 0};
        Eye e = {.from = -1, .row_from = -1};
        if (!m.rng)
            m.rng = 1;
        game_init(&g, &level, &tuning, ABIL_ALL);
        g.skill = (uint8_t)skill_of(pair[0]);
        cpu_seed(s);
        bot_init(&m.bot, !me, s * 0x85ebca6bu + 7);
        for (long f = 0; f < MATCH_FRAMES; f++) {
            InputState in[MAX_PLAYERS] = {0};
            bool runs = !g.winner && g.countdown <= COUNTDOWN_GO;
            int before[2] = {placed(&g, 0), placed(&g, 1)}, wins = g.wins[0] + g.wins[1];
            in[0].buttons = in[1].buttons = BTN_CONNECTED;
            if (other == 'X')       /* both are cpu.c's, and one place comes and goes */
                cpu_play(&g, (uint8_t)(f / 600 % 3 == 2 ? 1u << me : 3u), in);
            else
                cpu_play(&g, (uint8_t)(1u << me), in);
            if (other != 'X' && other != '-')
                in[!me] = play(&m, &g, skill_of(other));
            game_tick(&g, in);
            if (!runs)
                continue;
            look(&l, &e, &g, me);
            for (int t = 0; t < 2; t++)
                if (placed(&g, t) > before[t]) {
                    flags[t ^ me]++;
                    if (t == me) {
                        if (f - e.flag_at > l.dry)
                            l.dry = f - e.flag_at;
                        e.flag_at = f;
                    }
                }
            if (g.wins[0] + g.wins[1] > wins) {
                rounds[(g.winner - 1) ^ me]++;
                if (g.wins[g.winner - 1] >= MATCH_WINS)
                    break;
            }
        }
        hash = (hash ^ game_hash(&g)) * 0x01000193u;
    }
    printf("%s %-7s rounds %ld:%ld flags %ld:%ld hash %08x fell %ld%% stands %ld%% longest %ld dry %ld row %ld\n", pair, name,
           rounds[0], rounds[1], flags[0], flags[1], (unsigned)hash, l.climbs ? 100 * l.fell / l.climbs : 0,
           100 * l.stood / l.frames, l.longest / 60, l.dry / 60, l.row);
    free(data);
    free(routes);
}

int main(int argc, char **argv)
{
    if (argc < 5)
        return 2;
    const char *only = getenv("STAGES");    /* so many of the stages, from the first; without it all seven */
    for (int i = 4; i < argc; i++)
        for (unsigned n = 0; n < (only ? (unsigned)atoi(only) : STAGES) && n < STAGES; n++)
            stage(argv[1], stages[n], atoi(argv[2]), (uint32_t)atoi(argv[3]), argv[i]);
    return 0;
}
