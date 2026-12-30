/* hydra_rules (ticket 060): Hydra Harmonics' rules, built for the host without pictures and sound: upstream's files with the port's
 * patch, and the port's round.c, bot.c, match.c and score.h, as the game has them. generate.sh puts them on the include path. It checks the
 * tune's notes, the clock against a simulated sound device, when a press is a bite, the pause, the round's end, how strong the
 * computer players are, and the points of a match (061). The results must be the same on every machine: the ticket's checks also
 * run it on a big-endian CPU.
 *   hydra_rules                        what the lane runs
 *   hydra_rules part <0 to 8>          one ninth of it: all of them, one after the other, print the same lines without the last one
 *   hydra_rules strength <n> <seed>    only the table, with n rounds a cell */
#include "SDL.h"
#include "libdragon.h"

/* Upstream's files are not written for -Wextra. The port's own are checked as everything else. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-variable"
#pragma GCC diagnostic ignored "-Wunused-const-variable"
#pragma GCC diagnostic ignored "-Wtype-limits"
#include "effects.c"
#include "hydra.c"
#include "logic.c"
#include "notes.c"
#pragma GCC diagnostic pop

#include "bot.c"
#include "match.c"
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

/* ---- in place of the drawing, the scenery and the sound */

/* As wide as the notes' pictures, which stay until they are that far out of the picture. The rules ask for no other one's size. */
static sprite_t no_sprite = {.width = 96, .height = 32};
const int TRIFMT_TEX;

sprite_t *sprite_load(const char *path)
{
    (void)path;
    return &no_sprite;
}

void sprite_free(sprite_t *sprite)
{
    (void)sprite;
}

int rdpq_tex_upload_sub(rdpq_tile_t tile, const surface_t *surface, const rdpq_texparms_t *parms, int s0, int t0, int s1, int t1)
{
    (void)tile, (void)surface, (void)parms, (void)s0, (void)t0, (void)s1, (void)t1;
    return 0;
}

void rdpq_texture_rectangle(rdpq_tile_t tile, float x0, float y0, float x1, float y1, float s, float t)
{
    (void)tile, (void)x0, (void)y0, (void)x1, (void)y1, (void)s, (void)t;
}

void rdpq_sprite_blit(sprite_t *sprite, float x, float y, const rdpq_blitparms_t *parms)
{
    (void)sprite, (void)x, (void)y, (void)parms;
}

void ui_animate(void)
{
}

void audio_sfx_play(int sound)
{
    (void)sound;
}

/* ---- a sound device as the runtime and the PS3's port make one: 48,000 Hz, 3,584 frames, filled up in pieces of 256 at each picture;
 * the samples come from the game's callback in blocks of 512 */

#define PORT_RATE 48000
#define PORT_FRAMES 3584
#define BLOCK 512
#define BLOCKS 8192

typedef struct {
    uint64_t written, played, now;      /* frames */
    int blocks;
    int32_t from[BLOCKS];               /* the tune's sample that a block starts with, or -1: silence */
    uint32_t tune;                      /* how many of the tune's samples were taken */
} Device;

static Device device;

static void device_fill(int stopped)
{
    const uint64_t held = device.written - device.played;
    if (held < PORT_FRAMES)
        device.written += (PORT_FRAMES - held + 255) / 256 * 256;
    while ((uint64_t)device.blocks * BLOCK * PORT_RATE < device.written * SCORE_RATE) {
        device.from[device.blocks++ % BLOCKS] = stopped ? -1 : (int32_t)device.tune;
        device.tune += stopped ? 0 : BLOCK;
    }
}

static void device_start(void)
{
    memset(&device, 0, sizeof device);
    device_fill(1);
}

/* This many 1/1000000 s go by. A device that has nothing left plays silence. */
static void device_run(unsigned us)
{
    device.now += us;
    const uint64_t to = device.now * PORT_RATE / 1000000;
    device.played = to;
    if (device.written < to)
        device.written = to;
}

/* The tune's sample that is heard now, or -1. */
static int32_t heard(void)
{
    const uint64_t s = device.played * SCORE_RATE / PORT_RATE;
    const int32_t from = device.from[s / BLOCK % BLOCKS];
    return from < 0 ? -1 : from + (int32_t)(s % BLOCK);
}

