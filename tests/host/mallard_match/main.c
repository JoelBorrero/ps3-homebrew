/* mallard_match (ticket 063): plays Mallard's matches natively. The game's own main.c and rules run on a small SDL2 (SDL.h, sdl.c): the
 * menus, whole matches, the boards, pauses, controllers that come and go, the marks, the signs and the tunes. Drawing is left out but in
 * the pictures that are looked at. Each case is a process of its own, because the game keeps its state in static variables. Made as
 * hydra_match.
 * On another CPU than x86-64 build it with -ffp-contract=off when the compiler is not GCC with -std=c11.
 *   mallard_match                 what the lane runs
 *   mallard_match <folder>        also writes each printed picture there as <case>-<name>.ppm, to look at
 *   mallard_match <folder> <from> <to>    only these cases, counted from 0 */
#define _POSIX_C_SOURCE 200809L
#include <sys/wait.h>
#include <unistd.h>

/* Upstream's files are not written for -Wextra. The port's own are checked as everything else. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wabsolute-value"
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wunused-variable"
#include "sequence_game_duck.c"
#include "sequence_game_initialize.c"
#include "sequence_game_input.c"
#include "sequence_game_snowman.c"
#pragma GCC diagnostic pop

#include "font8x8.c"
#include "match.c"
#include "n64.c"
#include "pads.c"
#include "round.c"
#include "sound.c"
#include "text.c"

#define main game_main
#include "game.c"
#undef main

#include "files.h"

static int bad;
static const char *case_name, *shots;

#define CHECK(ok) \
    do { \
        if (!(ok)) { \
            bad++; \
            printf("wrong, line %d: %s\n", __LINE__, #ok); \
        } \
    } while (0)

enum {
    CROSS = SDL_CONTROLLER_BUTTON_A, CIRCLE = SDL_CONTROLLER_BUTTON_B, SQUARE = SDL_CONTROLLER_BUTTON_X, TRIANGLE = SDL_CONTROLLER_BUTTON_Y,
    SELECT = SDL_CONTROLLER_BUTTON_BACK, START = SDL_CONTROLLER_BUTTON_START, UP = SDL_CONTROLLER_BUTTON_DPAD_UP,
    DOWN = SDL_CONTROLLER_BUTTON_DPAD_DOWN, TO_LEFT = SDL_CONTROLLER_BUTTON_DPAD_LEFT, TO_RIGHT = SDL_CONTROLLER_BUTTON_DPAD_RIGHT
};
#define GO ROUND_COUNT
#define END (ROUND_COUNT + ROUND_PLAYS)

/* ---- the players' hands */

static void run(int n)
{
    while (n-- > 0)
        CHECK(show_picture());
}

/* Two pictures: down, and up again. */
static void hit(int pad, int button)
{
    test_pads[pad].buttons |= 1u << button;
    run(1);
    test_pads[pad].buttons &= ~(1u << button);
    run(1);
}

static void plug(int pad)
{
    test_pads[pad].in = true;
    run(1);
}

static void pull(int pad)
{
    test_pads[pad] = (TestPad){0};
    run(1);
}

/* The next picture, drawn. */
static const uint8_t *draw_one(void)
{
    test_skip = NULL;
    run(1);
    test_skip = frame;
    return test_pixels(frame);
}

static void look(const char *name)
{
    uint64_t h = UINT64_C(14695981039346656037);
    const uint8_t *p = draw_one();
    for (int i = 0; i < 4 * W * H; i++)
        h = (h ^ p[i]) * UINT64_C(1099511628211);
    printf("  %s %016llx\n", name, (unsigned long long)h);
    if (shots) {
        char path[512];
        snprintf(path, sizeof path, "%s/%s-%s.ppm", shots, case_name, name);
        FILE *f = fopen(path, "wb");
        fprintf(f, "P6 %d %d 255\n", W, H);
        for (int i = 0; i < W * H; i++)
            fwrite(p + 4 * i, 1, 3, f);
        fclose(f);
    }
}

/* From the title to WHO PLAYS?, with so many people. */
static void open_with(int people)
{
    remove(QUIET_FILE);
    open_game();
    test_skip = frame;
    run(3);
    for (int i = 0; i < people; i++) {
        plug(i);
        hit(i, CROSS);
        CHECK(player_pads[i] == i && screen == WHO);
    }
}

static void begin(int people, int rounds)
{
    open_with(people);
    CHECK(match_length == 3 && port_level == DIFF_EASY);
    if (rounds != 3)
        hit(0, rounds == 1 ? DOWN : UP);
    CHECK(match_length == rounds);
    rule_shown = true;          /* HOW TO PLAY has a case of its own */
    run(2);
    hit(0, START);
    CHECK(screen == PLAY && match_round == 1);
}

/* To the picture after which the round has made so many steps. */
static void run_to(int step)
{
    CHECK(screen == PLAY && !paused && round_ticks() <= step);
    run(step - round_ticks());
    CHECK(round_ticks() == step);
}

