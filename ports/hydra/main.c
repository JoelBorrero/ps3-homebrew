/* Hydra Harmonics' SDL2 part for the PS3 (tickets 060, 061; docs/hydra.md), written for this project: files, controllers, sounds, text and
 * screens around upstream's rules and pictures, in place of upstream's intro, outro, sound and main files. It is built for the
 * Switch with SDL2 and translated, as Capture the Flag is. The round itself is in round.c, the match in match.c.
 *
 * Everything is drawn into one texture of 320x240, which each frame copies 3 times larger to the middle of the 1280x720 window: that
 * plain copy is what the PS3's RSX scales (042). */
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"
#include "effects.h"
#include "hydra.h"
#include "logic.h"
#include "match.h"
#include "notes.h"
#include "round.h"
#include "ui.h"

/* libnx's: opens the program's files as romfs:/. */
uint32_t romfsMountSelf(const char *name);

#define W 320
#define H 240
#define PADS 8                  /* what SDL has on a Switch, plugged in or not */

static SDL_Renderer *ren;

static void fail(const char *what, const char *name)
{
    printf("hydra: %s %s\n", what, name);
    fflush(stdout);
    exit(1);
}

static uint8_t *read_file(const char *dir, const char *name, const char *ext, size_t *size)
{
    char path[96];
    snprintf(path, sizeof path, "romfs:/%s/%s%s", dir, name, ext);
    uint8_t *data = SDL_LoadFile(path, size);
    if (!data)
        fail("cannot read", path);
    return data;
}

uint8_t *n64_read_sprite(const char *name, size_t *size)
{
    return read_file("sheets", name, ".rgba", size);
}

void n64_bad_sprite(const char *name)
{
    fail("not a sprite:", name);
}

/* ---- sound --------------------------------------------------------------------- */

#define RATE 22050              /* synth.c's */
#define SAMPLES 512             /* in one call of audio(); round.c's HELD counts on it */
#define VOICES 8
#define ONE 4096                /* a voice's speed, as it was made */
#define ROUND_VOLUME 110        /* of 256 */
#define MENU_VOLUME 60

enum { T_ROUND, T_MENU, S_BITE, S_GULP, S_EWW, S_OW, S_DOWN, S_UP, S_ROLL, S_WIN, S_TICK, SOUNDS, T_NONE = -1 };
static const char *const sound_names[SOUNDS] = {"round", "menu", "bite", "gulp", "eww", "ow", "down", "up", "roll", "win", "tick"};
static struct {
    const int16_t *samples;
    uint32_t count;
} sounds[SOUNDS];

/* Changed only while the device is locked. */
static struct {
    int tune;
    uint32_t at;                /* the samples taken of it; the round's goes on counting after its end */
    bool stopped;               /* in a pause */
    bool quiet;                 /* MUSIC OFF: it counts, and nothing is heard */
    struct {
        int sound;
        uint32_t at, speed;     /* in 1/ONE of a sample; speed 0 is no sound */
    } voices[VOICES];
    int next;
    bool cut;                   /* the next sample does not follow the last one */
    int32_t last, tail;         /* the tune's last sample; what is left of the step at a cut, which fades so that it is no click */
} music = {.tune = T_NONE};
static SDL_AudioDeviceID device;

static uint32_t little(const uint8_t *p, int bytes)
{
    uint32_t v = 0;
    for (int i = bytes; i-- > 0;)
        v = v << 8 | p[i];
    return v;
}

/* The files are synth.c's: a head of 44 bytes, then the samples, little-endian as the Switch this is built for. */
static void load_sound(int i)
{
    size_t size;
    const uint8_t *d = read_file("audio", sound_names[i], ".wav", &size);
    if (size <= 44 || memcmp(d, "RIFF", 4) || memcmp(d + 36, "data", 4) || little(d + 24, 4) != RATE || little(d + 40, 4) != size - 44)
        fail("not a sound:", sound_names[i]);
    sounds[i].samples = (const int16_t *)(d + 44);
    sounds[i].count = (uint32_t)(size - 44) / 2;
    if (i == T_ROUND && sounds[i].count != round_samples())
        fail("not the tune of the notes:", sound_names[i]);
}

