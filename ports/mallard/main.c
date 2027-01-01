/* Mallard's SDL2 part for the PS3 (ticket 063; docs/mallard.md), written for this project: screens, pictures and the way from one to the
 * next around upstream's rules, in place of upstream's own. It is built for the Switch with SDL2 and translated, as Hydra Harmonics is.
 * The round itself is in round.c, the match in match.c; controllers, sound and text are in files of their own.
 *
 * Everything is drawn into one texture of 320x240, which each frame copies 3 times larger to the middle of the 1280x720 window: that
 * plain copy is what the PS3's RSX scales (042). */
#include "main.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "match.h"
#include "pads.h"
#include "round.h"
#include "sequence_game.h"
#include "sequence_game_duck.h"
#include "sequence_game_graphics.h"
#include "sequence_game_snowman.h"
#include "sound.h"
#include "text.h"

/* libnx's: opens the program's files as romfs:/. */
uint32_t romfsMountSelf(const char *name);

#define W 320
#define H 240

SDL_Renderer *ren;

void fail(const char *what, const char *name)
{
    printf("mallard: %s %s\n", what, name);
    fflush(stdout);
    exit(1);
}

uint8_t *read_file(const char *dir, const char *name, const char *ext, size_t *size)
{
    char path[96];
    snprintf(path, sizeof path, "romfs:/%s/%s%s", dir, name, ext);
    uint8_t *data = SDL_LoadFile(path, size);
    if (!data)
        fail("cannot read", path);
    return data;
}

SDL_Texture *texture(int access, int w, int h, SDL_BlendMode blend)
{
    SDL_Texture *t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, access, w, h);
    if (!t)
        fail("no texture:", SDL_GetError());
    SDL_SetTextureBlendMode(t, blend);
    return t;
}

uint8_t *n64_read_sprite(const char *name, size_t *size)
{
    return read_file("sheets", name, ".rgba", size);
}

void n64_bad_sprite(const char *name)
{
    fail("not a sprite:", name);
}

enum { T_ROUND, T_LAST, T_MENU, S_SWING, S_HIT, S_DOWN, S_QUACK, S_COUNT, S_GO, S_STOP, S_WIN, S_TICK, SOUND_FILES };
static const sound_file_t sound_files[SOUND_FILES] = {
    {"round", 100}, {"last", 110}, {"menu", 70}, {"swing", 81}, {"hit", 115}, {"down", 115},
    {"quack", 115}, {"count", 115}, {"go", 115}, {"stop", 115}, {"win", 115}, {"tick", 115}};
#define QUIET_FILE "mallard-music-off"

/* The fast tune has the length of the round's end. The round's tune is a little shorter than the time before it: on a PS3 with 59.94
 * pictures a second it would start again for a moment, so it does not start again near its end. */
#define LAST_TUNE 600
#define NO_NEW_START 30

/* ---- the state of the program -------------------------------------------------- */

typedef enum { TITLE, WHO, RULES, PLAY, RESULT } Screen;
static Screen screen;
static uint32_t pictures;               /* since the start */
static int after;                       /* pictures since the round's end */
static bool paused;
static bool slaps[PLAYERS];             /* pressed since the last step */
static bool person_won[PLAYERS];        /* who played to the round's end, or joined on its board */
static bool ending;                     /* END MATCH was pressed once; the second time ends it */

static bool rule_shown;                 /* HOW TO PLAY */
static int rules_for;                   /* the duck whose player opened it */
static bool rules_then_play;            /* it came by itself, before the first round */
static uint32_t rules_since;            /* the picture */

/* ---- what the rules tell --------------------------------------------------------- */

/* "+2" and "-1" rise from the ducks. */
#define POPS 12
#define POP_TIME 40
static struct {
    int x, y, left, ink;
    const char *s;
} pops[POPS];
static int next_pop;