static void set_points(int a, int b, int c, int d)
{
    const int points[DUCKS] = {a, b, c, d};
    for (int i = 0; i < DUCKS; i++)
        get_duck_by_id(i)->score = (float)points[i];
}

/* The round ends here, with these points. */
static void end_round(int a, int b, int c, int d)
{
    CHECK(screen == PLAY);
    set_points(a, b, c, d);
    ticks = END + ROUND_OVER;
    to_result();
    CHECK(screen == RESULT && after == 0);
}

static void wait_for(int picture)
{
    CHECK(after <= picture);
    run(picture - after);
}

/* A duck stands here, and the computer's ones too: no step is made, only a picture. */
static void put_duck(int duck, int x, int y, Directions way)
{
    Duck *d = get_duck_by_id(duck);
    d->x = (float)x;
    d->y = (float)y;
    d->direction = way;
    d->action = DUCK_IDLE;
    d->frames = 0;
}

/* Each pad goes to the snowman that is next, and slaps when it stands beside it. */
static void hold_to_snowman(int pad, int n)
{
    const Duck *d = get_duck_by_id(pad);
    const Snowman *s = find_nearest_snowman(get_duck_by_id(pad));
    uint32_t held = 0;
    if (s) {
        const float dx = s->x + 6 - d->x - 16, dy = s->y + 7 - d->y - 14;
        held |= dx > 7 ? 1u << TO_RIGHT : dx < -7 ? 1u << TO_LEFT : 0;
        held |= dy > 2 ? 1u << DOWN : dy < -2 ? 1u << UP : 0;
        held |= fabsf(dx) > 60 ? 1u << SQUARE : 0;
        if (fabsf(dx) < 15 && fabsf(dy) < 8 && (n + 7 * pad) % 20 == 0)
            held |= 1u << CROSS;
    }
    test_pads[pad].buttons = held;
}

/* All pads that play do that until the round is over, with a pause in the last ten seconds. */
static void play_round(void)
{
    for (int n = 0; screen == PLAY && n < 6000; n++) {
        for (int i = 0; i < DUCKS; i++)
            if (player_pads[i] >= 0)
                hold_to_snowman(i, n);
        run(1);
        if (round_ticks() == END - 200) {
            for (int i = 0; i < DUCKS; i++)
                test_pads[i].buttons = 0;
            hit(0, START);
            CHECK(paused);
            run(20);
            hit(0, START);
            CHECK(!paused && round_ticks() == END - 198);
        }
    }
    CHECK(screen == RESULT && round_ticks() == END + ROUND_OVER);
    for (int i = 0; i < DUCKS; i++)
        test_pads[i].buttons = 0;
}

static bool points_are(int a, int b, int c, int d)
{
    return match_points[0] == a && match_points[1] == b && match_points[2] == c && match_points[3] == d;
}

/* ---- the cases */

static void menus(void)
{
    open_with(2);
    look("who");
    for (int i = 0, n = 3; i < 3; i++) {
        hit(1, UP);
        n = n < 5 ? n + 2 : 5;
        CHECK(match_length == n);
    }
    look("five");
    for (int i = 0, n = 5; i < 4; i++) {
        hit(0, DOWN);
        n = n > 1 ? n - 2 : 1;
        CHECK(match_length == n);
    }
    look("one");
    hit(0, TRIANGLE);
    look("rules");
    hit(0, CIRCLE);
    CHECK(screen == WHO);
    hit(0, TO_LEFT);
    CHECK(port_level == DIFF_EASY);
    hit(0, TO_RIGHT);
    look("normal");
    hit(1, TO_RIGHT);
    hit(1, TO_RIGHT);
    CHECK(port_level == DIFF_HARD);
    look("hard");
    hit(1, TRIANGLE);
    look("rules-of-the-second");
    hit(1, CROSS);
    CHECK(screen == WHO);
    hit(0, CIRCLE);
    CHECK(screen == TITLE);
    look("title");
    hit(1, START);
    CHECK(screen == WHO);
    hit(1, START);              /* the rules were shown */
    CHECK(screen == PLAY);
}

static void leaves_at_the_title(void)
{
    open_with(1);
    hit(0, SELECT);
    CHECK(screen == WHO);       /* SELECT leaves only there */
    hit(0, CIRCLE);
    test_pads[0].buttons = 1u << SELECT;
    CHECK(!show_picture());
    sound_close();
}