static void audio(void *user, Uint8 *stream, int len)
{
    (void)user;
    int16_t *out = (int16_t *)stream;
    for (int i = 0; i < len / 2; i++) {
        int32_t v = 0;
        if (music.tune != T_NONE && !music.stopped) {
            if (music.tune == T_MENU && music.at >= sounds[T_MENU].count)
                music.at = 0;
            if (music.at < sounds[music.tune].count && !music.quiet)
                v = sounds[music.tune].samples[music.at] * (music.tune == T_MENU ? MENU_VOLUME : ROUND_VOLUME) / 256;
            music.at++;
        }
        if (music.cut) {
            music.tail = music.last - v;
            music.cut = false;
        }
        v += music.tail;
        music.tail = music.tail * 63 / 64;
        music.last = v;
        for (int k = 0; k < VOICES; k++) {
            if (!music.voices[k].speed)
                continue;
            const uint32_t at = music.voices[k].at / ONE;
            if (at >= sounds[music.voices[k].sound].count) {
                music.voices[k].speed = 0;
                continue;
            }
            v += sounds[music.voices[k].sound].samples[at] / 2;
            music.voices[k].at += music.voices[k].speed;
        }
        out[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
    }
}

static void open_sound(void)
{
    for (int i = 0; i < SOUNDS; i++)
        load_sound(i);
    const SDL_AudioSpec want = {.freq = RATE, .format = AUDIO_S16LSB, .channels = 1, .samples = SAMPLES, .callback = audio};
    device = SDL_OpenAudioDevice(NULL, 0, &want, NULL, 0);
    if (device)
        SDL_PauseAudioDevice(device, 0);
}

/* What the rules ask for (audio.h). A head in a higher row sounds higher. */
void audio_sfx_play(int sfx)
{
    static const uint16_t speeds[STATE_COUNT] = {ONE * 127 / 100, ONE, ONE * 82 / 100};
    uint32_t speed = ONE;
    int sound;
    if (sfx < SFX_SLIDE_WHISTLE_DOWN) {
        sound = sfx < SFX_AAH_MIN ? S_GULP : sfx < SFX_EWW_MIN ? S_BITE : S_EWW;
        speed = speeds[hydras[sfx % PLAYER_MAX].state];
    } else {
        sound = sfx == SFX_SLIDE_WHISTLE_DOWN ? S_DOWN
                : sfx == SFX_SLIDE_WHISTLE_UP ? S_UP
                : sfx == SFX_OW               ? S_OW
                : sfx == SFX_ROLL             ? S_ROLL
                : sfx == SFX_WIN              ? S_WIN
                                              : S_TICK;
    }
    SDL_LockAudioDevice(device);
    music.voices[music.next].sound = sound;
    music.voices[music.next].at = 0;
    music.voices[music.next].speed = speed;
    music.next = (music.next + 1) % VOICES;
    SDL_UnlockAudioDevice(device);
}

/* A tune from its beginning; the menus' goes on when it already plays. */
static void play_tune(int tune)
{
    SDL_LockAudioDevice(device);
    if (music.tune != tune || tune == T_ROUND)
        music.at = 0;
    music.cut = true;
    music.tune = tune;
    music.stopped = false;
    SDL_UnlockAudioDevice(device);
}

/* MUSIC OFF is kept as a file that is there. When it cannot be written the game goes on, and it is forgotten. */
#define QUIET_FILE "hydra-music-off"

static void turn_music(void)
{
    SDL_LockAudioDevice(device);
    music.quiet = !music.quiet;
    music.cut = true;
    SDL_UnlockAudioDevice(device);
    if (!music.quiet) {
        remove(QUIET_FILE);
        return;
    }
    FILE *f = fopen(QUIET_FILE, "wb");
    if (f) {
        fputc('1', f);
        fclose(f);
    }
}

static bool kept_quiet(void)
{
    FILE *f = fopen(QUIET_FILE, "rb");
    if (f)
        fclose(f);
    return f != NULL;
}

/* ---- text ---------------------------------------------------------------------- */

extern const uint8_t font8x8[95][8];    /* engine/src/font8x8.c, from the space on */

enum { WHITE = PLAYER_MAX, GOLD = PLAYER_4 };   /* 0 to 3 are the heads' colours */
static const color_t inks[PLAYER_MAX + 1] = {
    {255, 90, 90, 255}, {120, 230, 90, 255}, {110, 170, 255, 255}, {255, 205, 70, 255}, {255, 255, 255, 255}};
static SDL_Texture *fonts[2];           /* small, and twice as large; a letter with its dark edge under the other */

#define EDGED(big) (8 * ((big) + 1) + 2)
#define ADVANCE(big) (7 * ((big) + 1))

static SDL_Texture *texture(int access, int w, int h, SDL_BlendMode blend)
{
    SDL_Texture *t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, access, w, h);
    if (!t)
        fail("no texture:", SDL_GetError());
    SDL_SetTextureBlendMode(t, blend);
    return t;
}

static bool ink(int letter, int x, int y, int scale)
{
    return x >= 0 && y >= 0 && x < 8 * scale && y < 8 * scale && font8x8[letter][y / scale] >> (7 - x / scale) & 1;
}