/* ---- the notes on the beats */

static void check_score(void)
{
    int at = 0, notes_seen = 0, last = -2, rows[3] = {0};
    for (unsigned i = 0; i < sizeof melody / sizeof *melody; at += melody[i++].steps)
        if (melody[i].seen) {
            CHECK(at % 2 == 0, "a note is not on a beat, half beat %d", at);
            CHECK(at - last >= 2, "two notes in one beat, half beat %d", at);
            last = at;
            notes_seen++;
            rows[score_row(melody[i].pitch)]++;
        }
    CHECK(at == 2 * BEATS, "the melody has %d half beats, not %d", at, 2 * BEATS);
    CHECK(last / 2 + PLAYER_MAX < BEATS - LAST_BEATS, "the last note comes too late");
    printf("tune: %d beats, %u samples, %d notes, rows %d %d %d\n", BEATS, (unsigned)round_samples(), notes_seen, rows[0], rows[1], rows[2]);
}

static int abs_most(int most, int v)
{
    v = v < 0 ? -v : v;
    return v > most ? v : most;
}

/* Each note is at the lips of head k, from the front, on beat + k. */
static void check_beats(void)
{
    int most = 0, passed = 0;
    port_level = DIFF_EASY;
    for (int i = 0; i < PLAYER_MAX; i++)
        round_human[i] = true;
    round_start(1);
    for (bool on = true; on;) {
        float before[64];
        int beats[64], n = 0;
        for (note_t *q = notes_get_first(); q; q = q->next, n++)
            before[n] = q->x, beats[n] = q->beat;
        on = round_step();
        int i = 0;
        note_t *q = notes_get_first();
        for (; q && i < n; i++) {
            if (q->beat != beats[i])
                continue;       /* it was the first and is gone */
            for (int pos = 0; pos < PLAYER_MAX; pos++) {
                const float lips = PADDING_LEFT + (pos + 1) * HYDRA_HEAD_WIDTH;
                if (before[i] > lips && q->x <= lips) {
                    most = abs_most(most, ticks - (int)(starts[q->beat + PLAYER_MAX - 1 - pos] * (uint64_t)ROUND_TICKS / SCORE_RATE));
                    passed++;
                }
            }
            q = q->next;
        }
    }
    CHECK(most <= 1, "a note is %d steps off its beat", most);
    printf("beats: %d times a note at a head's lips, at most %d step off\n", passed, most);
}

/* ---- the clock */

typedef struct { int least, most, zero, twice, four; } Seen;

/* Plays a round's clock for so many pictures; *s is the sound minus the picture, in steps, while the tune is heard. */
static void run_clock(int pictures, unsigned us, Seen *s)
{
    for (int i = 0; i < pictures; i++) {
        device_run(us);
        device_fill(0);
        const int n = round_clock(&device.tune);
        ticks += n;
        s->zero += n == 0, s->twice += n == 2, s->four += n == 4;
        const int32_t sample = heard();
        if (sample < 0)
            continue;
        const int off = (int)floor((double)sample * ROUND_TICKS / SCORE_RATE - ticks + 0.5);
        s->least = off < s->least ? off : s->least;
        s->most = off > s->most ? off : s->most;
    }
}