static void pop(int duck, int ink, const char *s)
{
    const Duck *d = get_duck_by_id(duck);
    pops[next_pop].x = (int)d->x + 16;
    pops[next_pop].y = (int)d->y - 14;
    pops[next_pop].left = POP_TIME;
    pops[next_pop].ink = ink;
    pops[next_pop].s = s;
    next_pop = (next_pop + 1) % POPS;
}

void port_event(port_event_t what, int duck)
{
    switch (what) {
    case PORT_SWING: sound_play(S_SWING); break;
    case PORT_HIT:   sound_play(S_HIT); break;
    case PORT_DOWN:  sound_play(S_DOWN); pop(duck, duck, "+2"); break;
    case PORT_QUACK: sound_play(S_QUACK); break;
    case PORT_LOST:  pop(duck, WHITE, "-1"); break;
    }
}

/* ---- the pictures ------------------------------------------------------------------ */

static SDL_Texture *frame;              /* the whole picture */
static sprite_t *park, *snow, *marks, *duck_sheets[DUCKS];

/* A duck's sheet has two rows for each of these, to the left and to the right. draw.py has the same order. */
enum { A_WALK, A_RUN, A_IDLE, A_SLAP, A_HURT, A_MISS };
#define SIDE 32                         /* of a duck */
#define MARK 11

static void draw_duck(int duck, int act, int step, bool right, int x, int y)
{
    rdpq_sprite_blit(duck_sheets[duck], (float)x, (float)y,
                     &(rdpq_blitparms_t){.s0 = SIDE * step, .t0 = SIDE * (2 * act + right), .width = SIDE, .height = SIDE});
}

static void draw_snowman(bool broken, bool hit, int step, int x, int y)
{
    rdpq_sprite_blit(snow, (float)x, (float)y,
                     &(rdpq_blitparms_t){.s0 = SNOWMAN_SPRITE_WIDTH * step, .t0 = SNOWMAN_SPRITE_HEIGHT * (2 * broken + hit),
                                         .width = SNOWMAN_SPRITE_WIDTH, .height = SNOWMAN_SPRITE_HEIGHT});
}

/* Each player's mark, white or in the player's colour. */
static void draw_mark(int duck, int x, int y, bool coloured)
{
    rdpq_sprite_blit(marks, (float)x, (float)y, &(rdpq_blitparms_t){.s0 = MARK * duck, .t0 = MARK * coloured, .width = MARK, .height = MARK});
}

static void name_of(char *s, size_t size, int duck, bool is_person)
{
    if (is_person)
        snprintf(s, size, "P%c", '1' + duck);
    else
        snprintf(s, size, "CPU");
}

static void draw_game_duck(const Duck *d)
{
    static const struct { uint8_t act, steps, pictures; } look[] = {
        [DUCK_IDLE] = {A_IDLE, SEQUENCE_GAME_MALLARD_IDLE_FRAMES, 8},
        [DUCK_WALK] = {A_WALK, SEQUENCE_GAME_MALLARD_WALK_FRAMES, 4},
        [DUCK_SLAP] = {A_SLAP, SEQUENCE_GAME_MALLARD_SLAP_FRAMES, 4},
        [DUCK_RUN] = {A_RUN, SEQUENCE_GAME_MALLARD_RUN_FRAMES, 4},
        [DUCK_DAMAGE] = {A_HURT, SEQUENCE_GAME_MALLARD_DAMAGE_FRAMES, 4},
        [DUCK_MISS] = {A_MISS, SEQUENCE_GAME_MALLARD_MISS_FRAMES, 6}};
    draw_duck(d->id, look[d->action].act, d->frames / look[d->action].pictures % look[d->action].steps, d->direction == RIGHT, (int)d->x,
              (int)d->y);
}

/* Ducks and snowmen, the lower ones in front. Upstream's lists are in that order. */
static void draw_game(void)
{
    const Snowman *s = snowmen;
    const Duck *d = ducks;
    while (s || d) {
        if (!s || (d && d->collision_box_y2 < s->collision_box_y2)) {
            draw_game_duck(d);
            d = d->next;
            continue;
        }
        const bool hit = s->action == SNOWMAN_DAMAGE;
        draw_snowman(s->health < 2, hit, hit ? s->frames / 4 % SEQUENCE_GAME_SNOWMAN_DAMAGE_FRAMES : s->frames / 8 % SEQUENCE_GAME_SNOWMAN_IDLE_FRAMES,
                     (int)s->x, (int)s->y);
        s = s->next;
    }
}