static void make_font(int big)
{
    const int side = EDGED(big);
    uint8_t *px = calloc((size_t)(95 * side * side), 4);
    if (!px)
        fail("no memory for", "the font");
    for (int c = 0; c < 95; c++)
        for (int y = 0; y < side; y++)
            for (int x = 0; x < side; x++) {
                uint8_t *p = px + 4 * ((c * side + y) * side + x);
                if (ink(c, x - 1, y - 1, big + 1))
                    p[0] = p[1] = p[2] = 255;
                for (int i = 0; i < 9; i++)
                    if (ink(c, x - 2 + i % 3, y - 2 + i / 3, big + 1))
                        p[3] = 255;
            }
    fonts[big] = texture(SDL_TEXTUREACCESS_STATIC, side, 95 * side, SDL_BLENDMODE_BLEND);
    SDL_UpdateTexture(fonts[big], NULL, px, side * 4);
    free(px);
}

static int text_width(int big, const char *s)
{
    return (int)strlen(s) * ADVANCE(big);
}

static void text(int x, int y, int big, int colour, const char *s)
{
    const int side = EDGED(big);
    SDL_SetTextureColorMod(fonts[big], inks[colour].r, inks[colour].g, inks[colour].b);
    for (; *s; s++, x += ADVANCE(big))
        if (*s != ' ')
            SDL_RenderCopy(ren, fonts[big], &(SDL_Rect){0, (*s - ' ') * side, side, side}, &(SDL_Rect){x - 1, y - 1, side, side});
}

static void centred(int middle, int y, int big, int colour, const char *s)
{
    text(middle - text_width(big, s) / 2, y, big, colour, s);
}

/* ---- the state of the program -------------------------------------------------- */

typedef enum { TITLE, WHO, RULES, PLAY, RESULT } Screen;
static Screen screen;
static uint32_t pictures;       /* since the start */
static int after;               /* pictures since the round's end */

/* A head's player: a pad, or -1 for the computer. */
static int player_pads[PLAYER_MAX] = {-1, -1, -1, -1};
static SDL_GameController *pads[PADS];
static bool person_won[PLAYER_MAX];     /* who played to the round's end, or joined on its board */
static unsigned out;                    /* a bit for each head whose pad was pulled out in this pause, or on the board before it */
static int gone[PLAYER_MAX];            /* which pad that was */
static bool ending;                     /* END MATCH was pressed once; the second time ends it */

/* HOW TO PLAY: EASY has a softer rule than the other two levels. */
static bool rule_shown[2];
static int rules_for;                   /* the head whose player opened it */
static bool rules_then_play;

static int rule(void)
{
    return port_level != DIFF_EASY;
}

static bool person(int head)
{
    return player_pads[head] >= 0;
}

/* ---- the pictures ------------------------------------------------------------------ */

#define CURTAIN_LOW 215         /* where it ends when it is closed */
#define CURTAIN_UP 205          /* how far it opens */

static SDL_Texture *frame;              /* the whole picture */
static SDL_Texture *closed;             /* the closed curtain, behind the menus */
static sprite_t *drape;

static void draw_drape(int s0, int t0, int w, int h, int x, int y)
{
    rdpq_sprite_blit(drape, (float)x, (float)y, &(rdpq_blitparms_t){.s0 = s0, .t0 = t0, .width = w, .height = h});
}

/* Folds, waves that come together as it goes up, and a hem. The picture has two rows of folds, ten of a wave and ten of the hem. */
static void draw_curtain(int up)
{
    const int low = CURTAIN_LOW - up, wide = drape->width;
    const surface_t surface = sprite_get_pixels(drape);
    rdpq_tex_upload_sub(TILE0, &surface, NULL, 0, 0, wide, 2);
    for (int x = -wide / 2; x < W; x += wide) {
        rdpq_texture_rectangle(TILE0, (float)x, 0, (float)(x + wide), (float)low, 0, 0);
        for (int j = 0; j < 9; j++) {
            const int y = 10 + j * 25 - up * (j + 4) / 12;
            if (y > -10 && y < low)
                draw_drape(0, 2, wide, 10, x, y);
        }
        draw_drape(0, 12, wide, 10, x, low);
    }
}

/* It stays closed for a moment, then goes up faster. */
static int curtain_up(int ticks)
{
    const int up = ticks < 40 ? ticks : 40 + 3 * (ticks - 40);
    return up < CURTAIN_UP ? up : CURTAIN_UP;
}

/* A board on two ropes. ui_panel_draw is slow, so each board is drawn once, into a picture of its own. */
typedef enum { BOARD_MENU, BOARD_RESULT, BOARD_PAUSE, BOARDS } Board;
static const SDL_Rect boards[BOARDS] = {{20, 20, 280, 202}, {200, 20, 116, 130}, {80, 70, 160, 90}};
static SDL_Texture *board_pictures[BOARDS];