/* Two people press START for the same thing, one after the other: nobody skips HOW TO PLAY, and the round does not begin in a pause. */
static void two_starts(void)
{
    open_with(2);
    hit(0, START);
    CHECK(screen == RULES);
    run(4);
    hit(1, START);
    hit(1, CROSS);
    hit(0, CIRCLE);
    CHECK(screen == RULES);
    look("rules-wait");
    run(16);
    test_pads[1].buttons = 1u << START;         /* the last picture in which it waits */
    run(1);
    test_pads[1].buttons = 0;
    CHECK(screen == RULES && pictures - rules_since == RULES_AFTER);
    look("rules-buttons");
    hit(0, START);
    CHECK(screen == PLAY && round_ticks() == 2);
    run(4);
    hit(1, START);
    CHECK(!paused);
    run_to(NO_PAUSE - 1);
    hit(1, START);
    CHECK(!paused);
    hit(1, START);
    CHECK(paused);
    hit(0, START);
    CHECK(!paused);
    pull(1);                    /* the pause of a pad that is pulled out does not wait */
    CHECK(paused && pads_out == 2);
    hit(0, START);
    end_round(1, 2, 3, 4);
    wait_for(70);
    hit(0, START);
    run(4);
    hit(0, START);
    CHECK(match_round == 2 && !paused);
    pull(0);
    CHECK(paused && round_ticks() < NO_PAUSE);
}

static void one_round(void)
{
    begin(1, 1);
    run_to(20);
    look("count");
    run_to(GO);
    look("go");
    play_round();
    wait_for(58);
    hit(0, CROSS);
    CHECK(screen == RESULT && after == 60);
    run(1);
    look("board");
    printf("  points: %d %d %d %d\n", match_points[0], match_points[1], match_points[2], match_points[3]);
    CHECK(points_are(round_points(0), round_points(1), round_points(2), round_points(3)) && match_points[0] > 0);
    hit(0, CROSS);              /* START is the button here */
    CHECK(screen == RESULT);
    hit(0, START);
    CHECK(screen == PLAY && match_round == 1 && points_are(0, 0, 0, 0));
    run_to(NO_PAUSE);
    hit(0, START);
    look("pause");
    hit(0, SELECT);             /* one press is enough here */
    CHECK(screen == WHO);
}

/* Three rounds as people play them, to the winner and into the next match. */
static void three_rounds(void)
{
    int sum[DUCKS] = {0};
    begin(2, 3);
    for (int n = 1; n <= 3; n++) {
        CHECK(match_round == n && screen == PLAY);
        play_round();
        int p[DUCKS];
        for (int i = 0; i < DUCKS; i++) {
            p[i] = round_points(i);
            sum[i] += p[i] * (n == 3 ? 2 : 1);
        }
        printf("  round %d: %d %d %d %d, the match: %d %d %d %d\n", n, p[0], p[1], p[2], p[3], match_points[0], match_points[1],
               match_points[2], match_points[3]);
        CHECK(points_are(sum[0], sum[1], sum[2], sum[3]));
        const int shown = n == 1 ? 60 : n == 2 ? 260 : 380;
        wait_for(shown - 2);
        hit(0, CROSS);
        hit(1, START);          /* the first picture with the buttons is this one's second */
        CHECK(screen == RESULT && after == shown + 2);
        if (n < 3)
            hit(1, CROSS);
    }
    for (int i = 0; i < 300; i++) {
        hit(0, CROSS);
        hit(1, CROSS);
    }
    CHECK(screen == RESULT && points_are(sum[0], sum[1], sum[2], sum[3]));
    hit(1, START);
    CHECK(screen == PLAY && match_round == 1 && points_are(0, 0, 0, 0));
}

/* Where this player's mark is in the picture, in its colour, or not. */
static bool mark_in(const uint8_t *p, int duck, int left, int top, int right, int bottom)
{
    static uint8_t sheet[8 + 4 * 4 * MARK * 2 * MARK];
    if (!sheet[0]) {
        FILE *f = fopen(FILES "/romfs/sheets/marks.rgba", "rb");
        CHECK(f && fread(sheet, 1, sizeof sheet, f) == sizeof sheet);
        if (f)
            fclose(f);
    }
    for (int y0 = top < 0 ? 0 : top; y0 <= bottom - MARK && y0 <= H - MARK; y0++)
        for (int x0 = left < 0 ? 0 : left; x0 <= right - MARK && x0 <= W - MARK; x0++) {
            bool same = true;
            for (int i = 0; i < MARK * MARK && same; i++) {
                const int x = i % MARK, y = i / MARK;
                const uint8_t *m = sheet + 8 + 4 * ((MARK + y) * 4 * MARK + MARK * duck + x);
                same = !m[3] || !memcmp(m, p + 4 * ((y0 + y) * W + x0 + x), 3);
            }
            if (same)
                return true;
        }
    return false;
}

/* The pixels of this colour there. */
static int count_in(const uint8_t *p, uint32_t rgb, int left, int top, int right, int bottom)
{
    int n = 0;
    for (int y = top; y < bottom; y++)
        for (int x = left; x < right; x++) {
            const uint8_t *q = p + 4 * (y * W + x);
            n += (uint32_t)(q[0] << 16 | q[1] << 8 | q[2]) == rgb;
        }
    return n;
}