/* Whose duck it is, and the numbers that rise. They come after the signs, and stay under them. */
#define UNDER_SIGNS 30

static void draw_over_ducks(void)
{
    for (int i = 0; i < DUCKS; i++) {
        const Duck *d = get_duck_by_id(i);
        const int x = (int)d->x + 16, y = (int)d->y - 6 < UNDER_SIGNS ? UNDER_SIGNS : (int)d->y - 6;
        if (person(i) && (round_ticks() < ROUND_COUNT + 120 || paused)) {
            char s[8];
            name_of(s, sizeof s, i, true);
            const int wide = text_width(0, s);
            draw_mark(i, x - 14, y, true);
            text(x - 1 + wide <= W ? x - 1 : x - 16 - wide, y + 2, 0, i, s);    /* at the right edge before the mark */
        } else {
            draw_mark(i, x - 5, y, true);
        }
    }
    for (int i = 0; i < POPS; i++)
        if (pops[i].left) {
            int x = pops[i].x, y = pops[i].y - (POP_TIME - pops[i].left) / 4;
            if (y < UNDER_SIGNS) {      /* beside the mark, which cannot go higher either */
                x += x < W - 40 ? 18 : -18;
                y = UNDER_SIGNS;
            }
            centred(x, y, 0, pops[i].ink, pops[i].s);
        }
}

static void box(color_t colour, int x, int y, int w, int h)
{
    rdpq_set_mode_fill(colour);
    rdpq_fill_rectangle((float)x, (float)y, (float)(x + w), (float)(y + h));
}

static void panel(int x, int y, int w, int h)
{
    box(RGBA32(28, 24, 36, 255), x, y, w, h);
    box(RGBA32(240, 246, 252, 255), x + 2, y + 2, w - 4, h - 4);
    box(RGBA32(44, 58, 92, 255), x + 4, y + 4, w - 8, h - 8);
}

/* Each player's points in this round. A sign is drawn when it changes, and copied. */
#define SIGN_W 38
#define SIGN_H 28
static SDL_Texture *signs;

static void draw_sign(int duck)
{
    static const color_t cloth[DUCKS] = {{178, 30, 50, 255}, {34, 120, 52, 255}, {42, 84, 190, 255}, {160, 108, 16, 255}};
    static const int left[DUCKS] = {6, 50, 232, 276};
    static int shown[DUCKS];            /* 0: nothing yet */
    const bool who = screen == RESULT ? person_won[duck] : person(duck);
    const int points = round_points(duck), now = 2 * points + who + 1000, x = SIGN_W * duck;
    if (shown[duck] != now) {
        char s[16];
        shown[duck] = now;
        SDL_SetRenderTarget(ren, signs);
        box(RGBA32(28, 24, 36, 255), x, 0, SIGN_W, SIGN_H);
        box(cloth[duck], x + 1, 1, SIGN_W - 2, SIGN_H - 2);
        name_of(s, sizeof s, duck, who);
        draw_mark(duck, x + 1, 1, false);
        centred(x + 24, 2, 0, WHITE, s);
        snprintf(s, sizeof s, "%d", points);
        centred(x + 19, points < 100 ? 11 : 15, points < 100, WHITE, s);
        SDL_SetRenderTarget(ren, frame);
    }
    SDL_RenderCopy(ren, signs, &(SDL_Rect){x, 0, SIGN_W, SIGN_H}, &(SDL_Rect){left[duck], 0, SIGN_W, SIGN_H});
}

