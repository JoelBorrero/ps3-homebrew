/* hydra_match (ticket 061): plays Hydra Harmonics' matches natively. The game's own main.c and rules run on a small SDL2 (SDL.h, sdl.c):
 * the menus, whole matches, the boards, pauses, controllers that come and go, the marks, and the cuts of the tune. Drawing is left out but
 * in the pictures whose hash is printed. Each case is a process of its own, because the game keeps its state in static variables.
 * On another CPU than x86-64 build it with -ffp-contract=off when the compiler is not GCC with -std=c11: a*b+c in one step moves some pixels.
 *   hydra_match                 what the lane runs
 *   hydra_match <folder>        also writes each printed picture there as <case>-<name>.ppm, to look at */
#define _POSIX_C_SOURCE 200809L
#include <sys/wait.h>
#define pause posix_pause    /* the game has a variable of that name */
#include <unistd.h>
#undef pause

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
#include "ui.c"
#pragma GCC diagnostic pop

#include "bot.c"
#include "floor.c"
#include "font8x8.c"
#include "match.c"
#include "n64.c"
#include "round.c"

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
    DOWN = SDL_CONTROLLER_BUTTON_DPAD_DOWN, LEFT = SDL_CONTROLLER_BUTTON_DPAD_LEFT, RIGHT = SDL_CONTROLLER_BUTTON_DPAD_RIGHT
};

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

/* The next picture, drawn: its hash. */
static void look(const char *name)
{
    uint64_t h = UINT64_C(14695981039346656037);
    test_skip = NULL;
    run(1);
    test_skip = frame;
    const uint8_t *p = test_pixels(frame);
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
    CHECK(match_length == 3);
    if (rounds != 3)
        hit(0, rounds == 1 ? DOWN : UP);
    CHECK(match_length == rounds);
    hit(0, START);
    CHECK(screen == RULES);
    hit(0, CROSS);
    CHECK(screen == PLAY && match_round == 1);
}

/* The round ends here, with these points. */
static void end_round(int a, int b, int c, int d)
{
    const int points[PLAYER_MAX] = {a, b, c, d};
    CHECK(screen == PLAY);
    for (int i = 0; i < PLAYER_MAX; i++)
        scores[i] = (int16_t)points[i];
    scores_get_winner();
    notes_reset();
    to_result();
    CHECK(screen == RESULT && after == 0);
}

static void wait_for(int picture)
{
    CHECK(after <= picture);
    run(picture - after);
}

/* All pads that play go up and down and bite, until the round is over. */
static void play_round(void)
{
    for (int n = 0; screen == PLAY && n < 6000; n++) {
        for (int i = 0; i < PLAYER_MAX; i++) {
            const int m = n + 23 * i;
            if (player_pads[i] >= 0)
                test_pads[i].buttons = (m / 50 % 3 == 0 ? 1u << UP : m / 50 % 3 == 1 ? 1u << DOWN : 0) | (m % 6 < 3 ? 1u << CROSS : 0);
        }
        run(1);
        if (n == 4040) {        /* a pause in the last beats */
            for (int i = 0; i < PLAYER_MAX; i++)
                test_pads[i].buttons = 0;
            hit(0, START);
            CHECK(round_paused());
            run(20);
            hit(0, START);
            CHECK(!round_paused());
        }
    }
    CHECK(screen == RESULT);
    for (int i = 0; i < PLAYER_MAX; i++)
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
    look("rules-easy");
    hit(0, CIRCLE);
    hit(0, RIGHT);
    hit(1, RIGHT);
    hit(1, RIGHT);
    CHECK(port_level == DIFF_HARD);
    hit(1, TRIANGLE);
    look("rules-hard");
    hit(1, CIRCLE);
    hit(0, CIRCLE);
    CHECK(screen == TITLE);
}

static void one_round(void)
{
    begin(1, 1);
    run(20);
    look("curtain");
    play_round();
    wait_for(158);
    hit(0, CROSS);
    CHECK(screen == RESULT && after == 160);
    run(1);
    look("board");
    CHECK(points_are(scores[0], scores[1], scores[2], scores[3]));
    hit(0, CROSS);
    CHECK(screen == PLAY && match_round == 1 && points_are(0, 0, 0, 0));
    hit(0, START);
    look("pause");
    hit(0, SELECT);             /* one press is enough here */
    CHECK(screen == WHO);
}

