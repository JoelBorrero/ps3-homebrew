/* mallard_rules (ticket 063): Mallard's rules, built for the host without pictures and sound: upstream's files with the port's patch, and
 * the port's round.c, as the game has them. generate.sh puts them on the include path. It checks what a slap does, what a miss costs, GO,
 * a round's length, where the ducks start and stay, that a seed gives the same round again, that the computer's ducks do not get stuck, and
 * how strong they are against models of people. The results must be the same on every machine: the ticket's checks also run it on a
 * big-endian CPU.
 *   mallard_rules                          what the lane runs
 *   mallard_rules part <0 to 6>            one seventh of it: all of them, one after the other, print the same lines without the last one
 *   mallard_rules strength <level> <rounds> <seed>    that level's line of the table, with so many rounds for each model */
#include "SDL.h"
#include "libdragon.h"

/* Upstream's files are not written for -Wextra. The port's own are checked as everything else. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wabsolute-value"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#include "sequence_game_duck.c"
#include "sequence_game_initialize.c"
#include "sequence_game_input.c"
#include "sequence_game_snowman.c"
#pragma GCC diagnostic pop

#include "round.c"

static int bad;

#define CHECK(ok, ...) \
    do { \
        if (!(ok)) { \
            bad++; \
            printf("wrong: " __VA_ARGS__); \
            printf("\n"); \
        } \
    } while (0)

static int events[5][DUCKS];

void port_event(port_event_t what, int duck)
{
    events[what][duck]++;
}

static void steps(int n)
{
    while (n-- > 0)
        round_step();
}

static void people(int n)
{
    for (int i = 0; i < DUCKS; i++) {
        port_human[i] = i < n;
        port_input[i] = (port_input_t){0};
    }
}

static void put(int duck, int x, int y, Directions way)
{
    Duck *d = get_duck_by_id(duck);
    d->x = (float)x;
    d->y = (float)y;
    d->direction = way;
}

/* Four people who stand apart, and no snowman. */
static void empty_park(uint32_t seed)
{
    people(DUCKS);
    round_start(seed);
    free_snowmen();
    time_elapsed_since_last_snowman_spawn = -1000;
    for (int i = 0; i < DUCKS; i++)
        put(i, 20 + 70 * i, 180, RIGHT);
    put(0, 95, 90, RIGHT);
    memset(events, 0, sizeof events);
}

/* One in front of the first duck. */
static Snowman *put_snowman(void)
{
    add_snowman();
    snowmen->x = 120;
    snowmen->y = 96;
    return snowmen;
}

static void slap(int duck)
{
    port_input[duck].slap = true;
    steps(1);
    port_input[duck].slap = false;
}

/* ---- the slaps */

static void check_snowman(void)
{
    empty_park(1);
    const Snowman *s = put_snowman();
    steps(ROUND_COUNT + 60);
    slap(0);
    CHECK(s->health == 1 && round_points(0) == 0 && events[PORT_HIT][0] == 1, "one slap: health %d, %d points", s->health, round_points(0));
    steps(12);
    slap(0);                    /* too early, but it has touched: no miss */
    CHECK(s->health == 1, "the next slap comes after half a second");
    steps(13);
    CHECK(get_duck_by_id(0)->action != DUCK_MISS, "a slap that touches is no miss");
    steps(20);
    slap(0);
    CHECK(round_points(0) == 2 && events[PORT_DOWN][0] == 1, "two slaps: %d points", round_points(0));
    steps(12);
    CHECK(!snowmen, "a snowman that was slapped twice is gone");
    printf("a snowman: %d slaps, %d points\n", events[PORT_HIT][0] + events[PORT_DOWN][0], round_points(0));
}

static void check_slapped_duck(void)
{
    empty_park(2);
    put(1, 110, 90, RIGHT);
    get_duck_by_id(1)->score = 2;
    steps(ROUND_COUNT + 70);
    for (int i = 1; i <= 3; i++) {
        slap(0);
        CHECK(get_duck_by_id(1)->action == DUCK_DAMAGE && events[PORT_QUACK][1] == i, "slap %d does not hit", i);
        printf("a slapped duck: %d, the slapper: %d\n", round_points(1), round_points(0));
        steps(20);
        slap(0);                /* within a second it counts once */
        CHECK(events[PORT_QUACK][1] == i, "a duck was slapped twice within a second");
        steps(50);
    }
    CHECK(round_points(0) == 2 && round_points(1) == 0 && events[PORT_LOST][1] == 2, "only points that are there move");
    /* Who is slapped drops the own slap. */
    port_input[1].slap = true;
    port_input[0].slap = true;
    steps(1);
    port_input[0].slap = port_input[1].slap = false;
    steps(40);
    CHECK(get_duck_by_id(1)->action == DUCK_IDLE, "a slapped duck goes on with its slap");
}