/* The seconds that are left; the last ten in yellow and red. */
static void draw_time(void)
{
    char s[16];
    const int ticks = round_ticks(), left = ticks < ROUND_COUNT ? ROUND_PLAYS : ROUND_COUNT + ROUND_PLAYS - ticks;
    const int seconds = left <= 0 ? 0 : (left + 59) / 60;
    panel(136, 0, 48, 26);
    snprintf(s, sizeof s, "%d", seconds);
    centred(W / 2, 5, 1, seconds > 10 ? WHITE : ticks / 15 % 2 ? 0 : GOLD, s);
}

static void draw_title(void)
{
    huge(W / 2, 44, WHITE, "MALLARD");
    centred(W / 2, 86, 0, GOLD, "SLAP THE SNOWMEN!");
    for (int i = 0; i < DUCKS; i++)
        draw_duck(i, A_WALK, (int)(pictures / 4 + 2 * (unsigned)i) % 8, true, (int)((pictures / 2 + 90 * (unsigned)i) % 370) - 40, 110 + 12 * (i % 2));
    if (pictures / 32 % 2 == 0)
        centred(W / 2, 160, 1, WHITE, "PRESS START");
    centred(W / 2, 200, 0, WHITE, "FROM THE N64BREW GAME JAM 2024");
    centred(W / 2, 213, 0, WHITE, "SELECT: LEAVE");
}

static const char *music_line(void)
{
    return sound_quiet ? "SQUARE: MUSIC OFF" : "SQUARE: MUSIC ON";
}

static void draw_who(void)
{
    static const char *const levels[3] = {"LEFT, RIGHT: COMPUTER EASY", "LEFT, RIGHT: COMPUTER NORMAL", "LEFT, RIGHT: COMPUTER HARD"};
    static const char *const rounds[3] = {"UP, DOWN: 1 ROUND", "UP, DOWN: 3 ROUNDS", "UP, DOWN: 5 ROUNDS"};
    panel(20, 24, 280, 202);
    centred(W / 2, 32, 1, GOLD, "WHO PLAYS?");
    for (int i = 0; i < DUCKS; i++) {
        const int middle = 64 + 64 * i;
        char s[16];
        name_of(s, sizeof s, i, person(i));
        const int left = middle - (MARK + 2 + text_width(1, s)) / 2;
        draw_duck(i, person(i) ? A_WALK : A_IDLE, person(i) ? (int)(pictures / 4 % 8) : 0, true, middle - 16, 56);
        draw_mark(i, left, 94, true);
        text(left + MARK + 2, 92, 1, person(i) ? i : WHITE, s);
    }
    centred(W / 2, 114, 0, WHITE, "PRESS CROSS TO JOIN");
    centred(W / 2, 132, 0, GOLD, rounds[match_length / 2]);
    centred(W / 2, 145, 0, GOLD, levels[port_level]);
    centred(W / 2, 161, 0, WHITE, music_line());
    centred(W / 2, 174, 0, WHITE, "TRIANGLE: HOW TO PLAY");
    centred(W / 2, 196, 0, GOLD, "START: PLAY   CIRCLE: BACK");
}

/* The buttons of HOW TO PLAY. When it comes by itself they wait: two people who press START one after the other still see it. */
#define RULES_AFTER 30

static bool rules_buttons(void)
{
    return !rules_then_play || pictures - rules_since >= RULES_AFTER;
}