static void make_board(Board b)
{
    const SDL_Rect *r = &boards[b];
    board_pictures[b] = texture(SDL_TEXTUREACCESS_TARGET, W, H, SDL_BLENDMODE_NONE);
    SDL_SetRenderTarget(ren, board_pictures[b]);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    ui_panel_draw((float)r->x, (float)r->y, (float)(r->x + r->w), (float)(r->y + r->h));
}

static void draw_board(Board b)
{
    const SDL_Rect *r = &boards[b], ropes[2] = {{r->x + 10, 0, 8, r->y}, {r->x + r->w - 18, 0, 8, r->y}};
    SDL_RenderCopy(ren, board_pictures[b], r, r);
    for (int i = 0; i < 2; i++)
        SDL_RenderCopy(ren, board_pictures[b], &ropes[i], &ropes[i]);
}

static void draw_note(int colour, notes_types_t type, int x, int y)
{
    const int step = (int)(pictures / 24 % 3);
    rdpq_sprite_blit(note_sprites[colour], (float)x, (float)y,
                     &(rdpq_blitparms_t){.s0 = step * NOTE_WIDTH, .t0 = (int)type * NOTE_HEIGHT, .width = NOTE_WIDTH, .height = NOTE_HEIGHT});
}

static void name_of(char *s, size_t size, int head, bool is_person)
{
    if (is_person)
        snprintf(s, size, "P%d", head + 1);
    else
        snprintf(s, size, "CPU");
}

/* Each head's mark, as sheets.py draws it on the notes. */
#define MARK 11
static sprite_t *marks;

static void draw_mark(int head, int x, int y)
{
    rdpq_sprite_blit(marks, (float)x, (float)y, &(rdpq_blitparms_t){.s0 = MARK * head, .width = MARK, .height = MARK});
}

/* At the foot of the neck: a head changes its place, and the coat under it stays. The neck's middle is hydra.c's collar_offsets + 12. */
static void draw_neck_mark(int head)
{
    static const uint8_t left[PLAYER_MAX] = {23, 19, 17, 13};
    if (hydras[head].animation != HYDRA_ANIMATION_SWAP_WAIT)
        draw_mark(head, (int)hydras[head].x + left[hydras[head].pos], 142);
}

/* Under each head: its mark, whose it is, and the points of this round. Each is drawn when it changes, and copied. */
#define SIGN_W 38
#define SIGN_H 28
static SDL_Texture *signs;

static void draw_sign(int head)
{
    static const color_t cloth[PLAYER_MAX] = {{196, 40, 60, 255}, {48, 150, 70, 255}, {50, 90, 190, 255}, {200, 140, 30, 255}};
    static int shown[PLAYER_MAX];           /* 0: nothing yet */
    const bool who = screen == RESULT ? person_won[head] : person(head);
    const int points = scores_get((uint8_t)head), now = 2 * points + who + 1000, x = SIGN_W * head;
    if (shown[head] != now) {
        char s[16];
        shown[head] = now;
        SDL_SetRenderTarget(ren, signs);
        rdpq_set_mode_fill(RGBA32(40, 20, 24, 255));
        rdpq_fill_rectangle((float)x, 0, (float)(x + SIGN_W), SIGN_H);
        rdpq_set_mode_fill(cloth[head]);
        rdpq_fill_rectangle((float)(x + 1), 1, (float)(x + SIGN_W - 1), SIGN_H - 1);
        name_of(s, sizeof s, head, who);
        draw_mark(head, x + 1, 1);
        centred(x + 24, 2, 0, WHITE, s);
        snprintf(s, sizeof s, "%d", points);
        centred(x + 19, 11, 1, WHITE, s);
        SDL_SetRenderTarget(ren, frame);
    }
    SDL_RenderCopy(ren, signs, &(SDL_Rect){x, 0, SIGN_W, SIGN_H}, &(SDL_Rect){(int)hydras[head].x - 2, 212, SIGN_W, SIGN_H});
}

static void draw_title(void)
{
    centred(W / 2, 34, 1, GOLD, "HYDRA HARMONICS");
    centred(W / 2, 56, 0, WHITE, "EAT YOUR NOTES IN TIME!");
    if (pictures / 32 % 2 == 0)
        text(196, 140, 0, WHITE, "PRESS START");
    text(196, 214, 0, WHITE, "BY CATCH-64, 2024");
    text(196, 226, 0, WHITE, "SELECT: LEAVE");
}