/* A press in the last steps before GO does nothing, at GO it does. */
static void check_go(void)
{
    for (int before = 0; before <= 14; before++) {
        empty_park(3);
        const Snowman *s = put_snowman();
        put(1, 200, 90, RIGHT);         /* it slaps the third one */
        put(2, 215, 90, RIGHT);
        get_duck_by_id(2)->score = 5;
        steps(ROUND_COUNT - before);
        port_input[0].slap = port_input[1].slap = true;
        steps(1);
        port_input[0].slap = port_input[1].slap = false;
        steps(before + 20);
        const bool counts = s->health < 2, moved = round_points(2) < 5;
        CHECK(counts == !before && moved == !before, "a press %d steps before GO: health %d, %d points", before, s->health, round_points(2));
        CHECK(get_duck_by_id(1)->action != DUCK_MISS || !before, "a slap in the countdown is no miss");
    }
    printf("GO: a press in any of the 14 steps before it does nothing\n");
}

/* Steps from the press until the duck walks again. */
static int held_for(void)
{
    const Duck *d = get_duck_by_id(0);
    const float x = d->x;
    port_input[0] = (port_input_t){-1, 0, true, true};
    int n = 0;
    while (d->x == x && n < 200) {
        steps(1);
        port_input[0].slap = ++n < 30;          /* it stays down: the slap must not start again */
    }
    port_input[0] = (port_input_t){0};
    return n - 1;
}

static void check_miss(void)
{
    empty_park(4);
    steps(ROUND_COUNT + 60);
    const int miss = held_for();
    empty_park(4);
    put_snowman();
    steps(ROUND_COUNT + 60);
    get_duck_by_id(0)->direction = RIGHT;
    port_input[0].slap = true;
    steps(1);
    port_input[0] = (port_input_t){-1, 0, false, false};
    const float x = get_duck_by_id(0)->x;
    int touched = 0;
    while (get_duck_by_id(0)->x == x && touched < 200)
        steps(1), touched++;
    printf("a slap holds the feet for %d steps, a miss for %d\n", touched, miss);
    CHECK(touched == 12 && miss == 12 + 24, "the feet");
    /* All the time: one slap in each 36 steps. */
    empty_park(5);
    steps(ROUND_COUNT);
    port_input[0].slap = true;
    steps(360);
    CHECK(events[PORT_SWING][0] == 10, "%d slaps in 360 steps", events[PORT_SWING][0]);
    /* The computer takes over in a miss, and walks on. */
    empty_park(4);
    steps(ROUND_COUNT + 60);
    slap(0);
    steps(20);
    const Duck *d = get_duck_by_id(0);
    CHECK(d->action == DUCK_MISS, "a slap at nothing is a miss");
    port_level = DIFF_HARD;
    add_snowman();
    port_human[0] = false;
    const float from_x = d->x, from_y = d->y;
    steps(120);
    CHECK(d->x != from_x || d->y != from_y, "the computer stands still after a person's miss");
    /* Who takes a duck in the computer's slap does not pay for it. */
    empty_park(4);
    port_human[0] = false;
    steps(ROUND_COUNT + 60);
    duck_slap(get_duck_by_id(0));
    port_human[0] = true;
    for (int i = 0; i < 40; i++) {
        steps(1);
        CHECK(get_duck_by_id(0)->action != DUCK_MISS, "a person pays for the computer's miss");
    }
    /* The computer's ducks never shake their heads. */
    people(0);
    port_level = DIFF_HARD;
    round_start(6);
    while (round_step())
        for (int i = 0; i < DUCKS; i++)
            CHECK(get_duck_by_id(i)->action != DUCK_MISS, "a computer's duck pays for a miss");
}