static void draw_rules(void)
{
    const int c = rules_for, other = (c + 1) % DUCKS, step = (int)(pictures / 8);
    panel(20, 24, 280, 202);
    centred(W / 2, 32, 1, GOLD, "HOW TO PLAY");
    draw_duck(c, A_WALK, step * 2 % 8, true, 30, 46);
    text(92, 54, 0, WHITE, "D-PAD OR STICK: WALK");
    text(92, 66, 0, WHITE, "HOLD SQUARE: RUN");
    draw_duck(c, A_SLAP, step % 3, true, 30, 76);
    draw_snowman(step / 3 % 2, false, 0, 62, 82);
    text(92, 84, 0, WHITE, "CROSS: SLAP");
    text(92, 96, 0, GOLD, "TWO SLAPS: +2 POINTS");
    draw_duck(c, A_SLAP, step % 3, true, 30, 106);
    draw_duck(other, A_HURT, step % 3, false, 54, 106);
    text(92, 114, 0, WHITE, "SLAP A DUCK:");
    text(92, 126, 0, GOLD, "TAKE 1 OF ITS POINTS");
    draw_duck(c, A_MISS, step % 4, true, 30, 136);
    text(92, 150, 0, WHITE, "A MISS COSTS TIME");
    draw_mark(c, 41, 173, true);
    text(92, 175, 0, WHITE, "YOUR MARK. 60 SECONDS!");
    if (rules_buttons())
        centred(W / 2, 200, 0, GOLD, rules_then_play ? "CROSS: PLAY   CIRCLE: BACK" : "CROSS: BACK");
}

/* The line for the button that ends the match: it has to be pressed twice. */
static const char *end_line(const char *first)
{
    return ending ? "AGAIN: END MATCH" : first;
}

static void draw_pause(void)
{
    char s[40];
    panel(80, 70, 160, 90);
    centred(W / 2, 77, 1, GOLD, "PAUSE");
    if (pads_out) {
        int x = W / 2 + 4;
        for (int i = 0; i < PLAYERS; i++)
            x -= pads_out >> i & 1 ? 10 : 0;
        centred(W / 2, 99, 0, WHITE, "CONTROLLER OFF:");
        for (int i = 0; i < PLAYERS; i++)
            if (pads_out >> i & 1) {
                name_of(s, sizeof s, i, true);
                text(x, 111, 0, i, s);
                x += 21;
            }
    } else {
        if (match_length > 1) {
            snprintf(s, sizeof s, "ROUND %d OF %d", match_round, match_length);
            centred(W / 2, 99, 0, GOLD, s);
        }
        centred(W / 2, 112, 0, WHITE, music_line());
    }
    centred(W / 2, 126, 0, WHITE, "START: GO ON");
    centred(W / 2, 139, 0, WHITE, match_length > 1 ? end_line("SELECT: END MATCH") : "SELECT: MENU");
}

/* The round's points, and from round 2 on also those of the match so far. Then the buttons: until they are there nothing can be pressed. */
#define TOTALS_AT 200
#define BUTTONS_AFTER 60        /* pictures after the last board */
#define END_BUTTONS_AFTER 180   /* after a match's: somebody still slaps, and the others want to read it */
#define MENU_TUNE_AT 150

static bool match_end(void)
{
    return match_length > 1 && match_last();
}

static bool totals(void)
{
    return match_round > 1 && after > TOTALS_AT;
}

static bool buttons(void)
{
    return after > (match_round > 1 ? TOTALS_AT : 0) + (match_end() ? END_BUTTONS_AFTER : BUTTONS_AFTER);
}

static void draw_winner(int winner, int winners)
{
    char name[8], s[16];
    if (winners > 1) {
        centred(W / 2, 158, 1, WHITE, "A TIE!");
        return;
    }
    name_of(name, sizeof name, winner, person_won[winner]);
    snprintf(s, sizeof s, "%s WINS!", name);
    const int left = W / 2 - (MARK + 2 + text_width(1, s)) / 2;
    draw_mark(winner, left, 160, true);
    text(left + MARK + 2, 158, 1, winner, s);
}