/* The boards, the calls and the signs of a match, with points that are made up. */
static void boards_of_a_match(void)
{
    begin(2, 3);
    run_to(20);
    look("count-1");
    end_round(4, 12, 7, 0);
    wait_for(10);
    look("roll");
    wait_for(70);
    look("round-1");
    hit(0, CROSS);
    CHECK(match_round == 2);
    look("count-2");
    end_round(9, 5, 7, 1);
    wait_for(100);
    look("round-2");
    CHECK(points_are(13, 17, 14, 1));
    wait_for(270);
    look("after-2");
    hit(1, START);
    CHECK(match_round == 3);
    look("count-3");
    run(200);
    end_round(5, 4, 2, 108);    /* small digits in the sign */
    wait_for(100);
    look("round-3");
    CHECK(points_are(23, 25, 18, 217));
    wait_for(149);
    CHECK(music.tune != T_MENU);
    run(1);
    CHECK(music.tune == T_MENU);
    wait_for(250);
    look("match");
    wait_for(390);
    look("match-buttons");
    hit(0, CIRCLE);             /* it is over: one press */
    CHECK(screen == WHO);
}

static void five_rounds(void)
{
    begin(4, 5);
    for (int n = 1; n <= 5; n++) {
        CHECK(match_round == n);
        end_round(25, n, 20, 25);
        wait_for(n == 1 ? 61 : 261);
        CHECK(match_last() == (n == 5));
        if (n == 4)
            look("after-4");
        if (n < 5)
            hit(3, CROSS);
    }
    CHECK(points_are(150, 20, 120, 150));
    wait_for(381);
    look("two-winners");
    hit(2, START);
    CHECK(match_round == 1 && points_are(0, 0, 0, 0));
    end_round(1, 2, 3, 4);
    wait_for(250);
    CHECK(!totals());           /* after the first round they would be the same */
}

static void who_wins(void)
{
    static const int results[5][DUCKS] = {{7, 7, 7, 2}, {3, 3, 3, 3}, {1, 5, 5, 5}, {0, 0, 9, 0}, {600, 20, 499, 500}};
    static const char *const names[5] = {"three", "all", "computers", "a-computer", "thousands"};
    begin(1, 3);
    match_round = 3;
    for (int k = 0; k < 5; k++) {
        const int *r = results[k];
        end_round(r[0], r[1], r[2], r[3]);
        for (int i = 0; i < DUCKS; i++)
            CHECK(match_wins(i) == (r[i] == (k == 0 ? 7 : k == 1 ? 3 : k == 2 ? 5 : k == 3 ? 9 : 600)));
        wait_for(385);
        look(names[k]);
        if (k == 3)             /* beside "CPU WINS!" */
            CHECK(mark_in(test_pixels(frame), 2, 84, 156, 236, 176) && !mark_in(test_pixels(frame), 0, 84, 156, 236, 176));
        hit(0, START);
        match_round = 3;
    }
}

/* One press does not end a match, and any other button takes it back. */
static void end_match(void)
{
    begin(2, 3);
    run(150);
    hit(0, START);
    look("pause");
    hit(0, SELECT);
    CHECK(screen == PLAY && paused);
    look("pause-again");
    hit(0, SQUARE);
    look("pause-taken-back");
    hit(1, SELECT);
    hit(0, START);
    CHECK(screen == PLAY && !paused);
    hit(0, START);
    hit(0, SELECT);
    CHECK(screen == PLAY);
    hit(1, SELECT);
    CHECK(screen == WHO);

    hit(0, START);
    CHECK(screen == PLAY);
    end_round(6, 1, 2, 3);
    wait_for(70);
    hit(0, CIRCLE);
    CHECK(screen == RESULT && points_are(6, 1, 2, 3));
    look("board-again");
    hit(1, SQUARE);
    hit(0, CIRCLE);
    CHECK(screen == RESULT);
    hit(0, CROSS);
    CHECK(match_round == 2);
    end_round(0, 0, 0, 0);
    wait_for(270);
    hit(0, CIRCLE);
    CHECK(screen == RESULT && points_are(6, 1, 2, 3));
    hit(1, CIRCLE);
    CHECK(screen == WHO);
    hit(0, UP);                 /* now a longer one */
    hit(0, START);
    CHECK(match_length == 5 && match_round == 1 && points_are(0, 0, 0, 0));
}