static void draw_who(void)
{
    static const char *const levels[3] = {"LEFT, RIGHT: COMPUTER EASY", "LEFT, RIGHT: COMPUTER NORMAL", "LEFT, RIGHT: COMPUTER HARD"};
    static const char *const rounds[3] = {"UP, DOWN: 1 ROUND", "UP, DOWN: 3 ROUNDS", "UP, DOWN: 5 ROUNDS"};
    draw_board(BOARD_MENU);
    centred(W / 2, 32, 1, GOLD, "WHO PLAYS?");
    for (int i = 0; i < PLAYER_MAX; i++) {
        const int middle = 64 + 64 * i;
        char s[16];
        name_of(s, sizeof s, i, person(i));
        draw_note(i, person(i) ? NOTES_TYPE_SWEET : NOTES_TYPE_STANDARD, middle - 16, 54);
        centred(middle, 92, 1, person(i) ? i : WHITE, s);
    }
    centred(W / 2, 114, 0, WHITE, "PRESS CROSS TO JOIN");
    centred(W / 2, 132, 0, GOLD, rounds[match_length / 2]);
    centred(W / 2, 145, 0, GOLD, levels[port_level]);
    centred(W / 2, 161, 0, WHITE, music.quiet ? "SQUARE: MUSIC OFF" : "SQUARE: MUSIC ON");
    centred(W / 2, 174, 0, WHITE, "TRIANGLE: HOW TO PLAY");
    centred(W / 2, 194, 0, GOLD, "START: PLAY   CIRCLE: BACK");
}

static void draw_rules(void)
{
    const int c = rules_for, other = (c + 1) % PLAYER_MAX;
    draw_board(BOARD_MENU);
    centred(W / 2, 32, 1, GOLD, "HOW TO PLAY");
    text(38, 53, 0, WHITE, "HOLD UP OR DOWN: ROW");
    text(38, 65, 0, WHITE, "CROSS: BITE AT LIPS, ON THE BEAT");
    draw_note(c, NOTES_TYPE_STANDARD, 34, 74);
    draw_note(PLAYER_MAX, NOTES_TYPE_STANDARD, 66, 74);
    text(104, 88, 0, WHITE, "YOUR MARK, OR WHITE: 1");
    draw_note(c, NOTES_TYPE_SWEET, 34, 102);
    text(68, 116, 0, WHITE, "SWEET: 2");
    draw_note(c, NOTES_TYPE_SOUR, 142, 102);
    text(178, 116, 0, WHITE, "YOUR SOUR: -1");
    draw_note(c, NOTES_TYPE_SWAP_RANDOM, 34, 130);
    draw_note(c, NOTES_TYPE_SWAP_ALL, 66, 130);
    text(104, 144, 0, WHITE, "HEADS SWAP PLACES: 1");
    draw_note(other, NOTES_TYPE_STANDARD, 34, 158);
    if (port_level == DIFF_EASY) {
        text(68, 172, 0, WHITE, "BITING ANOTHER COLOUR: OUCH!");
    } else {
        text(68, 166, 0, WHITE, "ANOTHER COLOUR IN YOUR ROW:");
        text(68, 178, 0, WHITE, "OUCH!");
    }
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
    draw_board(BOARD_PAUSE);
    centred(W / 2, 80, 1, GOLD, "PAUSE");
    if (out) {
        int x = W / 2 + 4;
        for (int i = 0; i < PLAYER_MAX; i++)
            x -= out >> i & 1 ? 10 : 0;
        centred(W / 2, 101, 0, WHITE, "CONTROLLER OFF:");
        for (int i = 0; i < PLAYER_MAX; i++)
            if (out >> i & 1) {
                name_of(s, sizeof s, i, true);
                text(x, 112, 0, i, s);
                x += 21;
            }
    } else {
        if (match_length > 1) {
            snprintf(s, sizeof s, "ROUND %d OF %d", match_round, match_length);
            centred(W / 2, 101, 0, GOLD, s);
        }
        centred(W / 2, 114, 0, WHITE, music.quiet ? "SQUARE: MUSIC OFF" : "SQUARE: MUSIC ON");
    }
    centred(W / 2, 126, 0, WHITE, "START: GO ON");
    centred(W / 2, 138, 0, WHITE, match_length > 1 ? end_line("SELECT: END MATCH") : "SELECT: MENU");
}

/* The drum roll, then the round's points. After that a match shows the points of all its rounds, but not after the first one, which has
 * the same. Then the buttons: until they are there nothing can be pressed. */
#define NAMES_AT 100
#define TOTALS_AT 240
#define BUTTONS_AFTER 60        /* pictures after the last board */
#define END_BUTTONS_AFTER 180   /* after a match's: somebody still bites, and the others want to read it */
#define MENU_TUNE_AT 200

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
    return after > (match_round > 1 ? TOTALS_AT : NAMES_AT) + (match_end() ? END_BUTTONS_AFTER : BUTTONS_AFTER);
}