static void draw_result(void)
{
    const bool all = totals();
    int points[DUCKS], order[DUCKS] = {0, 1, 2, 3}, winners = 0;
    char s[40];
    panel(84, 34, 152, 190);
    if (match_length == 1)
        snprintf(s, sizeof s, "THE ROUND");
    else if (all && match_last())
        snprintf(s, sizeof s, "THE MATCH");
    else if (all)
        snprintf(s, sizeof s, "AFTER %d OF %d", match_round, match_length);
    else if (match_last())
        snprintf(s, sizeof s, "ROUND %d: POINTS X2", match_round);
    else
        snprintf(s, sizeof s, "ROUND %d OF %d", match_round, match_length);
    centred(W / 2, 42, 0, GOLD, s);
    for (int i = 0; i < DUCKS; i++)
        points[i] = all ? match_points[i] : round_points(i) * match_factor();
    for (int i = 1; i < DUCKS; i++)     /* equal points stay in the players' order */
        for (int j = i; j > 0 && points[order[j]] > points[order[j - 1]]; j--) {
            const int t = order[j];
            order[j] = order[j - 1];
            order[j - 1] = t;
        }
    for (int i = 0; i < DUCKS; i++) {
        const int duck = order[i], y = 52 + 24 * i;
        const bool first = points[duck] == points[order[0]], wide = points[duck] > 999;
        winners += first;
        draw_duck(duck, first ? A_SLAP : A_IDLE, first ? after / 8 % 3 : after / 16 % 4, true, 88, y);
        draw_mark(duck, 122, y + 12, true);
        name_of(s, sizeof s, duck, person_won[duck]);
        text(136, y + 9, 1, duck, s);
        snprintf(s, sizeof s, "%d", points[duck]);
        text(226 - text_width(!wide, s), wide ? y + 13 : y + 9, !wide, WHITE, s);
    }
    if (match_last() && (all || match_length == 1))
        draw_winner(order[0], winners);
    else if (match_round + 1 == match_length)
        centred(W / 2, 162, 0, GOLD, "NEXT: POINTS X2");
    if (!buttons())
        return;
    if (match_last()) {
        centred(W / 2, 186, 0, WHITE, "START: AGAIN");
        centred(W / 2, 202, 0, WHITE, "CIRCLE: MENU");
        return;
    }
    snprintf(s, sizeof s, "CROSS: ROUND %d", match_round + 1);
    centred(W / 2, 184, 0, WHITE, s);
    centred(W / 2, 200, 0, WHITE, end_line("CIRCLE: END MATCH"));
}

/* The round's name and 3, 2, 1, GO!, TIME! in the middle of the park. */
static void draw_call(void)
{
    const int ticks = round_ticks();
    char s[40];
    if (ticks < ROUND_COUNT) {
        if (match_length > 1) {
            snprintf(s, sizeof s, "ROUND %d OF %d", match_round, match_length);
            centred(W / 2, 32, 1, WHITE, s);
            if (match_end())
                centred(W / 2, 50, 1, GOLD, "POINTS X2");
        }
        snprintf(s, sizeof s, "%d", (ROUND_COUNT - ticks + 59) / 60);
        huge(W / 2, 96, GOLD, s);
    } else if (ticks < ROUND_COUNT + 45) {
        huge(W / 2, 96, GOLD, "GO!");
    } else if (ticks >= ROUND_COUNT + ROUND_PLAYS) {
        huge(W / 2, 96, WHITE, "TIME!");
    }
}

static void draw(void)
{
    SDL_SetRenderTarget(ren, frame);
    rdpq_sprite_blit(park, 0, 0, NULL);
    if (screen == PLAY || screen == RESULT) {
        draw_game();
        for (int i = 0; i < DUCKS; i++)
            draw_sign(i);
        draw_time();
        draw_over_ducks();
    }
    switch (screen) {
    case TITLE:  draw_title(); break;
    case WHO:    draw_who(); break;
    case RULES:  draw_rules(); break;
    case PLAY:
        if (paused)
            draw_pause();
        else
            draw_call();
        break;
    case RESULT: draw_result(); break;
    }
    SDL_SetRenderTarget(ren, NULL);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    SDL_RenderCopy(ren, frame, NULL, &(SDL_Rect){160, 0, 3 * W, 3 * H});
    SDL_RenderPresent(ren);
}

/* ---- from screen to screen --------------------------------------------------------- */

static void to_who(void)
{
    screen = WHO;
    pads_out = 0;
    sound_tune(T_MENU, true);
}

static void to_rules(int duck, bool then_play)
{
    screen = RULES;
    rules_for = duck;
    rules_then_play = then_play;
    rules_since = pictures;
    rule_shown = true;
}