/* The points stay with the duck. */
static void pulled_out(void)
{
    begin(4, 3);
    end_round(1, 2, 3, 4);
    wait_for(70);
    hit(0, CROSS);
    run(30);
    pull(3);                    /* in the countdown */
    const int tick = round_ticks();
    CHECK(paused && pads_out == 8 && tick < GO);
    run(50);
    CHECK(round_ticks() == tick);
    plug(3);
    hit(3, START);
    CHECK(!paused && person(3));
    run_to(GO + 20);
    set_points(5, 6, 7, 8);
    pull(1);
    CHECK(paused && pads_out == 2 && !person(1));
    look("one-out");
    pull(2);
    CHECK(paused && pads_out == 6);
    look("two-out");
    plug(2);
    hit(2, CROSS);
    CHECK(player_pads[2] == 2 && pads_out == 2 && paused);
    plug(1);
    hit(1, START);              /* back, and on */
    CHECK(player_pads[1] == 1 && !pads_out && !paused);
    CHECK(round_points(0) == 5 && round_points(1) == 6 && round_points(2) == 7 && round_points(3) == 8 && points_are(1, 2, 3, 4));
    for (int i = 0; i < DUCKS; i++)
        test_pads[i] = (TestPad){0};
    run(1);
    CHECK(pads_out == 15 && paused);
    look("all-out");
    plug(3);
    hit(3, CROSS);
    CHECK(pads_out == 7);
    hit(3, START);              /* the computer plays for the others */
    CHECK(!pads_out && !paused && !person(0) && !person(1) && !person(2));
    end_round(1, 1, 1, 1);
    CHECK(points_are(2, 3, 4, 5));
    CHECK(!person_won[0] && !person_won[1] && !person_won[2] && person_won[3]);
}

/* At TIME! and on a board: the next round begins with the pause that names the player. */
static void pulled_at_a_board(void)
{
    begin(2, 3);
    ticks = END - 1;
    run(10);
    look("time");
    pull(1);
    CHECK(paused && pads_out == 2);
    plug(1);
    hit(1, START);
    CHECK(!paused && person(1));
    end_round(5, 6, 7, 8);
    wait_for(70);
    look("before");
    pull(1);
    CHECK(screen == RESULT && points_are(5, 6, 7, 8));
    hit(0, CROSS);
    CHECK(screen == PLAY && match_round == 2 && paused && pads_out == 2 && round_ticks() < 2);
    look("next-round");
    plug(1);
    hit(1, CROSS);
    CHECK(person(1) && !pads_out);
    hit(0, START);
    CHECK(!paused);
    end_round(0, 0, 0, 0);

    /* Everybody: it waits. Who joins there is on the board and on the sign. */
    pull(0);
    pull(1);
    wait_for(500);
    CHECK(screen == RESULT && points_are(5, 6, 7, 8));
    look("nobody");
    plug(1);
    hit(1, CROSS);
    CHECK(screen == RESULT && person(1) && person_won[1] && pads_out == 1);
    plug(2);
    hit(2, CROSS);
    CHECK(person(2) && person_won[2]);
    look("two-joined");
    hit(2, CROSS);
    CHECK(match_round == 3 && paused && pads_out == 1);
    hit(1, START);
    CHECK(!paused && points_are(5, 6, 7, 8));

    /* The menu forgets who was pulled out. */
    end_round(0, 0, 0, 0);
    wait_for(390);
    pull(2);
    CHECK(pads_out == 4);
    hit(1, CIRCLE);
    CHECK(screen == WHO);
    hit(1, START);
    CHECK(screen == PLAY && !pads_out && !paused);
}

/* Controllers with numbers above 4. */
static void more_controllers(void)
{
    begin(2, 3);
    run(150);
    pull(1);
    CHECK(pads_out == 2);
    for (int i = 4; i < 7; i++) {
        plug(i);
        hit(i, CROSS);
    }
    CHECK(player_pads[2] == 4 && player_pads[3] == 5 && !person(1) && player_of(6) < 0 && pads_out == 2);
    look("named");              /* the duck whose player is named waits for its own controller */
    hit(6, START);              /* also when this one presses START: somebody plays */
    CHECK(player_of(6) < 0 && pads_out == 2 && paused);
    hit(0, START);
    CHECK(!paused && !pads_out);
    hit(6, CROSS);
    CHECK(player_pads[1] == 6);
    pull(6);
    CHECK(pads_out == 2);
    plug(6);
    hit(6, CROSS);              /* the duck it had */
    CHECK(player_pads[1] == 6 && !pads_out);
    pull(6);
    plug(1);
    hit(1, CROSS);              /* or the controller with the duck's number */
    CHECK(player_pads[1] == 1 && !pads_out);
    hit(0, START);
    plug(7);
    hit(7, CROSS);
    CHECK(player_of(7) < 0 && player_pads[0] == 0 && player_pads[1] == 1 && player_pads[2] == 4 && player_pads[3] == 5);
    look("four");

    /* All four are out: another one's Cross does nothing, its START goes on with a duck of theirs. */
    static const int four[DUCKS] = {0, 1, 4, 5}, others[DUCKS] = {7, 1, 4, 5};
    for (int i = 0; i < DUCKS; i++)
        pull(four[i]);
    CHECK(pads_out == 15 && paused);
    hit(7, CROSS);
    CHECK(player_of(7) < 0 && pads_out == 15);
    hit(7, START);
    CHECK(player_pads[0] == 7 && !pads_out && !paused);
    for (int i = 1; i < DUCKS; i++) {
        plug(others[i]);
        hit(others[i], CROSS);
        CHECK(player_pads[i] == others[i]);
    }
    end_round(1, 2, 3, 4);      /* the same on a board */
    for (int i = 0; i < DUCKS; i++)
        pull(others[i]);
    plug(6);
    hit(6, CROSS);
    CHECK(player_of(6) < 0 && pads_out == 15);
    hit(6, START);
    CHECK(screen == RESULT && player_pads[0] == 6 && !pads_out && points_are(1, 2, 3, 4));
    wait_for(70);
    hit(6, CROSS);
    CHECK(match_round == 2 && !paused);
}