/* Over the heads at the end of a match: "P1+P3" and "WIN!". */
static void draw_winners(void)
{
    char s[16];
    int n = 0, left, wide = -14, x;
    for (int i = 0; i < PLAYER_MAX; i++)
        if (match_wins(i)) {
            n++;
            wide += MARK + 2 + 14 * (person_won[i] ? 3 : 4);
        }
    x = 100 - wide / 2;
    left = n;
    for (int i = 0; i < PLAYER_MAX && n < PLAYER_MAX; i++)
        if (match_wins(i)) {
            name_of(s, sizeof s, i, person_won[i]);
            draw_mark(i, x, 36);
            text(x + MARK + 2, 33, 1, i, s);
            x += MARK + 2 + 14 * (int)strlen(s);
            if (--left) {
                text(x, 33, 1, WHITE, "+");
                x += 14;
            }
        }
    if (n == PLAYER_MAX)
        centred(100, 33, 1, WHITE, "ALL");
    centred(100, 53, 1, GOLD, n > 1 ? "WIN!" : "WINS!");
}

static void draw_result(void)
{
    const bool all = totals();
    int points[PLAYER_MAX], order[PLAYER_MAX] = {0, 1, 2, 3};
    char s[40];
    draw_board(BOARD_RESULT);
    if (match_length == 1)
        snprintf(s, sizeof s, "HATS OFF TO");
    else if (all && match_last())
        snprintf(s, sizeof s, "THE MATCH");
    else if (all)
        snprintf(s, sizeof s, "AFTER %d OF %d", match_round, match_length);
    else if (match_last())
        snprintf(s, sizeof s, "ROUND %d: X2", match_round);
    else
        snprintf(s, sizeof s, "ROUND %d OF %d", match_round, match_length);
    centred(258, 34, 0, all ? GOLD : WHITE, s);
    if (after <= NAMES_AT)
        return;
    for (int i = 0; i < PLAYER_MAX; i++)
        points[i] = all ? match_points[i] : scores_get((uint8_t)i) * match_factor();
    for (int i = 1; i < PLAYER_MAX; i++)        /* equal points stay in the players' order */
        for (int j = i; j > 0 && points[order[j]] > points[order[j - 1]]; j--) {
            const int t = order[j];
            order[j] = order[j - 1];
            order[j - 1] = t;
        }
    for (int i = 0; i < PLAYER_MAX; i++) {
        const int head = order[i], y = 50 + 20 * i;
        name_of(s, sizeof s, head, person_won[head]);
        draw_mark(head, 207, y + 3);
        text(219, y, 1, head, s);
        if (points[head] == points[order[0]])
            text(260, y + 4, 0, GOLD, "*");
        snprintf(s, sizeof s, "%3d", points[head]);
        text(266, y, 1, WHITE, s);
    }
    if (all && match_last())
        draw_winners();
    if (!buttons())
        return;
    if (match_last()) {
        text(204, 166, 0, WHITE, match_end() ? "START: AGAIN" : "CROSS: AGAIN");
        text(204, 180, 0, WHITE, "CIRCLE: MENU");
        return;
    }
    if (match_round + 1 == match_length)
        text(198, 154, 0, GOLD, "NEXT: POINTS X2");
    snprintf(s, sizeof s, "CROSS: ROUND %d", match_round + 1);
    text(198, 168, 0, WHITE, s);
    text(198, 182, 0, WHITE, end_line("CIRCLE: END MATCH"));
}

/* On the closed curtain before a round of a match. It goes up with it. The pause has its place. */
static void draw_round_name(void)
{
    char s[40];
    const int up = curtain_up(round_ticks());
    if (match_length == 1 || up >= 120 || round_paused())
        return;
    snprintf(s, sizeof s, "ROUND %d OF %d", match_round, match_length);
    centred(W / 2, 90 - up, 1, WHITE, s);
    if (match_end())
        centred(W / 2, 114 - up, 1, GOLD, "POINTS X2");
}