/* Two ducks who walk towards each other can get into each other by a step. They come apart again, at every speed, and not through. */
static void check_ducks_in_ducks(void)
{
    int inside = 0;
    for (int k = 0; k < 36; k++) {      /* from where the second one comes, and how both walk */
        empty_park(8);
        const bool across = k % 2, run = k % 4 > 1;
        put(0, 100, 100, RIGHT);
        put(1, across ? 100 + k / 4 : 130, across ? 120 : 92 + 2 * (k / 4), LEFT);
        port_input[0] = (port_input_t){!across, across, run, false};
        port_input[1] = (port_input_t){across ? 0 : -1, across ? -1 : 0, true, false};
        steps(40);
        const Duck *a = get_duck_by_id(0), *b = get_duck_by_id(1);
        inside += fabsf(a->x - b->x) < 16 && fabsf(a->y - b->y) < 8;
        const float x = a->x, y = a->y;
        port_input[0] = (port_input_t){-!across, -across, false, false};
        port_input[1] = (port_input_t){0};
        steps(10);
        CHECK(a->x == x - (across ? 0 : 10) && a->y == y - (across ? 10 : 0), "two ducks stick together, case %d", k);
    }
    printf("ducks that walked into each other: %d of 36 times inside, and apart again\n", inside);
    CHECK(inside > 0, "no duck was inside another one");
}

/* ---- the round */

static void check_length(void)
{
    people(DUCKS);
    round_start(7);
    free_snowmen();
    time_elapsed_since_last_snowman_spawn = -1000;
    const Duck *d = get_duck_by_id(0);
    put(0, 150, 100, LEFT);
    int all = 0, walked = 0, early = 0;
    for (bool more = true; more; all++) {
        const float x = d->x;
        port_input[0].x = all / 50 % 2 ? 1 : -1;
        more = round_step();
        early += all < ROUND_COUNT && d->x != x;
        walked += all >= ROUND_COUNT && d->x != x;
    }
    printf("a round: %d steps before GO, %d from GO on, %d at the end\n", early, walked, all - early - walked);
    CHECK(early == 180 && walked == 3600 && all - early - walked == 75, "the length of a round");
    CHECK(round_ticks() == all, "round_ticks");
}

static void check_places(void)
{
    int nearest = 1000, highest = 1000;
    for (uint32_t seed = 0; seed < 2000; seed++) {
        people(0);
        round_start(seed);
        for (int i = 0; i < DUCKS; i++) {
            const Duck *a = get_duck_by_id(i);
            highest = a->y < (float)highest ? (int)a->y : highest;
            for (int k = 0; k < i; k++) {
                const Duck *b = get_duck_by_id(k);
                const int far = (int)fmaxf(fabsf(a->x - b->x), fabsf(a->y - b->y));
                nearest = far < nearest ? far : nearest;
            }
        }
        CHECK(count_snowmen() == 4, "%d snowmen at the start", count_snowmen());
    }
    printf("2000 starts: the nearest two ducks are %d pixels apart, the highest is at %d\n", nearest, highest);
    CHECK(nearest >= 40 && highest >= 70, "the places at the start");
}

static uint64_t mix(uint64_t h, float v)
{
    uint32_t bits;
    memcpy(&bits, &v, 4);
    return (h ^ bits) * UINT64_C(1099511628211);
}

static uint32_t hand;           /* the models' own random numbers */

static int roll(int n)
{
    hand = hand * 1664525u + 1013904223u;
    return (int)(hand >> 16 & 0x7fff) % n;
}

/* A round of so many people who press anything. Everybody stays in the park. */
static uint64_t wild_round(uint32_t seed, int persons, int *most)
{
    uint64_t h = UINT64_C(14695981039346656037);
    people(persons);
    hand = seed;
    round_start(seed);
    do {
        for (int i = 0; i < persons; i++) {
            if (roll(20) == 0)
                port_input[i] = (port_input_t){roll(3) - 1, roll(3) - 1, roll(2), false};
            port_input[i].slap = roll(40) == 0;
        }
        const int n = count_snowmen();
        *most = n > *most ? n : *most;
        for (const Duck *d = ducks; d; d = d->next) {
            h = mix(mix(mix(h, d->x), d->y), d->score + (float)(8 * d->action + d->direction));
            CHECK(d->x >= 5 && d->x <= 294 && d->y >= 26 && d->y <= 194, "a duck at %.1f %.1f", (double)d->x, (double)d->y);
            CHECK(d->score >= 0, "a duck has less than nothing");
        }
    } while (round_step());
    return h;
}

