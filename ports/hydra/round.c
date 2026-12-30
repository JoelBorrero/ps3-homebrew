/* See round.h. */
#include "round.h"

#include "effects.h"
#include "hydra.h"
#include "logic.h"
#include "notes.h"
#include "score.h"
#include "ui.h"

#define NOTE_FRONT_X 202        /* where a note is on its beat: at the lips of the front head */
#define NOTE_AHEAD 800          /* in 1/256 of a beat: a note comes in outside of the picture */
#define LAST_BEATS 3            /* nobody presses any more in the last beats */
#define END_TICKS 240           /* the longest wait for a swap after that */

/* The samples that the device has taken and that nobody has heard yet: the runtime keeps the PS3's port full, 72 to 75 ms, and has the
 * rest of a block of 512 samples, 0 to 23 ms. If the sound comes late on a TV, this is the number to change. */
#define HELD (SCORE_RATE * 85 / 1000)
#define DEAD 30                 /* pictures without a new sample until the round goes on alone */
#define STEP 256                /* the clock counts in 1/256 of a step */

hydraharmonics_stage_t stage;
bool pause;
hydraharmonics_speed_t game_speed;
port_input_t port_input[PLAYER_MAX];
AiDiff port_level = DIFF_EASY;
bool round_human[PLAYER_MAX];

static uint32_t starts[BEATS + 1];      /* each beat's first sample, and the end */
static int ticks, over, held[PLAYER_MAX];
static bool pressed[PLAYER_MAX];
static int next_tone, next_step;        /* of the melody: the first tone whose note is not there yet, and its place in half beats */

static struct {
    uint32_t last;
    int still;                  /* pictures since a new sample came */
    int late;                   /* how far the picture is behind the sound, smoothed, in 1/STEP */
    bool fresh;                 /* late has no value yet */
} watch;

/* ---- random numbers */

static uint32_t dice = 1;

void port_srand(uint32_t seed)
{
    dice = seed * 2654435769u + 1;
}

int port_rand(void)
{
    dice = dice * 1664525u + 1013904223u;
    return (int)(dice >> 16 & 0x7fff);
}

/* ---- the clock */

uint32_t round_samples(void)
{
    uint32_t n = 0;
    for (int b = 0; b < BEATS; b++)
        n += beat_samples(b);
    return n;
}

static uint32_t sample_of(int tick)
{
    return (uint32_t)((uint64_t)tick * SCORE_RATE / ROUND_TICKS);
}

int round_beat(void)
{
    const uint32_t s = sample_of(ticks);
    int b = 0;
    while (b < BEATS && starts[b + 1] <= s)
        b++;
    return b == BEATS ? BEATS * 256 : b * 256 + (int)((s - starts[b]) * 256 / (starts[b + 1] - starts[b]));
}

int round_ticks(void)
{
    return ticks;
}

int round_clock(uint32_t *at)
{
    if (!at)
        return 1;
    if (*at == watch.last) {
        if (watch.still < DEAD)
            watch.still++;
        if (watch.still == DEAD)
            return 1;
    } else {
        if (watch.still == DEAD) {
            *at = sample_of(ticks) + HELD;
            watch.fresh = true;
        }
        watch.still = 0;
        watch.last = *at;
    }
    const int late = (int)(((int64_t)*at - HELD) * ROUND_TICKS * STEP / SCORE_RATE) - ticks * STEP;
    if (watch.fresh || late > 8 * STEP || late < -8 * STEP)
        watch.late = late;
    else
        watch.late += (late - watch.late) / 8;
    watch.fresh = false;
    const int n = watch.late < -STEP * 3 / 4 ? 0 : watch.late > 12 * STEP ? 4 : watch.late > STEP * 3 / 4 ? 2 : 1;
    watch.late -= (n - 1) * STEP;
    return n;
}

/* ---- the notes, from the tune */

static void add_note(int row, int beat)
{
    const PlyNum player = note_get_free();
    const notes_types_t type = note_get_random_type(player);
    notes_add(player, type, (hydraharmonics_state_t)row, beat);
}

static void follow_tune(int beat)
{
    while (next_tone < (int)(sizeof melody / sizeof *melody) && next_step * 128 < beat + NOTE_AHEAD) {
        const Tone *t = &melody[next_tone++];
        const int at = next_step / 2, row = score_row(t->pitch);
        next_step += t->steps;
        if (!t->seen)
            continue;
        notes_add_more();
        add_note(row, at);
        if (port_level != DIFF_EASY && rand() % 4 == 0) {       /* upstream's NOTE_CHANCE_DOUBLE */
            const int other = (row + 1 + rand() % 2) % STATE_COUNT;
            add_note(other, at);
        }
        notes_add_more();
    }
}

/* A note moves 48 pixels in a beat, the distance of two heads: it is at each head's lips on a beat. */
static void place_notes(int beat)
{
    for (note_t *n = notes_get_first(); n; n = n->next)
        n->x = NOTE_FRONT_X + (float)((n->beat * 256 - beat) * HYDRA_HEAD_WIDTH) / 256.0f;
}

/* ---- the round */

void round_start(uint32_t seed)
{
    port_srand(seed);
    for (int b = 0; b < BEATS; b++)
        starts[b + 1] = starts[b] + beat_samples(b);
    ticks = over = next_tone = next_step = 0;
    watch.last = watch.still = 0;
    watch.fresh = true;
    pause = false;
    stage = STAGE_GAME;
    game_speed = NOTE_SPEED_SLOW;
    hydra_reset();
    notes_reset();
    effects_destroy_all();
    scores_reset();
    bot_reset();
    for (int i = 0; i < PLAYER_MAX; i++) {
        held[i] = STATE_MID;
        pressed[i] = false;
    }
}

void round_hold(int head, int row)
{
    held[head] = row;
}

void round_press(int head)
{
    if (!pause)
        pressed[head] = true;
}

void round_pause(bool on)
{
    pause = on;
    for (int i = 0; i < PLAYER_MAX; i++)
        pressed[i] = false;
}

bool round_paused(void)
{
    return pause;
}

static void ask_players(void)
{
    for (int i = 0; i < PLAYER_MAX; i++) {
        port_input[i] = (port_input_t){.row = STATE_MID, .bite = false};
        if (!over) {
            if (round_human[i])
                port_input[i] = (port_input_t){.row = held[i], .bite = pressed[i]};
            else
                bot_think(i, &bot_levels[port_level], &port_input[i]);
        }
        pressed[i] = false;
    }
}

bool round_step(void)
{
    ticks++;
    const int beat = round_beat();
    game_speed = beat < (LEAD_IN + CALM) * 256          ? NOTE_SPEED_SLOW
                 : beat < (LEAD_IN + CALM + RUSH) * 256 ? NOTE_SPEED_MID
                                                        : NOTE_SPEED_FAST;
    follow_tune(beat);
    place_notes(beat);
    ask_players();
    if (ticks & 1) {            /* these made 30 steps a second */
        notes_move();
        hydra_shell_bounce();
        ui_animate();
        effects_animate();
    }
    note_hit_detection();
    hydra_step();
    hydra_move();
    hydra_adjust_hats();
    if (beat >= (BEATS - LAST_BEATS) * 256)
        over++;
    if (beat < BEATS * 256 || !(hydra_get_all_animation_states(HYDRA_ANIMATION_NONE) || over > END_TICKS))
        return true;
    notes_reset();
    scores_get_winner();
    stage = STAGE_END;
    return false;
}