static void check_clock(void)
{
    static const struct { const char *name; unsigned us; } rates[3] = {{"50", 20000}, {"59.94", 16683}, {"60", 16667}};
    for (int r = 0; r < 3; r++) {
        const unsigned us = rates[r].us;
        Seen play = {0}, after = {0}, stop = {0}, late = {0};
        round_start(1);
        device_start();
        run_clock(1500, us, &play);
        /* A pause: the tune is not taken, the port plays what it holds, and the rules stand still. */
        const int before = ticks;
        round_pause(true);
        for (int i = 0; i < 100; i++)
            device_run(us), device_fill(1);
        round_pause(false);
        CHECK(ticks == before, "the round goes on in a pause");
        run_clock(1500, us, &after);
        device_run(250000);             /* nothing is drawn for so long */
        run_clock(60, us, &stop);
        run_clock(300, us, &late);
        printf("clock at %s: sound minus picture %d to %d steps, after a pause %d to %d; after a stop of 250 ms %d to %d, 60 pictures later %d to %d\n",
               rates[r].name, play.least, play.most, after.least, after.most, stop.least, stop.most, late.least, late.most);
        CHECK(play.least >= -3 && play.most <= 3 && after.least >= -3 && after.most <= 3 && late.least >= -3 && late.most <= 3,
              "sound and picture are more than 3 steps apart");
        CHECK(play.four + after.four == 0, "the picture jumps");
    }

    /* A device that stops after 5 s and takes samples again 10 s later; one that never takes any; none. */
    Seen s = {0};
    round_start(1);
    device_start();
    run_clock(300, 16667, &s);
    int from = ticks, most = 0;
    for (int i = 0; i < 600; i++) {
        const int n = round_clock(&device.tune);
        ticks += n;
        most = n > most ? n : most;
    }
    printf("a dead device: %d steps in 600 pictures, at most %d in one", ticks - from, most);
    CHECK(ticks - from >= 570 && most == 1, "the round does not go on alone");
    from = ticks;
    const uint32_t tune = device.tune;
    device_start();
    device.tune = tune;
    s = (Seen){0};
    run_clock(60, 16667, &s);
    printf("; back again: %d steps in 60 pictures", ticks - from);
    CHECK(ticks - from >= 50 && s.four == 0 && s.twice <= 3, "the picture jumps when the device is back");
    s = (Seen){0};
    run_clock(300, 16667, &s);
    printf(", then %d to %d steps apart\n", s.least, s.most);
    CHECK(s.least >= -3 && s.most <= 3, "sound and picture do not come together again");
    round_start(1);
    most = 0;
    uint32_t never = 0;
    for (int i = 0; i < 600; i++)
        ticks += round_clock(&never);
    from = ticks;
    for (int i = 0; i < 600; i++)
        most += round_clock(NULL);
    printf("a device that never starts: %d steps in 600 pictures; none: %d\n", from, most);
    CHECK(from >= 570 && most == 600, "a round without sound does not go on");
}

/* ---- presses: a player who presses so many steps before or after the beat that they hear */

#define WIDEST 24

/* One round at this rate. The head in place `pos` goes for every fourth note, which is made a plain white one. */
static void press_round(int pos, int off, unsigned us, int eaten[2], int tried[2])
{
    round_start(1);
    device_start();
    int head = 0;
    for (int i = 0; i < PLAYER_MAX; i++) {
        if (hydras[i].pos == pos)
            head = i;
        round_human[i] = true;
    }
    int at = 0, count = 0, score = 0;
    for (unsigned i = 0; i < sizeof melody / sizeof *melody; at += melody[i++].steps) {
        if (!melody[i].seen || count++ % 4)
            continue;
        const int beat = at / 2, bite = beat + PLAYER_MAX - 1 - pos;
        const int32_t when = (int32_t)starts[bite] + off * SCORE_RATE / ROUND_TICKS;
        bool done = false;
        while (ticks < (int)((uint64_t)starts[bite + 1] * ROUND_TICKS / SCORE_RATE) + 10) {
            device_run(us);
            device_fill(0);
            if (!done && heard() >= when) {
                round_press(head);
                done = true;
            }
            for (int n = round_clock(&device.tune); n > 0; n--) {
                for (note_t *q = notes_get_first(); q; q = q->next) {
                    q->player = PLAYER_MAX;     /* white, so that nothing hurts */
                    q->type = NOTES_TYPE_STANDARD;
                    if (q->beat != beat)
                        q->state = (melody[i].pitch >= 74) ? STATE_DOWN : STATE_UP;     /* out of the way */
                    else
                        q->state = score_row(melody[i].pitch);
                }
                round_hold(head, score_row(melody[i].pitch));
                round_step();
            }
        }
        const int fast = beat >= LEAD_IN + CALM + RUSH;
        tried[fast]++;
        eaten[fast] += scores_get((uint8_t)head) - score;
        score = scores_get((uint8_t)head);
    }
}