/* A seed gives the same round again, also after another one. */
static void check_seeds(void)
{
    uint64_t all = 0;
    int most = 0;
    for (int k = 0; k < 6; k++) {
        port_level = (AiDiff)(k % 3);
        const int persons = k % 5;
        const uint64_t first = wild_round(100 + (uint32_t)k, persons, &most), other = wild_round(200 + (uint32_t)k, persons, &most);
        const uint64_t again = wild_round(100 + (uint32_t)k, persons, &most);
        CHECK(first == again && first != other, "seed %d gives another round the second time", 100 + k);
        all = (all ^ first ^ other << 1) * UINT64_C(1099511628211);
    }
    printf("6 seeds give the same rounds again: %016llx, up to %d snowmen\n", (unsigned long long)all, most);
}

/* How long a computer's duck stands at one place although it wants to go on. */
static void check_jams(void)
{
    static const char *const levels[3] = {"EASY", "NORMAL", "HARD"};
    for (int level = 0; level < 3; level++) {
        int longest = 0;
        for (uint32_t seed = 1; seed <= 40; seed++) {
            float x[DUCKS] = {0}, y[DUCKS] = {0};
            int still[DUCKS] = {0};
            people(0);
            port_level = (AiDiff)level;
            round_start(seed * 31);
            steps(ROUND_COUNT);
            while (round_ticks() < ROUND_COUNT + ROUND_PLAYS) {
                steps(1);
                for (int i = 0; i < DUCKS; i++) {
                    const Duck *d = get_duck_by_id(i);
                    if (d->action == DUCK_WALK && fabsf(d->x - x[i]) <= 3 && fabsf(d->y - y[i]) <= 3) {
                        longest = ++still[i] > longest ? still[i] : longest;
                    } else {
                        still[i] = 0;
                        x[i] = d->x;
                        y[i] = d->y;
                    }
                }
            }
        }
        printf("four computers, %s: one stands still for up to %d steps\n", levels[level], longest);
        CHECK(longest <= 300, "the computer's ducks get stuck");
    }
}

/* ---- how strong the computer's ducks are, against models of people */

/* A person looks again after so many steps, is wrong by up to so many pixels, runs to what is further away than that, and slaps in so
 * many of 100 moments when the duck stands right. */
typedef struct { int look, wrong, run, slap; } Person;
static const Person clumsy = {26, 9, 999, 45}, average = {15, 5, 40, 75}, quick = {8, 2, 14, 100};

/* How they slap: when they have looked and it is time, as soon as they think that they stand right, as soon as the slap would touch a
 * snowman, or after so many steps, wherever they are. */
enum { LOOKS = 0, AT_ONCE = -1, EXACTLY = -2 };

static struct {
    int next;                   /* look */
    int tap;
    bool there;
} minds[DUCKS];

static void look_around(int i, const Person *p)
{
    const Duck *d = get_duck_by_id(i);
    port_input_t *in = &port_input[i];
    float x = 0, y = 0, best = 1e9f;
    for (const Snowman *s = snowmen; s; s = s->next) {
        const float dx = s->x + 6 - d->x - 16, dy = s->y + 7.5f - d->y - 14, far = fabsf(dx) + fabsf(dy);
        if (s->health > 0 && far < best) {
            best = far;
            x = dx;
            y = dy;
        }
    }
    minds[i].there = false;
    *in = (port_input_t){0};
    if (best > 1e8f)
        return;
    x += (float)((roll(201) - 100) * p->wrong) / 100;
    y += (float)((roll(201) - 100) * p->wrong) / 100;
    minds[i].there = fabsf(y) < 9 && fabsf(x) < 17;
    if (minds[i].there) {       /* turns to it */
        in->x = (d->direction == RIGHT) != (x > 0) ? (x > 0 ? 1 : -1) : 0;
        return;
    }
    const float beside = x > 0 ? x - 8 : x + 8;
    in->x = beside > 3 ? 1 : beside < -3 ? -1 : 0;
    in->y = y > 3 ? 1 : y < -3 ? -1 : 0;
    in->run = best > (float)p->run;
}

static bool touches_snowman(const Duck *d)
{
    for (const Snowman *s = snowmen; s; s = s->next)
        if (s->health > 0 && d->slap_box_x1 < s->hit_box_x2 && d->slap_box_x2 > s->hit_box_x1 && d->slap_box_y1 < s->hit_box_y2 &&
            d->slap_box_y2 > s->hit_box_y1)
            return true;
    return false;
}