static void draw(void)
{
    SDL_SetRenderTarget(ren, frame);
    if (screen == WHO || screen == RULES) {
        SDL_RenderCopy(ren, closed, NULL, NULL);
    } else {
        ui_draw();
        hydra_draw();
        if (screen != TITLE) {
            for (int i = 0; i < PLAYER_MAX; i++)
                draw_neck_mark(i);
            notes_draw();
            for (int i = 0; i < PLAYER_MAX; i++)
                draw_sign(i);
            effects_draw();
        }
        draw_curtain(screen == PLAY ? curtain_up(round_ticks()) : CURTAIN_UP);
    }
    switch (screen) {
    case TITLE:  draw_title(); break;
    case WHO:    draw_who(); break;
    case RULES:  draw_rules(); break;
    case PLAY:
        draw_round_name();
        if (round_paused())
            draw_pause();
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

static void to_title(void)
{
    screen = TITLE;
    stage = STAGE_START;
    game_speed = NOTE_SPEED_SLOW;
    hydra_reset();
    notes_reset();
    effects_destroy_all();
}

static void to_who(void)
{
    screen = WHO;
    out = 0;
    play_tune(T_MENU);
}

static void to_rules(int head, bool then_play)
{
    screen = RULES;
    rules_for = head;
    rules_then_play = then_play;
    rule_shown[rule()] = true;
}

static void set_pause(bool on)
{
    round_pause(on);
    out = 0;
    SDL_LockAudioDevice(device);
    music.stopped = on;
    music.cut = true;
    SDL_UnlockAudioDevice(device);
}

static void to_round(void)
{
    const unsigned named = out;
    screen = PLAY;
    out = 0;
    round_start(pictures);      /* when somebody presses is the only chance in it */
    play_tune(T_ROUND);
    if (named) {                /* pulled out on the board */
        set_pause(true);
        out = named;
    }
}

static void to_match(void)
{
    match_start();
    to_round();
}

static void to_result(void)
{
    screen = RESULT;
    after = 0;
    for (int i = 0; i < PLAYER_MAX; i++)
        person_won[i] = person(i);
    match_add();
    audio_sfx_play(SFX_ROLL);
}

/* ---- controllers -------------------------------------------------------------------- */

static int head_of(int pad)
{
    for (int i = 0; i < PLAYER_MAX; i++)
        if (player_pads[i] == pad)
            return i;
    return -1;
}

/* The head that the pad had when it was pulled out, or the one with the pad's own number, which its light shows; another free one if
 * that is taken, but not one that the pause still names. -1 when there is none. */
static int join(int pad)
{
    int head = -1;
    for (int i = 0; i < PLAYER_MAX; i++)
        if (out >> i & 1 && gone[i] == pad)
            head = i;
    if (head < 0 && pad < PLAYER_MAX && !person(pad))
        head = pad;
    for (int i = 0; i < PLAYER_MAX && head < 0; i++)
        if (!person(i) && !(out >> i & 1))
            head = i;
    if (head >= 0) {
        player_pads[head] = pad;
        out &= ~(1u << head);
        if (screen == RESULT)
            person_won[head] = true;
        audio_sfx_play(SFX_TICK);
    }
    return head;
}

/* When all four pads are out, START of another one frees their heads, as a player's START does, and takes one. */
static int join_anyway(int pad)
{
    for (int i = 0; i < PLAYER_MAX; i++)
        if (person(i))
            return -1;
    out = 0;
    return join(pad);
}

static void press(int pad, int button)
{
    const bool cross = button == SDL_CONTROLLER_BUTTON_A, start = button == SDL_CONTROLLER_BUTTON_START;
    const bool circle = button == SDL_CONTROLLER_BUTTON_B, square = button == SDL_CONTROLLER_BUTTON_X;
    const int head = head_of(pad);
    const bool sure = ending || match_length == 1;
    ending = false;
    if (head < 0) {
        if (!(cross || start) || (join(pad) < 0 && (!start || join_anyway(pad) < 0)))
            return;
        if (screen == TITLE)
            to_who();
        else if (screen == PLAY && round_paused() && start)
            set_pause(false);
        return;
    }
    switch (screen) {
    case TITLE:
        if (cross || start)
            to_who();
        break;
    case WHO:
        if (square) {
            turn_music();
        } else if (button == SDL_CONTROLLER_BUTTON_DPAD_LEFT || button == SDL_CONTROLLER_BUTTON_DPAD_RIGHT) {
            const int level = (int)port_level + (button == SDL_CONTROLLER_BUTTON_DPAD_RIGHT ? 1 : -1);
            if (level >= DIFF_EASY && level <= DIFF_HARD) {
                port_level = (AiDiff)level;
                audio_sfx_play(SFX_TICK);
            }
        } else if (button == SDL_CONTROLLER_BUTTON_DPAD_UP || button == SDL_CONTROLLER_BUTTON_DPAD_DOWN) {
            const int n = match_length + (button == SDL_CONTROLLER_BUTTON_DPAD_UP ? 2 : -2);
            if (n >= 1 && n <= MATCH_LONGEST) {
                match_length = n;
                audio_sfx_play(SFX_TICK);
            }
        } else if (button == SDL_CONTROLLER_BUTTON_Y) {
            to_rules(head, false);
        } else if (start && !rule_shown[rule()]) {
            to_rules(head, true);
        } else if (start) {
            to_match();
        } else if (circle) {
            to_title();
        }
        break;
    case RULES:
        if (rules_then_play && (cross || start))
            to_match();
        else if (cross || start || circle)
            to_who();
        break;
    case PLAY:
        if (start)
            set_pause(!round_paused());
        else if (!round_paused() && cross)
            round_press(head);
        else if (round_paused() && square)
            turn_music();
        else if (round_paused() && button == SDL_CONTROLLER_BUTTON_BACK) {
            ending = !sure;
            if (sure)
                to_who();
        }
        break;
    case RESULT:
        if (!buttons())
            break;
        if (match_last() && (start || (cross && !match_end()))) {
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
    for (int i = 0; i < PLAYER_MAX; i++) {
        if (person(i)) {
            SDL_GameController *pad = pads[player_pads[i]];
            if (!SDL_GameControllerGetAttached(pad)) {
                gone[i] = player_pads[i];
                player_pads[i] = -1;
                if (screen == PLAY && !round_paused())
                    set_pause(true);
                if (screen == PLAY || screen == RESULT)
                    out |= 1u << i;
            } else {
                const int y = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY);
                const bool up = SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_UP) || y < -16000;
                const bool down = SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_DPAD_DOWN) || y > 16000;
                round_hold(i, up ? STATE_UP : down ? STATE_DOWN : STATE_MID);
            }
        }
        round_human[i] = person(i);
    }
}

/* ---- the program ----------------------------------------------------------------- */

static void step_round(void)
{
    SDL_LockAudioDevice(device);
    const uint32_t at = music.at;
    int steps = round_clock(device ? &music.at : NULL);
    music.cut |= music.at != at;
    SDL_UnlockAudioDevice(device);
    for (; steps > 0; steps--)
        if (!round_step()) {
            to_result();
            return;
        }
}

static void step_result(void)
{
    after++;
    for (int i = 0; i < PLAYER_MAX; i++) {
        const bool wins = totals() ? match_wins(i) : score_is_winner((PlyNum)i);
        const hydraharmonics_animations_t a = after < NAMES_AT ? HYDRA_ANIMATION_STUN_LOOP
                                              : wins           ? HYDRA_ANIMATION_GRIN
                                                               : HYDRA_ANIMATION_LOSER;
        if (hydras[i].animation != a)
            hydra_animate((PlyNum)i, a);
    }
    if (after == NAMES_AT || (after == TOTALS_AT + 1 && match_round > 1 && match_last()))
        audio_sfx_play(SFX_WIN);
    if (after == MENU_TUNE_AT + (match_end() ? TOTALS_AT - NAMES_AT : 0))
        play_tune(T_MENU);
    hydra_step();
    hydra_adjust_hats();
}

/* Everything up to the first picture. */
static void open_game(void)
{
    if (romfsMountSelf("romfs"))
        fail("no files:", "romfs");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER))
        fail("no SDL:", SDL_GetError());
    SDL_Window *window = SDL_CreateWindow("Hydra Harmonics", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, 1280, 720, 0);
    ren = window ? SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : NULL;
    if (!ren)
        fail("no window:", SDL_GetError());
    n64_renderer = ren;

    frame = texture(SDL_TEXTUREACCESS_TARGET, W, H, SDL_BLENDMODE_NONE);
    closed = texture(SDL_TEXTUREACCESS_TARGET, W, H, SDL_BLENDMODE_NONE);
    notes_init();
    hydra_init();
    ui_init();
    effects_init();
    marks = sprite_load("rom:/hydraharmonics/marks.ci4.sprite");
    signs = texture(SDL_TEXTUREACCESS_TARGET, SIGN_W * PLAYER_MAX, SIGN_H, SDL_BLENDMODE_NONE);
    drape = sprite_load("rom:/hydraharmonics/curtain.ci4.sprite");
    make_font(0);
    make_font(1);
    for (int i = 0; i < BOARDS; i++)
        make_board(i);
    SDL_SetRenderTarget(ren, closed);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    draw_curtain(-(H - CURTAIN_LOW));   /* to the lower edge */
    music.quiet = kept_quiet();
    open_sound();
    play_tune(T_MENU);
    to_title();
}

/* The buttons, one step of the game, and its picture. False when the player leaves. tests/host/hydra_match calls it too. */
static bool show_picture(void)
{
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT)
            return false;
        if (e.type == SDL_CONTROLLERDEVICEADDED && e.cdevice.which < PADS)
            pads[e.cdevice.which] = SDL_GameControllerOpen(e.cdevice.which);
        else if (e.type == SDL_CONTROLLERBUTTONDOWN && screen == TITLE && e.cbutton.button == SDL_CONTROLLER_BUTTON_BACK)
            return false;
        else if (e.type == SDL_CONTROLLERBUTTONDOWN)
            press(e.cbutton.which, e.cbutton.button);
    }
    look_at_pads();
    if (screen == PLAY && !round_paused())
        step_round();
    else if (screen == RESULT)
        step_result();
    else if (screen == TITLE) {
        hydra_step();
        if (pictures & 1) {
            hydra_shell_bounce();
            ui_animate();
        }
    }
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
    if (device)
        SDL_CloseAudioDevice(device);
    SDL_Quit();
    return 0;
}