/* One round in which this head goes for every two notes on neighbouring beats of the fast part, with a press so many steps from each beat.
 * It holds the second note's row as soon as it has the first one. */
static void press_pairs(int pos, const int off[2], unsigned us, int *eaten, int *tried)
{
    round_start(1);
    device_start();
    int head = 0;
    for (int i = 0; i < PLAYER_MAX; i++) {
        if (hydras[i].pos == pos)
            head = i;
        round_human[i] = true;
    }
    int at = 0, before = 0;
    for (unsigned i = 0; i < sizeof melody / sizeof *melody; at += melody[i++].steps) {
        unsigned j = i + 1;
        if (!melody[i].seen || at / 2 < LEAD_IN + CALM + RUSH || at / 2 < before)
            continue;
        while (j < sizeof melody / sizeof *melody && !melody[j].seen)
            j++;
        int next = at;
        for (unsigned k = i; k < j; k++)
            next += melody[k].steps;
        if (j == sizeof melody / sizeof *melody || next != at + 2)
            continue;
        const int beat = at / 2, bite = beat + PLAYER_MAX - 1 - pos, rows[2] = {score_row(melody[i].pitch), score_row(melody[j].pitch)};
        const int away = rows[0] != 0 && rows[1] != 0 ? 0 : rows[0] != 1 && rows[1] != 1 ? 1 : 2, score = scores_get((uint8_t)head);
        before = beat + 4;
        int done = 0;
        while (ticks < (int)((uint64_t)starts[bite + 2] * ROUND_TICKS / SCORE_RATE) + 12) {
            device_run(us);
            device_fill(0);
            if (done < 2 && heard() >= (int32_t)starts[bite + done] + off[done] * SCORE_RATE / ROUND_TICKS) {
                round_press(head);
                done++;
            }
            for (int n = round_clock(&device.tune); n > 0; n--) {
                for (note_t *q = notes_get_first(); q; q = q->next) {
                    q->player = PLAYER_MAX;
                    q->type = NOTES_TYPE_STANDARD;
                    q->state = q->beat == beat ? rows[0] : q->beat == beat + 1 ? rows[1] : away;
                }
                round_hold(head, rows[scores_get((uint8_t)head) > score]);
                round_step();
            }
        }
        *tried += 2;
        *eaten += scores_get((uint8_t)head) - score;
    }
}

static void check_presses(int r)
{
    static const struct { const char *name; unsigned us; } rates[3] = {{"50", 20000}, {"59.94", 16683}, {"60", 16667}};
    int first[2] = {-WIDEST, -WIDEST}, last[2] = {WIDEST, WIDEST};
    port_level = DIFF_EASY;
    for (int pos = 0; pos < PLAYER_MAX; pos++)
        for (int off = -WIDEST; off <= WIDEST; off += off >= -8 && off < 8 ? 1 : 4) {
            int eaten[2] = {0}, tried[2] = {0};
            press_round(pos, off, rates[r].us, eaten, tried);
            for (int fast = 0; fast < 2; fast++)
                if (eaten[fast] != tried[fast]) {
                    if (off < 0 && off >= first[fast])
                        first[fast] = off + 1;
                    if (off >= 0 && off <= last[fast])
                        last[fast] = off - 1;
                    CHECK(off < -6 || off > 6, "a press %d steps from the beat, place %d, %s: %d of %d bites", off, pos,
                          fast ? "fast" : "calm", eaten[fast], tried[fast]);
                }
        }
    printf("presses at %s: all bite from %d to %d steps when calm, from %d to %d when fast\n", rates[r].name, first[0], last[0],
           first[1], last[1]);
    int eaten = 0, tried = 0;
    for (int pos = 0; pos < PLAYER_MAX; pos++)
        for (int k = 0; k < 9; k++) {
            const int off[2] = {k / 3 * 6 - 6, k % 3 * 6 - 6};
            press_pairs(pos, off, rates[r].us, &eaten, &tried);
        }
    printf("notes on neighbouring fast beats at %s, presses 6 steps early, on the beat or 6 late: %d of %d bites\n", rates[r].name, eaten, tried);
    CHECK(eaten == tried && tried > 0, "a head that eats loses the next press");
}