static void set_pause(bool on)
{
    paused = on;
    pads_out = 0;
    memset(slaps, 0, sizeof slaps);
    sound_stop(on);
}

static void to_round(void)
{
    const unsigned named = pads_out;
    screen = PLAY;
    memset(pops, 0, sizeof pops);
    round_start(pictures);      /* when somebody presses is the only chance in it */
    sound_tune(SOUND_NONE, false);
    set_pause(named != 0);      /* pulled out on the board */
    pads_out = named;
}

static void to_match(void)
{
    match_start();
    to_round();
}

static void to_result(void)
{
    int points[DUCKS];
    screen = RESULT;
    after = 0;
    for (int i = 0; i < DUCKS; i++) {
        person_won[i] = person(i);
        points[i] = round_points(i);
    }
    match_add(points);
    sound_play(S_WIN);
}

/* ---- buttons ------------------------------------------------------------------------ */

/* Steps of a round before START pauses it: until then it is the second person's who wanted to begin. */
#define NO_PAUSE 30

static void press_who(int duck, int button)
{
    switch (button) {
    case SDL_CONTROLLER_BUTTON_X:
        sound_turn_music();
        break;
    case SDL_CONTROLLER_BUTTON_DPAD_LEFT:
    case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: {
        const int level = (int)port_level + (button == SDL_CONTROLLER_BUTTON_DPAD_RIGHT ? 1 : -1);
        if (level >= DIFF_EASY && level <= DIFF_HARD) {
            port_level = (AiDiff)level;
            sound_play(S_TICK);
        }
        break;
    }
    case SDL_CONTROLLER_BUTTON_DPAD_UP:
    case SDL_CONTROLLER_BUTTON_DPAD_DOWN: {
        const int n = match_length + (button == SDL_CONTROLLER_BUTTON_DPAD_UP ? 2 : -2);
        if (n >= 1 && n <= MATCH_LONGEST) {
            match_length = n;
            sound_play(S_TICK);
        }
        break;
    }
    case SDL_CONTROLLER_BUTTON_Y:
        to_rules(duck, false);
        break;
    case SDL_CONTROLLER_BUTTON_START:
        if (rule_shown)
            to_match();
        else
            to_rules(duck, true);
        break;
    case SDL_CONTROLLER_BUTTON_B:
        screen = TITLE;
        break;
    }
}

static void press(int pad, int button)
{
    const bool cross = button == SDL_CONTROLLER_BUTTON_A, start = button == SDL_CONTROLLER_BUTTON_START;
    const bool circle = button == SDL_CONTROLLER_BUTTON_B;
    const int duck = player_of(pad);
    const bool sure = ending || match_length == 1;
    ending = false;
    if (duck < 0) {
        if (!cross && !start)
            return;
        int joined = pads_join(pad);
        if (joined < 0 && start)
            joined = pads_join_anyway(pad);
        if (joined < 0)
            return;
        person_won[joined] = true;
        sound_play(S_TICK);
        if (screen == TITLE)
            to_who();
        else if (screen == PLAY && paused && start)
            set_pause(false);
        return;
    }
    switch (screen) {
    case TITLE:
        if (cross || start)
            to_who();
        break;
    case WHO:
        press_who(duck, button);
        break;
    case RULES:
        if (!rules_buttons())
            break;
        if (rules_then_play && (cross || start))
            to_match();
        else if (cross || start || circle)
            to_who();
        break;
    case PLAY:
        if (start && (paused || round_ticks() >= NO_PAUSE))
            set_pause(!paused);
        else if (!paused && cross)
            slaps[duck] = true;
        else if (paused && button == SDL_CONTROLLER_BUTTON_X)
            sound_turn_music();
        else if (paused && button == SDL_CONTROLLER_BUTTON_BACK) {
            ending = !sure;
            if (sure)
                to_who();
        }
        break;
    case RESULT:
        if (!buttons())
            break;
        if (match_last() && start) {
            to_match();
        } else if (!match_last() && (cross || start)) {
            match_round++;
            to_round();
        } else if (circle) {
            ending = !(sure || match_last());
            if (!ending)
                to_who();
        }
        break;
    }
}