/* The D-pad and the stick: eight ways, running, a slap, and no slap from a pause. */
static void ways(void)
{
    begin(1, 1);
    run_to(30);
    static const struct { uint32_t buttons; int x, y, to_x, to_y, pixels; } held[] = {
        {0, 0, 0, 0, 0, 0}, {0, 9000, -9000, 0, 0, 0},
        {1u << TO_LEFT, 0, 0, -1, 0, 1}, {1u << TO_RIGHT, 0, 0, 1, 0, 1}, {1u << UP, 0, 0, 0, -1, 1}, {1u << DOWN, 0, 0, 0, 1, 1},
        {1u << UP | 1u << TO_RIGHT, 0, 0, 1, -1, 1}, {1u << DOWN | 1u << TO_LEFT, 0, 0, -1, 1, 1},
        {1u << TO_LEFT | 1u << TO_RIGHT, 0, 0, 0, 0, 0}, {1u << TO_LEFT | 1u << SQUARE, 0, 0, -1, 0, 2},
        {1u << DOWN | 1u << CIRCLE, 0, 0, 0, 1, 2},
        {0, 32767, 0, 1, 0, 1}, {0, -32767, 0, -1, 0, 1}, {0, 0, 32767, 0, 1, 1}, {0, 0, -32767, 0, -1, 1},
        {0, 23000, 23000, 1, 1, 1}, {0, -23000, 23000, -1, 1, 1}, {0, 23000, -23000, 1, -1, 1}, {0, -23000, -23000, -1, -1, 1},
        {0, 32000, 12500, 1, 0, 1}, {0, 12500, -32000, 0, -1, 1},       /* nearly straight */
        {1u << UP, 32767, 0, 0, -1, 1}};                                /* the D-pad first */
    free_snowmen();
    for (size_t i = 0; i < sizeof held / sizeof *held; i++) {
        put_duck(0, 140, 100, RIGHT);
        for (int k = 1; k < DUCKS; k++)
            put_duck(k, 20 + 60 * k, 180, RIGHT);
        run(1);
        test_pads[0] = (TestPad){true, held[i].buttons, (int16_t)held[i].x, (int16_t)held[i].y};
        const Duck *d = get_duck_by_id(0);
        const float x = d->x, y = d->y;
        ticks = 30;
        run(4);
        if (d->x != x + 4.0f * (float)(held[i].to_x * held[i].pixels) || d->y != y + 4.0f * (float)(held[i].to_y * held[i].pixels)) {
            bad++;
            printf("wrong way %zu: %.1f %.1f\n", i, (double)(d->x - x), (double)(d->y - y));
        }
        test_pads[0] = (TestPad){.in = true};
        run(1);
    }
    run_to(GO + 5);
    hit(0, CROSS);
    CHECK(get_duck_by_id(0)->action == DUCK_SLAP);
    run(60);
    test_pads[0].buttons = 1u << START | 1u << CROSS;   /* the slap is of the pause's picture: forgotten */
    run(1);
    test_pads[0].buttons = 0;
    hit(0, CROSS);
    hit(0, START);
    CHECK(!paused && get_duck_by_id(0)->action == DUCK_IDLE);
}

/* Whose duck is whose, and where the things of the park are drawn. */
static void in_the_park(void)
{
    static const int at[DUCKS][2] = {{40, 60}, {200, 60}, {60, 150}, {230, 160}};
    begin(1, 1);
    run_to(GO + 200);
    for (int top = 0; top < 2; top++) {         /* and all at the upper edge, where the signs are */
        for (int way = 0; way < 2; way++) {
            free_snowmen();
            test_pads[0].buttons = 1u << START;         /* the pause keeps them where they are */
            if (!paused)
                run(1);
            test_pads[0].buttons = 0;
            for (int i = 0; i < DUCKS; i++)
                put_duck(i, top ? 2 + 78 * i : at[i][0], top ? DUCK_MIN_Y : at[i][1], way ? RIGHT : LEFT);
            paused = false;                             /* without its board */
            const int tick = ticks;
            ticks = END - 1;                            /* nobody moves any more */
            time_elapsed = 1000;
            const uint8_t *p = draw_one();
            for (int i = 0; i < DUCKS; i++) {
                const int x = (int)get_duck_by_id(i)->x, y = (int)get_duck_by_id(i)->y;
                CHECK(y == (top ? DUCK_MIN_Y : at[i][1]));
                for (int k = 0; k < DUCKS; k++)
                    CHECK(mark_in(p, k, x + 1, y < 36 ? 29 : y - 10, x + 31, y + 30) == (k == i));
            }
            const int x = (int)get_duck_by_id(0)->x, y = (int)get_duck_by_id(0)->y;
            const int left = count_in(p, 0xf7c23c, x, y, x + 16, y + 32), right = count_in(p, 0xf7c23c, x + 16, y, x + 32, y + 32);
            CHECK(way ? right >= 6 && left < 2 : left >= 6 && right < 2);      /* the beak */
            ticks = tick;
            time_elapsed = GAME_FADE_IN_DURATION + GAME_COUNTDOWN_DURATION + 3;
        }
    }
    /* A snowman has its hat until the first slap. */
    for (int i = 0; i < DUCKS; i++)
        put_duck(i, 10 + 80 * i, 180, LEFT);
    for (int health = 2; health > 0; health--) {
        free_snowmen();
        add_snowman();
        snowmen->x = 150;
        snowmen->y = 90;
        snowmen->health = health;
        ticks = END - 1;
        time_elapsed = 1000;
        const int hat = count_in(draw_one(), 0x5b4a8a, 150, 90, 165, 107);
        CHECK(health == 2 ? hat > 5 : !hat);
    }
}