static void play(int i, const Person *p, int how)
{
    port_input_t *in = &port_input[i];
    in->slap = false;
    minds[i].tap++;
    if (minds[i].next-- <= 0) {
        minds[i].next = p->look * 3 / 4 + roll(p->look / 2 + 1);
        look_around(i, p);
    } else if (minds[i].there) {
        in->x = 0;
    }
    if (how > 0) {
        if (minds[i].tap >= 0) {
            in->slap = true;
            minds[i].tap = -(how * 3 / 4 + roll(how / 2 + 1));
        }
    } else if (how == EXACTLY) {
        in->slap = touches_snowman(get_duck_by_id(i));
    } else if (how == AT_ONCE) {
        in->slap = minds[i].there && !in->x;
    } else if (minds[i].there && roll(12) == 0) {
        in->slap = roll(100) < p->slap;
    } else if (roll(240) == 0) {
        in->slap = true;
    }
}

static void start_play(int persons, uint32_t seed)
{
    people(persons);
    round_start(seed);
    hand = seed * 77 + 5;
    memset(minds, 0, sizeof minds);
    steps(ROUND_COUNT);
}

/* In how many rounds the first duck is first, ties included. */
static int firsts(const Person *p, int how, int rounds, uint32_t seed)
{
    int first = 0;
    for (int q = 0; q < rounds; q++) {
        start_play(1, (uint32_t)q * 31 + 7 + seed * 100000);
        while (round_ticks() < ROUND_COUNT + ROUND_PLAYS) {
            play(0, p, how);
            round_step();
        }
        bool best = true;
        for (int i = 1; i < DUCKS; i++)
            best &= round_points(i) <= round_points(0);
        first += best;
    }
    return first;
}

static void strength(int level, int rounds, uint32_t seed)
{
    static const char *const levels[3] = {"EASY", "NORMAL", "HARD"};
    static const struct { const char *name; const Person *person; int how; } models[] = {
        {"clumsy", &clumsy, LOOKS}, {"clumsy-tap3", &clumsy, 20}, {"clumsy-tap5", &clumsy, 12}, {"average", &average, LOOKS},
        {"average-tap3", &average, 20}, {"average-tap5", &average, 12}, {"at-once", &average, AT_ONCE}};
    port_level = (AiDiff)level;
    printf("%s, first in so many of %d rounds:", levels[level], rounds);
    for (size_t k = 0; k < sizeof models / sizeof *models; k++)
        printf(" %s %d", models[k].name, firsts(models[k].person, models[k].how, rounds, seed));
    printf("\n");
}

/* One who taps, against three who slap at once. */
static void tapper(int rounds)
{
    static const int every[2] = {20, 12};
    for (int k = 0; k < 2; k++) {
        int first = 0;
        for (int q = 0; q < rounds; q++) {
            start_play(DUCKS, (uint32_t)q * 31 + 7);
            while (round_ticks() < ROUND_COUNT + ROUND_PLAYS) {
                play(0, &average, every[k]);
                for (int i = 1; i < DUCKS; i++)
                    play(i, &quick, EXACTLY);
                round_step();
            }
            bool best = true;
            for (int i = 1; i < DUCKS; i++)
                best &= round_points(i) <= round_points(0);
            first += best;
        }
        printf("one who taps every %d steps, against three who slap at once: first in %d of %d rounds\n", every[k], first, rounds);
        CHECK(10 * first < rounds, "tapping wins");
    }
}

/* ---- */

static void part(int k)
{
    switch (k) {
    case 0:
        check_snowman();
        check_slapped_duck();
        check_go();
        check_miss();
        check_ducks_in_ducks();
        check_length();
        check_places();
        break;
    case 1: check_seeds(); break;
    case 2: check_jams(); break;
    case 3: tapper(50); break;
    default: strength(k - 4, 25, 0); break;      /* 4 to 6 */
    }
}

int main(int argc, char **argv)
{
    if (argc == 5 && !strcmp(argv[1], "strength")) {
        strength(atoi(argv[2]), atoi(argv[3]), (uint32_t)atoi(argv[4]));
        return 0;
    }
    if (argc == 3 && !strcmp(argv[1], "part")) {
        part(atoi(argv[2]));
        return bad != 0;
    }
    for (int k = 0; k < 7; k++)
        part(k);
    printf("%s\n", bad ? "FAILED" : "all right");
    return bad != 0;
}