/* What each person holds, and whose pad is gone: then the computer plays, and a round stops until somebody goes on. */
static void look_at_pads(void)
{
    for (int i = 0; i < DUCKS; i++) {
        if (pads_lost(i)) {
            if (screen == PLAY && !paused)
                set_pause(true);
            if (screen == PLAY || screen == RESULT)
                pads_out |= 1u << i;
        }
        const pad_held_t held = pads_held(i);
        port_input[i] = (port_input_t){held.x, held.y, held.run, slaps[i]};
        port_human[i] = person(i);
    }
}

/* ---- the program ----------------------------------------------------------------- */

static void step_round(void)
{
    const int ticks = round_ticks();
    if (ticks < ROUND_COUNT && ticks % 60 == 0)
        sound_play(S_COUNT);
    if (ticks == ROUND_COUNT) {
        sound_play(S_GO);
        sound_tune(T_ROUND, true);
    }
    if (ticks == ROUND_COUNT + ROUND_PLAYS - LAST_TUNE - NO_NEW_START)
        sound_last_time();
    if (ticks == ROUND_COUNT + ROUND_PLAYS - LAST_TUNE)
        sound_tune(T_LAST, false);
    if (ticks == ROUND_COUNT + ROUND_PLAYS)
        sound_play(S_STOP);
    for (int i = 0; i < POPS; i++)
        pops[i].left -= pops[i].left > 0;
    const bool more = round_step();
    memset(slaps, 0, sizeof slaps);
    if (!more)
        to_result();
}

/* Everything up to the first picture. */
static void open_game(void)
{
    if (romfsMountSelf("romfs"))
        fail("no files:", "romfs");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER))
        fail("no SDL:", SDL_GetError());
    SDL_Window *window = SDL_CreateWindow("Mallard", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, 1280, 720, 0);
    ren = window ? SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : NULL;
    if (!ren)
        fail("no window:", SDL_GetError());
    n64_renderer = ren;
    frame = texture(SDL_TEXTUREACCESS_TARGET, W, H, SDL_BLENDMODE_NONE);
    signs = texture(SDL_TEXTUREACCESS_TARGET, SIGN_W * DUCKS, SIGN_H, SDL_BLENDMODE_NONE);
    park = sprite_load("rom:/mallard/park.sprite");
    snow = sprite_load("rom:/mallard/snowman.sprite");
    marks = sprite_load("rom:/mallard/marks.sprite");
    for (int i = 0; i < DUCKS; i++) {
        char path[40];
        snprintf(path, sizeof path, "rom:/mallard/duck-%d.sprite", i);
        duck_sheets[i] = sprite_load(path);
    }
    text_open();
    sound_open(sound_files, SOUND_FILES, QUIET_FILE);
    sound_tune(T_MENU, true);
    round_start(0);
}

/* The buttons, one step of the game, and its picture. False when the player leaves. tests/host/mallard_match calls it too. */
static bool show_picture(void)
{
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT)
            return false;
        if (e.type == SDL_CONTROLLERDEVICEADDED)
            pads_plug(e.cdevice.which);
        else if (e.type == SDL_CONTROLLERBUTTONDOWN && screen == TITLE && e.cbutton.button == SDL_CONTROLLER_BUTTON_BACK)
            return false;
        else if (e.type == SDL_CONTROLLERBUTTONDOWN)
            press(e.cbutton.which, e.cbutton.button);
    }
    look_at_pads();
    if (screen == PLAY && !paused)
        step_round();
    else if (screen == RESULT && ++after == MENU_TUNE_AT)
        sound_tune(T_MENU, true);
    draw();
    pictures++;
    return true;
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    open_game();
    while (show_picture())
        ;
    sound_close();
    SDL_Quit();
    return 0;
}