/* One slap breaks, two fell it: the numbers that rise, a slapped duck and a miss, as the players see them. */
static void slaps_seen(void)
{
    begin(2, 1);
    run_to(GO + 130);
    free_snowmen();
    add_snowman();
    for (int i = 0; i < DUCKS; i++)
        put_duck(i, 60 + 60 * i, 160, LEFT);
    put_duck(0, 95, 90, RIGHT);
    put_duck(1, 150, 60, LEFT);
    snowmen->x = 120;
    snowmen->y = 96;
    time_elapsed_since_last_snowman_spawn = -100;
    get_duck_by_id(2)->time_seeking_target = get_duck_by_id(3)->time_seeking_target = -100;     /* they rest */
    run(40);                    /* nobody can slap a snowman in its first half second */
    hit(0, CROSS);
    look("broken");
    CHECK(snowmen->health == 1 && round_points(0) == 0);
    run(40);
    hit(0, CROSS);
    look("fallen");
    CHECK(round_points(0) == 2);
    run(20);
    CHECK(!snowmen);
    look("plus-two");
    put_duck(1, 74, 90, RIGHT);
    run(1);
    hit(1, CROSS);
    look("slapped");
    CHECK(round_points(0) == 1 && round_points(1) == 1 && get_duck_by_id(0)->action == DUCK_DAMAGE);
    put_duck(1, 74, 60, LEFT);
    run(60);
    hit(1, CROSS);
    run(13);
    look("miss");
    CHECK(get_duck_by_id(1)->action == DUCK_MISS);
}

/* A sign is drawn again when only its name changes. */
static void sign_of_a_new_player(void)
{
    begin(1, 3);
    run(200);
    look("before");
    plug(1);
    hit(1, CROSS);
    CHECK(person(1) && !round_points(1));
    look("joined");
}

/* "P1" stands after the mark, and before it where the picture ends. */
static void names_at_the_edge(void)
{
    begin(4, 1);
    run_to(40);
    free_snowmen();
    for (int i = 0; i < DUCKS; i++)
        put_duck(i, i % 2 ? DUCK_MAX_X : 180, 60 + 40 * i, LEFT);
    look("names");
    for (int i = 0; i < DUCKS; i++) {
        const uint8_t *p = test_pixels(frame), *ink = inks[i];
        const uint32_t rgb = (uint32_t)(ink[0] << 16 | ink[1] << 8 | ink[2]);
        const int x = (int)get_duck_by_id(i)->x + 16, y = (int)get_duck_by_id(i)->y - 6;
        const int before = count_in(p, rgb, x - 34, y, x - 15, y + 12), behind = count_in(p, rgb, x - 2, y, x + 18 < W ? x + 18 : W, y + 12);
        CHECK(mark_in(p, i, x - 14, y, x - 3, y + MARK));
        CHECK(i % 2 ? before > 20 && !behind : behind > 20 && !before);
    }
}

/* ---- the tunes */

/* A whole round with a pause in its last ten seconds: what plays when. The round's tune plays once, also with a slow screen. */
static void tunes_of_a_round(bool slow)
{
    test_slow = slow;
    begin(1, 1);
    CHECK(music.tune == SOUND_NONE);
    run_to(GO);
    CHECK(music.tune == SOUND_NONE);
    uint32_t at = 0;
    while (round_ticks() < END - LAST_TUNE) {
        run(1);
        CHECK(music.tune == T_ROUND && music.at >= at);
        at = music.at;
    }
    CHECK(at + 4000 >= sounds[T_ROUND].count);  /* and to its end */
    run(1);
    CHECK(music.tune == T_LAST && music.at <= 2 * SAMPLES && !music.round);
    run_to(END - 300);
    hit(0, START);
    at = music.at;
    run(100);
    CHECK(paused && music.at == at);
    hit(0, START);
    run_to(END);
    /* It ends with the round: what is left is less than the device holds. */
    CHECK(music.at + 1700 >= sounds[T_LAST].count);
    run(ROUND_OVER - 1);
    CHECK(screen == PLAY && music.at == sounds[T_LAST].count);
    run(1);
    CHECK(screen == RESULT);
}