/* ---- the pause, the end */

static void check_pause(void)
{
    for (int i = 0; i < PLAYER_MAX; i++)
        round_human[i] = true;
    round_start(3);
    for (int i = 0; i < 100; i++)
        round_step();
    round_press(0);
    round_pause(true);
    round_press(1);
    round_pause(false);
    round_step();
    CHECK(hydras[0].animation == HYDRA_ANIMATION_NONE && hydras[1].animation == HYDRA_ANIMATION_NONE, "a press before or in a pause bites after it");
    round_press(2);
    round_step();
    CHECK(hydras[2].animation == HYDRA_ANIMATION_OPEN, "a press does not bite");
    round_press(3);
    round_start(4);
    round_step();
    CHECK(hydras[3].animation == HYDRA_ANIMATION_NONE, "a press before the start bites in the round");
}

/* Every result with scores from -2 to 2: who has the most wins, all of them when they are equal. */
static void check_winners(void)
{
    int shared = 0;
    for (int k = 0; k < 625; k++) {
        int best = -2, heads = 0;
        for (int i = 0, rest = k; i < PLAYER_MAX; i++, rest /= 5) {
            scores[i] = (int16_t)(rest % 5 - 2);
            best = scores[i] > best ? scores[i] : best;
        }
        scores_get_winner();
        for (int i = 0; i < PLAYER_MAX; i++) {
            heads += scores[i] == best;
            CHECK(score_is_winner((PlyNum)i) == (scores[i] == best), "with %d %d %d %d head %d %s", scores[0], scores[1], scores[2], scores[3], i,
                  scores[i] == best ? "does not win" : "wins");
        }
        shared += heads > 1;
    }
    scores_reset();
    printf("winners: 625 results, %d of them shared\n", shared);
}

/* ---- a match: the points of all rounds, the last one's twice */

static void check_match(void)
{
    static const int rounds[MATCH_LONGEST][PLAYER_MAX] = {{4, -1, 7, 0}, {3, 0, -2, 5}, {-3, 6, 1, 2}, {8, 2, 2, 2}, {1, 9, 0, -4}};
    for (match_length = 1; match_length <= MATCH_LONGEST; match_length += 2) {
        int sum[PLAYER_MAX] = {0};
        match_start();
        CHECK(match_round == 1 && !match_points[0] && !match_points[1] && !match_points[2] && !match_points[3], "a new match does not begin at 0");
        for (match_round = 1; match_round <= match_length; match_round++) {
            const int times = match_length > 1 && match_round == match_length ? 2 : 1;
            CHECK(match_last() == (match_round == match_length) && match_factor() == times, "round %d of %d counts %d times", match_round,
                  match_length, match_factor());
            for (int i = 0; i < PLAYER_MAX; i++) {
                scores[i] = (int16_t)rounds[match_round - 1][i];
                sum[i] += scores[i] * times;
            }
            match_add();
        }
        printf("match of %d: points %d %d %d %d, won by", match_length, match_points[0], match_points[1], match_points[2], match_points[3]);
        for (int i = 0; i < PLAYER_MAX; i++) {
            CHECK(match_points[i] == sum[i], "head %d has %d points, not %d", i, match_points[i], sum[i]);
            if (match_wins(i))
                printf(" %d", i + 1);
        }
        printf("\n");
    }
    int shared = 0;
    for (int k = 0; k < 625; k++) {
        int best = -4, heads = 0;
        for (int i = 0, rest = k; i < PLAYER_MAX; i++, rest /= 5) {
            match_points[i] = rest % 5 - 4;
            best = match_points[i] > best ? match_points[i] : best;
        }
        for (int i = 0; i < PLAYER_MAX; i++) {
            heads += match_wins(i);
            CHECK(match_wins(i) == (match_points[i] == best), "with %d %d %d %d points head %d", match_points[0], match_points[1], match_points[2],
                  match_points[3], i);
        }
        shared += heads > 1;
    }
    scores_reset();
    printf("winners of a match: 625 results, %d of them shared\n", shared);
}