/* Three rounds as people play them, to the winner and into the next match. */
static void three_rounds(void)
{
    int sum[PLAYER_MAX] = {0};
    begin(2, 3);
    for (int n = 1; n <= 3; n++) {
        CHECK(match_round == n && screen == PLAY);
        play_round();
        for (int i = 0; i < PLAYER_MAX; i++)
            sum[i] += scores[i] * (n == 3 ? 2 : 1);
        printf("  round %d: %d %d %d %d, the match: %d %d %d %d\n", n, scores[0], scores[1], scores[2], scores[3], match_points[0],
               match_points[1], match_points[2], match_points[3]);
        CHECK(points_are(sum[0], sum[1], sum[2], sum[3]));
        const int shown = n == 1 ? 160 : n == 2 ? 300 : 420;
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

/* The boards, the curtain and the signs of a match, with points that are made up. */
static void boards_of_a_match(void)
{
    begin(2, 3);
    run(20);
    look("curtain-1");
    end_round(4, 12, 7, -1);
    wait_for(60);
    look("roll");
    wait_for(170);
    look("round-1");
    hit(0, CROSS);
    CHECK(match_round == 2);
    look("curtain-2");
    end_round(9, 5, 7, 0);
    wait_for(170);
    look("round-2");
    CHECK(points_are(13, 17, 14, -1));
    wait_for(310);
    look("after-2");
    for (int i = 0; i < PLAYER_MAX; i++)        /* who leads in the match, not who won the round */
        CHECK((hydras[i].animation == HYDRA_ANIMATION_GRIN) == (i == 1));
    CHECK(screen == RESULT);
    hit(1, START);
    CHECK(match_round == 3);
    look("curtain-3");
    run(200);
    end_round(5, 4, 2, -4);     /* the first head wins the round, the second one the match */
    wait_for(170);
    look("round-3");
    CHECK(points_are(23, 25, 18, -9) && hydras[0].animation == HYDRA_ANIMATION_GRIN);
    wait_for(240);
    const int voice = music.next;
    run(1);                     /* the match's winner has the jingle too, and the menus' tune waits for it */
    CHECK(music.next == (voice + 1) % VOICES && music.voices[voice].sound == S_WIN);
    wait_for(250);
    for (int i = 0; i < PLAYER_MAX; i++)
        CHECK(match_wins(i) == (i == 1) && (hydras[i].animation == HYDRA_ANIMATION_GRIN) == (i == 1));
    look("match");
    wait_for(339);
    CHECK(music.tune != T_MENU);
    run(1);
    CHECK(music.tune == T_MENU);
    wait_for(430);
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
        wait_for(n == 1 ? 161 : 301);
        CHECK(match_last() == (n == 5));
        if (n == 4)
            look("after-4");
        if (n < 5)
            hit(3, CROSS);
    }
    CHECK(points_are(150, 20, 120, 150));
    wait_for(421);
    look("two-winners");
    hit(2, START);
    CHECK(match_round == 1 && points_are(0, 0, 0, 0));
    end_round(1, 2, 3, 4);
    wait_for(250);
    CHECK(!totals());           /* after the first round they would be the same */
}

static void who_wins(void)
{
    static const int results[3][PLAYER_MAX] = {{7, 7, 7, 2}, {3, 3, 3, 3}, {1, 5, 5, 5}};
    static const char *const names[3] = {"three", "all", "computers"};
    begin(1, 3);
    match_round = 3;
    for (int k = 0; k < 3; k++) {
        const int *r = results[k];
        end_round(r[0], r[1], r[2], r[3]);
        wait_for(425);
        look(names[k]);
        hit(0, START);
        match_round = 3;
    }
    end_round(0, 0, 9, 0);
    wait_for(425);
    look("a-computer");
}

/* One press does not end a match, and any other button takes it back. */
static void end_match(void)
{
    begin(2, 3);
    run(150);
    hit(0, START);
    look("pause");
    hit(0, SELECT);
    CHECK(screen == PLAY && round_paused());
    look("pause-again");
    hit(0, SQUARE);
    look("pause-taken-back");
    hit(1, SELECT);
    hit(0, START);
    CHECK(screen == PLAY && !round_paused());
    hit(0, START);
    hit(0, SELECT);
    CHECK(screen == PLAY);
    hit(1, SELECT);
    CHECK(screen == WHO);

    hit(0, START);
    CHECK(screen == PLAY);      /* its rule was shown */
    end_round(6, 1, 2, 3);
    wait_for(170);
    hit(0, CIRCLE);
    CHECK(screen == RESULT && points_are(6, 1, 2, 3));
    look("board-again");
    hit(1, SQUARE);
    hit(0, CIRCLE);
    CHECK(screen == RESULT);
    hit(0, CROSS);
    CHECK(match_round == 2);
    end_round(0, 0, 0, 0);
    wait_for(310);
    hit(0, CIRCLE);
    CHECK(screen == RESULT && points_are(6, 1, 2, 3));
    hit(1, CIRCLE);
    CHECK(screen == WHO);
    hit(0, UP);                 /* now a longer one */
    hit(0, START);
    CHECK(match_length == 5 && match_round == 1 && points_are(0, 0, 0, 0));
    match_round = 5;
    hit(0, START);
    hit(0, SELECT);
    hit(0, SELECT);
    CHECK(screen == WHO);
}

/* The points stay with the head. */
static void pulled_out(void)
{
    begin(4, 3);
    end_round(1, 2, 3, 4);
    wait_for(170);
    hit(0, CROSS);
    run(200);
    for (int i = 0; i < PLAYER_MAX; i++)
        scores[i] = (int16_t)(i + 5);
    pull(1);
    CHECK(round_paused() && out == 2 && !person(1));
    look("one-out");
    pull(2);
    CHECK(round_paused() && out == 6);
    look("two-out");
    plug(2);
    hit(2, CROSS);
    CHECK(player_pads[2] == 2 && out == 2 && round_paused());
    plug(1);
    hit(1, START);              /* back, and on */
    CHECK(player_pads[1] == 1 && !out && !round_paused());
    CHECK(scores[0] == 5 && scores[1] == 6 && scores[2] == 7 && scores[3] == 8 && points_are(1, 2, 3, 4));
    for (int i = 0; i < PLAYER_MAX; i++)
        test_pads[i] = (TestPad){0};
    run(1);
    CHECK(out == 15 && round_paused());
    look("all-out");
    plug(3);
    hit(3, CROSS);
    CHECK(out == 7);
    hit(3, START);              /* the computer plays for the others */
    CHECK(!out && !round_paused() && !person(0) && !person(1) && !person(2));
    end_round(1, 1, 1, 1);
    CHECK(points_are(2, 3, 4, 5));
    CHECK(!person_won[0] && !person_won[1] && !person_won[2] && person_won[3]);
}

/* Pulled out at a board: the next round begins with the pause that names the player. */
static void pulled_at_a_board(void)
{
    begin(2, 3);
    end_round(5, 6, 7, 8);
    wait_for(170);
    look("before");
    pull(1);
    CHECK(screen == RESULT && points_are(5, 6, 7, 8));
    hit(0, CROSS);
    CHECK(screen == PLAY && match_round == 2 && round_paused() && out == 2 && round_ticks() < 2);
    look("next-round");
    plug(1);
    hit(1, CROSS);
    CHECK(person(1) && !out);
    hit(0, START);
    CHECK(!round_paused());
    end_round(0, 0, 0, 0);

    /* Everybody: it waits. Who joins there is on the board and on the sign. */
    pull(0);
    pull(1);
    wait_for(500);
    CHECK(screen == RESULT && points_are(5, 6, 7, 8));
    look("nobody");
    plug(1);
    hit(1, CROSS);
    CHECK(screen == RESULT && person(1) && person_won[1] && out == 1);
    plug(2);
    hit(2, CROSS);
    CHECK(person(2) && person_won[2]);
    look("two-joined");
    hit(2, CROSS);
    CHECK(match_round == 3 && round_paused() && out == 1);
    hit(1, START);
    CHECK(!round_paused() && points_are(5, 6, 7, 8));

    /* The menu forgets who was pulled out. */
    end_round(0, 0, 0, 0);
    wait_for(430);
    pull(2);
    CHECK(out == 4);
    hit(1, CIRCLE);
    CHECK(screen == WHO);
    hit(1, START);
    CHECK(screen == PLAY && !out && !round_paused());
}

/* Controllers with numbers above 4. */
static void more_controllers(void)
{
    begin(2, 3);
    run(150);
    pull(1);
    CHECK(out == 2);
    for (int i = 4; i < 7; i++) {
        plug(i);
        hit(i, CROSS);
    }
    CHECK(player_pads[2] == 4 && player_pads[3] == 5 && !person(1) && head_of(6) < 0 && out == 2);
    look("named");              /* the head whose player is named waits for its own controller */
    hit(6, START);              /* also when this one presses START: somebody plays */
    CHECK(head_of(6) < 0 && out == 2 && round_paused());
    hit(0, START);
    CHECK(!round_paused() && !out);
    hit(6, CROSS);
    CHECK(player_pads[1] == 6);
    pull(6);
    CHECK(out == 2);
    plug(6);
    hit(6, CROSS);              /* the head it had */
    CHECK(player_pads[1] == 6 && !out);
    pull(6);
    plug(1);
    hit(1, CROSS);              /* or the controller with the head's number */
    CHECK(player_pads[1] == 1 && !out);
    hit(0, START);
    plug(7);
    hit(7, CROSS);
    CHECK(head_of(7) < 0 && player_pads[0] == 0 && player_pads[1] == 1 && player_pads[2] == 4 && player_pads[3] == 5);
    look("four");

    /* All four are out: another one's Cross does nothing, its START goes on with a head of theirs. */
    static const int four[PLAYER_MAX] = {0, 1, 4, 5}, others[PLAYER_MAX] = {7, 1, 4, 5};
    for (int i = 0; i < PLAYER_MAX; i++)
        pull(four[i]);
    CHECK(out == 15 && round_paused());
    hit(7, CROSS);
    CHECK(head_of(7) < 0 && out == 15);
    hit(7, START);
    CHECK(player_pads[0] == 7 && !out && !round_paused());
    for (int i = 1; i < PLAYER_MAX; i++) {
        plug(others[i]);
        hit(others[i], CROSS);
        CHECK(player_pads[i] == others[i]);
    }
    end_round(1, 2, 3, 4);      /* the same on a board */
    for (int i = 0; i < PLAYER_MAX; i++)
        pull(others[i]);
    plug(6);
    hit(6, CROSS);
    CHECK(head_of(6) < 0 && out == 15);
    hit(6, START);
    CHECK(screen == RESULT && player_pads[0] == 6 && !out && points_are(1, 2, 3, 4));
    wait_for(170);
    hit(6, CROSS);
    CHECK(match_round == 2 && !round_paused());
}

/* The cross and the stick choose the row. */
static void rows(void)
{
    begin(1, 1);
    run(200);
    static const struct { int button, y, row; } holds_at[] = {{-1, 0, STATE_MID},     {-1, 32767, STATE_DOWN}, {-1, -32767, STATE_UP},
                                                            {-1, 9000, STATE_MID}, {-1, -9000, STATE_MID},  {UP, 0, STATE_UP},
                                                            {DOWN, 0, STATE_DOWN}};
    for (unsigned i = 0; i < sizeof holds_at / sizeof *holds_at; i++) {
        test_pads[0].buttons = holds_at[i].button < 0 ? 0 : 1u << holds_at[i].button;
        test_pads[0].y = (int16_t)holds_at[i].y;
        run(2);
        CHECK(held[0] == holds_at[i].row);
    }
}

/* A sign is drawn again when only its name changes. */
static void sign_of_a_new_player(void)
{
    begin(1, 3);
    run(200);
    look("before");
    plug(1);
    hit(1, CROSS);
    CHECK(person(1) && !scores[1]);
    look("joined");
}

/* ---- the marks in the files */

static uint8_t *file(const char *dir, const char *name, int w, int h)
{
    static uint8_t data[2][8 + 4 * 96 * 224 + 1];
    static int turn;
    uint8_t *d = data[turn ^= 1];
    char path[512];
    snprintf(path, sizeof path, FILES "/%s/%s.rgba", dir, name);
    FILE *f = fopen(path, "rb");
    const size_t n = f ? fread(d, 1, sizeof data[0], f) : 0;
    if (f)
        fclose(f);
    const bool ok = n == 8 + 4 * (size_t)(w * h) && !memcmp(d, "RGBA", 4) && (d[4] << 8 | d[5]) == w && (d[6] << 8 | d[7]) == h;
    CHECK(ok);
    if (!ok)
        exit(1);
    return d + 8;
}

static void marks_on_notes(void)
{
    uint8_t cells[4 * 4 * MARK * MARK];
    memcpy(cells, file("romfs/sheets", "marks", 4 * MARK, MARK), sizeof cells);
    int notes = 0;
    for (int head = 0; head <= PLAYER_MAX; head++) {
        char name[24];
        snprintf(name, sizeof name, "note-%d", head);
        const uint8_t *p = file("romfs/sheets", name, 96, 224), *q = file("plain", name, 96, 224);
        if (head == PLAYER_MAX) {
            CHECK(!memcmp(p, q, 4 * 96 * 224));         /* white: everybody's */
            break;
        }
        for (int note = 0; note < 21; note++, notes++) {
            const int left = note % 3 * 32, top = note / 3 * 32;
            int fits = 0;
            /* At one place of the note the mark, and around it what is there without one. */
            for (int at = 0; at < (33 - MARK) * (33 - MARK); at++) {
                const int x0 = at % (33 - MARK), y0 = at / (33 - MARK);
                bool same = true;
                for (int y = 0; y < 32 && same; y++)
                    for (int x = 0; x < 32 && same; x++) {
                        const int i = 4 * ((top + y) * 96 + left + x);
                        const bool in = x >= x0 && y >= y0 && x < x0 + MARK && y < y0 + MARK;
                        const uint8_t *m = cells + (in ? 4 * ((y - y0) * 4 * MARK + head * MARK + x - x0) : 0);
                        same = !memcmp(p + i, in && m[3] ? m : q + i, 4);
                    }
                fits += same;
            }
            if (fits != 1) {
                bad++;
                printf("wrong: %s, step %d of kind %d does not have the mark of head %d\n", name, note % 3, note / 3, head + 1);
            }
        }
    }
    printf("  %d notes with their head's mark\n", notes);
}

/* ---- the cuts of the tune */

static int16_t heard_at[4096];

static void take(int n)
{
    memset(heard_at, 1, sizeof heard_at);
    audio(NULL, (Uint8 *)heard_at, 2 * n);
}

/* The tune goes on from this very sample, and `counted` says whether its counter runs on. */
static int cut_from(int before, bool counted, bool silent)
{
    const uint32_t at = music.at;
    CHECK(music.cut);
    take(RATE * 30 / 1000);
    CHECK(heard_at[0] == before);
    CHECK(music.at - at == (counted ? RATE * 30 / 1000 : 0u));
    if (silent) {
        take(400);
        for (int i = 0; i < 400; i++)
            CHECK(!heard_at[i]);
    }
    return before < 0 ? -before : before;
}

static void cuts(void)
{
    begin(1, 3);
    int step, most = 0;
    for (int k = 0; k < 40; k++) {
        run(17 + k);
        test_dead_sound = true;         /* from here on the test takes the samples */
        memset(music.voices, 0, sizeof music.voices);
        take(100 + k);
        const int a = heard_at[99 + k];
        set_pause(true);
        step = cut_from(a, false, true), most = step > most ? step : most;
        set_pause(false);
        CHECK(cut_from(0, true, false) == 0);
        const int b = music.last;
        turn_music();
        step = cut_from(b, true, true), most = step > most ? step : most;
        turn_music();
        cut_from(0, true, false);
        /* START twice, one picture after the other: the second cut comes in the first one's fade. */
        take(50);
        const int c = heard_at[49];
        set_pause(true);
        take(20);
        CHECK(heard_at[0] == c);
        const int d = heard_at[19];
        set_pause(false);
        turn_music();
        step = cut_from(d, true, true), most = step > most ? step : most;
        turn_music();
        test_dead_sound = false;
    }
    printf("  the longest step that was smoothed: %d\n", most);

    /* A cut starts from the tune alone: an effect goes on by itself. */
    run(30);
    test_dead_sound = true;
    memset(music.voices, 0, sizeof music.voices);
    audio_sfx_play(SFX_OW);
    take(200);
    CHECK(!music.tail && heard_at[199] != music.last && music.last == sounds[T_ROUND].samples[music.at - 1] * ROUND_VOLUME / 256);
    test_dead_sound = false;

    /* A device that takes nothing for a while: the clock puts the tune where the picture is, and that is a cut too. */
    test_dead_sound = true;
    run(100);
    test_dead_sound = false;
    uint32_t at = music.at;
    for (int i = 0; i < 10 && music.at == at; i++)
        run(1);                 /* until it takes a block again */
    CHECK(music.at == at + SAMPLES && !music.cut);
    test_dead_sound = true;
    at = music.at;
    run(1);
    CHECK(music.at != at && music.cut);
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
    {"menus", menus}, {"one-round", one_round}, {"three-rounds", three_rounds}, {"boards", boards_of_a_match}, {"five-rounds", five_rounds},
    {"winners", who_wins}, {"end-match", end_match}, {"pulled-out", pulled_out}, {"pulled-at-a-board", pulled_at_a_board},
    {"more-controllers", more_controllers}, {"rows", rows}, {"sign", sign_of_a_new_player}, {"marks", marks_on_notes}, {"cuts", cuts},
    {"no-sound", no_sound}};

int main(int argc, char **argv)
{
    int failed = 0;
    shots = argc > 1 ? argv[1] : NULL;
    if (chdir(FILES))           /* where the game keeps MUSIC OFF */
        return 1;
    for (unsigned i = 0; i < sizeof cases / sizeof *cases; i++) {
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