/* The loudest sample, as it is played. */
static int loudest(int sound)
{
    int most = 0;
    for (uint32_t at = 0; at < sounds[sound].count; at++)
        most = abs(sample(sound, at)) > most ? abs(sample(sound, at)) : most;
    return most;
}

static void tunes(void)
{
    tunes_of_a_round(false);
    printf("  the loudest samples: %d in the round's tune, %d in the fast one\n", loudest(T_ROUND), loudest(T_LAST));
}

static void tunes_on_a_slow_screen(void)
{
    tunes_of_a_round(true);
}

static int16_t heard[4096];

static void take(int n)
{
    memset(heard, 1, sizeof heard);
    audio(NULL, (Uint8 *)heard, 2 * n);
}

/* MUSIC OFF: a file, silence, and the sounds go on. A cut of the tune starts from its last sample, and fades. */
static void music_off(void)
{
    open_with(1);
    CHECK(!sound_quiet && access(QUIET_FILE, F_OK));
    hit(0, SQUARE);
    CHECK(sound_quiet && !access(QUIET_FILE, F_OK));
    look("off");
    test_dead_sound = true;     /* from here on the test takes the samples */
    memset(music.voices, 0, sizeof music.voices);
    for (int i = 0; i < VOICES; i++)
        music.voices[i].sound = SOUND_NONE;
    take(4000);
    take(4000);
    for (int i = 0; i < 4000; i++)
        CHECK(!heard[i]);
    hit(0, TO_RIGHT);
    take(400);
    int loud = 0;
    for (int i = 0; i < 400; i++)
        loud += heard[i] != 0;
    CHECK(loud > 200);
    hit(0, SQUARE);
    CHECK(!sound_quiet && access(QUIET_FILE, F_OK));
    int most = 0;
    for (int k = 0; k < 40; k++) {
        take(3000 + 7 * k);
        const int last = heard[2999 + 7 * k];
        sound_stop(true);
        take(700);
        CHECK(heard[0] == last && !heard[699]);
        sound_stop(false);
        take(1);
        CHECK(!heard[0]);
        most = abs(last) > most ? abs(last) : most;
    }
    CHECK(most > 1000);
    hit(0, SQUARE);
    CHECK(!access(QUIET_FILE, F_OK));
    sound_quiet = false;        /* the program starts again */
    sound_open(sound_files, SOUND_FILES, QUIET_FILE);
    CHECK(sound_quiet);
    /* A file that cannot be written. */
    hit(0, SQUARE);
    quiet_name = "no-such-folder/file";
    hit(0, SQUARE);
    CHECK(sound_quiet);
    hit(0, SQUARE);
    CHECK(!sound_quiet);
}

static void no_sound(void)
{
    test_no_sound = true;
    begin(1, 1);
    CHECK(!device);
    play_round();
    CHECK(screen == RESULT);
}

/* ---- */

static const struct { const char *name; void (*play)(void); } cases[] = {
    {"menus", menus}, {"leave", leaves_at_the_title}, {"two-starts", two_starts}, {"one-round", one_round}, {"three-rounds", three_rounds},
    {"boards", boards_of_a_match}, {"five-rounds", five_rounds}, {"winners", who_wins}, {"end-match", end_match}, {"pulled-out", pulled_out},
    {"pulled-at-a-board", pulled_at_a_board}, {"more-controllers", more_controllers}, {"ways", ways}, {"park", in_the_park},
    {"slaps", slaps_seen}, {"sign", sign_of_a_new_player}, {"names", names_at_the_edge}, {"tunes", tunes},
    {"tunes-slow", tunes_on_a_slow_screen}, {"music-off", music_off}, {"no-sound", no_sound}};

int main(int argc, char **argv)
{
    int failed = 0;
    shots = argc > 1 ? argv[1] : NULL;
    const unsigned all = sizeof cases / sizeof *cases, from = argc > 3 ? (unsigned)atoi(argv[2]) : 0, to = argc > 3 ? (unsigned)atoi(argv[3]) : all;
    if (chdir(FILES))           /* where the game keeps MUSIC OFF */
        return 1;
    for (unsigned i = from; i < to && i < all; i++) {
        printf("%s\n", cases[i].name);
        fflush(stdout);
        const pid_t child = fork();
        if (!child) {
            case_name = cases[i].name;
            cases[i].play();
            CHECK(!test_wrong);
            fflush(stdout);
            _exit(bad != 0);
        }
        int status = 1;
        if (child < 0 || waitpid(child, &status, 0) != child || status) {
            failed++;
            printf("FAILED: %s\n", cases[i].name);
        }
    }
    remove(QUIET_FILE);
    printf("%s\n", failed ? "FAILED" : "all right");
    return failed != 0;
}