/* Everybody bites all the time, or the computer plays. */
static void check_end(void)
{
    for (int people = 0; people < 2; people++) {
        int least = 1 << 30, most = 0;
        port_level = DIFF_HARD;
        for (uint32_t seed = 1; seed <= 25; seed++) {
            for (int i = 0; i < PLAYER_MAX; i++)
                round_human[i] = people;
            round_start(seed);
            do
                for (int i = 0; i < PLAYER_MAX; i++)
                    round_press(i);
            while (round_step());
            least = ticks < least ? ticks : least;
            most = ticks > most ? ticks : most;
        }
        const int end = (int)((uint64_t)round_samples() * ROUND_TICKS / SCORE_RATE);
        printf("end, %s: %d to %d steps, the tune has %d\n", people ? "all bite all the time" : "the computer plays", least, most, end);
        CHECK(least >= end && most <= end + END_TICKS, "a round does not end with the tune");
    }
}

/* ---- how strong the computer players are, against models of people, and against one who presses all the time, in any row */

typedef struct { int first, last; } Place;
static uint64_t hash;

/* person NULL: the one who presses all the time. */
static Place play_rounds(int level, const Skill *person, int rounds, uint32_t seed)
{
    Place p = {0};
    port_level = level;
    for (int q = 0; q < rounds; q++) {
        for (int i = 0; i < PLAYER_MAX; i++)
            round_human[i] = i == 0;
        round_start(seed * 1000003u + (uint32_t)q * 7919u);
        do {
            port_input_t in = {.row = held[0], .bite = true};
            if (person)
                bot_think(0, person, &in);
            else if (ticks % 25 == 0)       /* a fast beat */
                in.row = rand() % STATE_COUNT;
            round_hold(0, in.row);
            if (in.bite)
                round_press(0);
        } while (round_step());
        int better = 0, worse = 0;
        for (int i = 0; i < PLAYER_MAX; i++) {
            const int s = scores_get((uint8_t)i);
            better += s > scores_get(0);
            worse += s < scores_get(0);
            hash = (hash ^ (uint8_t)(s + 100)) * UINT64_C(1099511628211);
        }
        p.first += better == 0;
        p.last += worse == 0;
    }
    return p;
}

static void strength(int level, int rounds, uint32_t seed)
{
    static const struct { const char *name; Skill skill; } people[4] = {
        {"clumsy", {45, 22, 15, 45, 15}}, {"average", {65, 16, 45, 25, 6}}, {"good", {93, 8, 90, 5, 0}}, {"pressing", {0}}};
    static const char *const levels[3] = {"EASY", "NORMAL", "HARD"};
    hash = UINT64_C(14695981039346656037);
    printf("%s, %d rounds each, seed %u:", levels[level], rounds, (unsigned)seed);
    for (int k = 0; k < 4; k++) {
        const Place p = play_rounds(level, k < 3 ? &people[k].skill : NULL, rounds, seed);
        printf(" %s first %d %%, last %d %%;", people[k].name, p.first * 100 / rounds, p.last * 100 / rounds);
    }
    printf(" scores %016llx\n", (unsigned long long)hash);
}

static void part(int k)
{
    hydra_init();
    notes_init();
    effects_init();
    if (k == 0) {
        check_score();
        check_beats();
        check_clock();
        check_pause();
        check_winners();
    } else if (k < 4) {
        check_presses(k - 1);
    } else if (k == 4) {
        check_end();
    } else if (k < 8) {
        strength(k - 5, 25, 1);
    } else {
        check_match();
    }
}

int main(int argc, char **argv)
{
    if (argc == 4 && !strcmp(argv[1], "strength")) {
        hydra_init();
        notes_init();
        effects_init();
        for (int level = 0; level < 3; level++)
            strength(level, atoi(argv[2]), (uint32_t)atoi(argv[3]));
        return 0;
    }
    if (argc == 3 && !strcmp(argv[1], "part")) {
        part(atoi(argv[2]));
        return bad != 0;
    }
    for (int k = 0; k < 9; k++)
        part(k);
    printf("%s\n", bad ? "FAILED" : "all right");
    return bad != 0;
}
