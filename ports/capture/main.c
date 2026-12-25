/* Capture the Flag's SDL2 part for the PS3 (ticket 053; docs/capture.md), written for this project: files, pictures,
 * pads and sounds around upstream's rules (core/) and scene (platform/common/), in place of upstream's SDL3 and N64
 * programs. It is built for the Switch with SDL2 and translated, as Starfall is.
 *
 * The scene's coordinates are upstream's 640x240, where a pixel shows half as wide as tall. This draws them into one
 * texture of 320x240, which each frame copies 3 times larger to the middle of the 1280x720 window: that plain copy is
 * what the PS3's RSX scales (042). The sheets have that half width already (tools/build_sprites.py). */
#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "audio.h"
#include "cpu.h"
#include "game.h"
#include "scene.h"

/* libnx's: opens the program's files as romfs:/ (its header has names that the game uses too). */
uint32_t romfsMountSelf(const char *name);

#define XD 2                    /* the scene's px in a texel, across */
#define W (VIEW_W / XD)
#define DIM 0x000000a8u         /* scene.c's dark, over the whole picture */
#define DIM_LEFT 87             /* what it leaves of a color, of 255 */
#define PADS 8                  /* what SDL has on a Switch, plugged in or not */

static SDL_Renderer *ren;

static void fail(const char *what, const char *name)
{
    printf("capture: %s %s\n", what, name);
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

/* ---- sheets ---------------------------------------------------------------- */

typedef struct {
    SDL_Texture *t[4];          /* as it is, and mirrored: by FLIP_X | FLIP_Y */
    int w, h;
} Sheet;

static Sheet sheets[SPR_COUNT];
static bool dimmed;             /* colors are drawn dark, instead of a fill over the whole picture at the end */

static bool mirrored(int spr)
{
    return spr == SPR_P1 || spr == SPR_P2 || spr == SPR_P3 || spr == SPR_P4 || spr == SPR_FLAG || spr == SPR_SLASH ||
           spr == SPR_FONT || spr == SPR_TILES;
}

static SDL_Texture *texture(int access, int w, int h, SDL_BlendMode blend)
{
    SDL_Texture *t = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, access, w, h);
    if (!t)
        fail("no texture:", SDL_GetError());
    SDL_SetTextureBlendMode(t, blend);
    return t;
}

static void load_sheet(int spr, int backdrop, int tileset)
{
    char name[32];
    size_t size;
    scene_sheet_name(spr, backdrop, tileset, name, sizeof name);
    uint8_t *d = read_file("sheets", name, ".rgba", &size);
    int w = size < 8 ? 0 : d[4] << 8 | d[5], h = size < 8 ? 0 : d[6] << 8 | d[7];
    if (!w || !h || memcmp(d, "RGBA", 4) || size != 8 + (size_t)w * h * 4)
        fail("not a sheet:", name);
    const uint32_t *in = (const uint32_t *)(d + 8);     /* only moved, never read as numbers */
    uint32_t *out = malloc((size_t)w * h * 4);
    if (!out)
        fail("no memory for", name);
    Sheet *s = &sheets[spr];
    s->w = w;
    s->h = h;
    for (int f = 0; f < (mirrored(spr) ? 4 : 1); f++) {
        for (int y = 0; y < h; y++) {
            const uint32_t *row = in + (size_t)(f & FLIP_Y ? h - 1 - y : y) * w;
            for (int x = 0; x < w; x++)
                out[(size_t)y * w + x] = row[f & FLIP_X ? w - 1 - x : x];
        }
        if (s->t[f])
            SDL_DestroyTexture(s->t[f]);
        s->t[f] = texture(SDL_TEXTUREACCESS_STATIC, w, h, spr == SPR_SKY ? SDL_BLENDMODE_NONE : SDL_BLENDMODE_BLEND);
        SDL_UpdateTexture(s->t[f], nullptr, out, w * 4);
    }
    free(out);
    SDL_free(d);
}

/* ---- the scene's drawing calls ----------------------------------------------- */

static int texel(int x)         /* rounds down, also left of the picture */
{
    return x >= 0 ? x / XD : -((XD - 1 - x) / XD);
}

static void draw_tint(void *ctx, int spr, int sx, int sy, int w, int h, int x, int y, int flip, uint32_t rgb)
{
    (void)ctx;
    const Sheet *s = &sheets[spr];
    SDL_Texture *t = s->t[flip];
    SDL_Rect src = {sx / XD, sy, w / XD, h}, dst = {texel(x), y, w / XD, h};
    if (flip & FLIP_X)
        src.x = s->w - src.x - src.w;
    if (flip & FLIP_Y)
        src.y = s->h - sy - h;
    unsigned m = dimmed ? DIM_LEFT : 255;
    SDL_SetTextureColorMod(t, (Uint8)((rgb >> 16 & 255) * m / 255), (Uint8)((rgb >> 8 & 255) * m / 255),
                           (Uint8)((rgb & 255) * m / 255));
    SDL_RenderCopy(ren, t, &src, &dst);
}

static void draw_blit(void *ctx, int spr, int sx, int sy, int w, int h, int x, int y, int flip)
{
    draw_tint(ctx, spr, sx, sy, w, h, x, y, flip, 0xffffff);
}

static void draw_fill(void *ctx, int x, int y, int w, int h, uint32_t c)
{
    (void)ctx;
    if (dimmed && c == DIM && w == VIEW_W && h == VIEW_H) {
        dimmed = false;         /* all below is dark already; what comes now is on top of it */
        return;
    }
    SDL_Rect r = {texel(x), y, texel(x + w + XD - 1) - texel(x), h};
    unsigned m = dimmed ? DIM_LEFT : 255;
    SDL_SetRenderDrawBlendMode(ren, (c & 255) == 255 ? SDL_BLENDMODE_NONE : SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColor(ren, (Uint8)((c >> 24) * m / 255), (Uint8)((c >> 16 & 255) * m / 255),
                           (Uint8)((c >> 8 & 255) * m / 255), (Uint8)c);
    SDL_RenderFillRect(ren, &r);
}

static const DrawApi api = {draw_blit, draw_tint, draw_fill, nullptr, nullptr};

/* ---- the picture --------------------------------------------------------------- */

/* What stands still is drawn once a stage, into layer. The sky under it moves every 4 frames. A canvas has both; while
 * one shows, the other is made for the sky's next step, a quarter of its rows in each frame. */
typedef struct {
    SDL_Texture *t;
    int step, rows;             /* the sky's step, and how many rows are done */
    bool dark;
} Canvas;

static SDL_Texture *frame, *layer;
static Canvas canvas[2];
static int shown;

static void canvas_start(Canvas *c, int step, bool dark)
{
    c->step = step;
    c->dark = dark;
    c->rows = 0;
}

static void canvas_draw(Canvas *c, const Game *g, int rows)
{
    if (c->rows >= rows)
        return;
    SDL_Rect r = {0, c->rows, W, rows - c->rows};
    SDL_SetRenderTarget(ren, c->t);
    scene_draw_sky_rows(g, &api, c->step, c->rows, rows);
    SDL_RenderCopy(ren, layer, &r, &r);
    if (c->dark)
        draw_fill(nullptr, 0, c->rows, VIEW_W, r.h, DIM);
    c->rows = rows;
}

/* When the game stops, a bright canvas of the same step makes the dark one: that costs less than a whole new one. */
static bool canvas_dim(int step)
{
    for (int i = 0; i < 2; i++)
        if (canvas[i].step == step && !canvas[i].dark && canvas[i].rows == VIEW_H) {
            shown = !i;
            canvas_start(&canvas[shown], step, true);
            SDL_SetRenderTarget(ren, canvas[shown].t);
            SDL_RenderCopy(ren, canvas[i].t, nullptr, nullptr);
            draw_fill(nullptr, 0, 0, VIEW_W, VIEW_H, DIM);
            canvas[shown].rows = VIEW_H;
            return true;
        }
    return false;
}

static void draw_canvas(const Game *g, bool dark)
{
    int step = scene_sky_step(g);
    bool whole = false;         /* a whole canvas is enough work for one picture */
    if (dark && !canvas[shown].dark && canvas_dim(step)) {
        whole = true;
    } else if (canvas[shown].step != step || canvas[shown].dark != dark) {
        shown = !shown;
        if (canvas[shown].step != step || canvas[shown].dark != dark)
            canvas_start(&canvas[shown], step, dark);
        whole = canvas[shown].rows == 0;
        canvas_draw(&canvas[shown], g, VIEW_H);
    }
    if (g->paused)
        return;                 /* the sky stands still, and the other canvas may serve when the game goes on */
    Canvas *next = &canvas[!shown];
    if (next->step != step + 1 || next->dark != dark)
        canvas_start(next, step + 1, dark);
    if (!whole)
        canvas_draw(next, g, (int)(g->anim % 4 + 1) * (VIEW_H / 4));
}

/* The stage's own sheets, and its layer, when the stage changed. */
static void draw_stage(const Game *g)
{
    static const char *drawn;
    static int backdrop = -1, tileset = -1;
    if (drawn == g->lv.name)
        return;
    drawn = g->lv.name;
    if (backdrop != g->backdrop) {
        backdrop = g->backdrop;
        load_sheet(SPR_SKY, backdrop, 0);
        load_sheet(SPR_SCENERY, backdrop, 0);
    }
    if (tileset != scene_tileset(&g->lv)) {
        tileset = scene_tileset(&g->lv);
        load_sheet(SPR_TILES, 0, tileset);
    }
    SDL_SetRenderTarget(ren, layer);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 0);
    SDL_RenderClear(ren);
    scene_draw_background(g, &api);
    canvas[0].step = canvas[1].step = -1;
}

static void draw(const Game *g)
{
    static const SDL_Rect box = {160, 0, W * 3, VIEW_H * 3};
    bool dark = g->title || g->paused || g->winner;     /* the screens on which the scene is dimmed */
    draw_stage(g);
    draw_canvas(g, dark);
    SDL_SetRenderTarget(ren, frame);
    SDL_RenderCopy(ren, canvas[shown].t, nullptr, nullptr);
    dimmed = dark;
    scene_draw(g, &api, false);
    dimmed = false;
    SDL_SetRenderTarget(ren, nullptr);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    SDL_RenderCopy(ren, frame, nullptr, &box);
    SDL_RenderPresent(ren);
}

/* ---- sound ------------------------------------------------------------------- */

#define RATE 22050              /* tools/make_audio.py's */
#define SAMPLES 512

static struct {
    int16_t *data;
    uint32_t count, at;         /* samples, and the next one to play; at count it is silent */
} sfx[SFX_COUNT];

static void audio(void *user, Uint8 *stream, int len)
{
    (void)user;
    int16_t *out = (int16_t *)stream;
    int n = len / 2;
    for (int i = 0; i < n; i++) {
        int32_t v = 0;
        for (int s = 0; s < SFX_COUNT; s++)
            if (sfx[s].at < sfx[s].count)
                v += sfx[s].data[sfx[s].at++];
        v = v * 5 / 8;          /* about upstream's volume, 0.6 */
        out[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
    }
}

static SDL_AudioDeviceID open_sound(void)
{
    for (int i = 0; i < SFX_COUNT; i++) {
        char path[64];
        SDL_AudioSpec spec;
        Uint8 *data;
        Uint32 len;
        snprintf(path, sizeof path, "romfs:/audio/%s.wav", audio_sfx_names[i]);
        if (!SDL_LoadWAV(path, &spec, &data, &len))
            fail("cannot read", path);
        if (spec.freq != RATE || spec.format != AUDIO_S16LSB || spec.channels != 1)
            fail("not 22,050 Hz, 16 bits, mono:", path);
        sfx[i].data = (int16_t *)data;
        sfx[i].count = sfx[i].at = len / 2;
    }
    SDL_AudioSpec want = {.freq = RATE, .format = AUDIO_S16LSB, .channels = 1, .samples = SAMPLES, .callback = audio};
    SDL_AudioDeviceID dev = SDL_OpenAudioDevice(nullptr, 0, &want, nullptr, 0);
    if (dev)                    /* without a device the game plays on, silent */
        SDL_PauseAudioDevice(dev, 0);
    return dev;
}

static void play_sounds(SDL_AudioDeviceID dev, uint32_t bits)
{
    if (!dev || !bits)
        return;
    SDL_LockAudioDevice(dev);
    for (int i = 0; i < SFX_COUNT; i++)
        if (bits & SFX_BIT(i))
            sfx[i].at = 0;
    SDL_UnlockAudioDevice(dev);
}

/* ---- pads ---------------------------------------------------------------------- */

/* Place i is player i + 1. A pad gets a place with its first press; the computer plays every other one. */
static SDL_GameController *pads[PADS];
static struct {
    int pad;                    /* or -1 */
    bool out;                   /* that pad was pulled out in this match: the computer plays, and a press takes it back */
    uint16_t circle;            /* what Circle means, for as long as it is held */
    bool hush;                  /* the press that took the place does nothing else: wait until all is let go */
} places[MAX_PLAYERS];

static bool has_pad(int i)
{
    return places[i].pad >= 0 && !places[i].out;
}

static void take(const Game *g, int i, int pad)
{
    places[i].pad = pad;
    places[i].out = false;
    places[i].hush = g->title == TITLE_SETUP || g->paused || g->winner;
}

/* A button of a pad went down. */
static void press(Game *g, int pad, int button)
{
    int free = -1;
    if (button == SDL_CONTROLLER_BUTTON_BACK ||
        (g->title == TITLE_SCREEN && button != SDL_CONTROLLER_BUTTON_START && button != SDL_CONTROLLER_BUTTON_A))
        return;
    for (int i = 0; i < MAX_PLAYERS; i++)
        if (places[i].pad == pad) {
            if (places[i].out)
                take(g, i, pad);
            return;
        }
    /* A place whose pad is out comes first: a player goes on with another pad. */
    for (int i = MAX_PLAYERS - 1; i >= 0; i--)
        if ((g->title || i < g->player_count) && !has_pad(i) &&
            (free < 0 || places[i].out || !places[free].out))
            free = i;
    if (free < 0)
        return;
    take(g, free, pad);
    if (free >= g->player_count)
        game_set_players(g, free + 1);
}

/* Pads that were pulled out. Returns whether the game must pause for one. */
static bool check_pads(const Game *g)
{
    bool pause = false;
    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (g->title && places[i].out)
            places[i].pad = -1, places[i].out = false;
        if (!has_pad(i) || SDL_GameControllerGetAttached(pads[places[i].pad]))
            continue;
        if (g->title) {
            places[i].pad = -1;
        } else {
            places[i].out = true;
            pause |= !g->paused && !g->winner;
        }
    }
    return pause;
}

/* In the match menu: every pad has a place that plays. */
static void fit_places(Game *g)
{
    for (int i = g->player_count; i < MAX_PLAYERS; i++) {
        int free = 0;
        if (places[i].pad < 0)
            continue;
        while (free < g->player_count && places[free].pad >= 0)
            free++;
        if (free < g->player_count) {
            places[free] = places[i];
            places[i].pad = -1;
        } else {
            game_set_players(g, i + 1);
        }
    }
}

/* TEAMS: places 2 and 3 change, so two people are against each other or together. */
static void swap_places(Game *g)
{
    typeof(places[0]) p = places[1];
    places[1] = places[2];
    places[2] = p;
    if (places[2].pad >= 0 && g->player_count < 3)
        game_set_players(g, 3);
}

static InputState read_pad(const Game *g, int i)
{
    static const struct {
        uint8_t button;
        uint16_t bit;
    } map[] = {
        {SDL_CONTROLLER_BUTTON_DPAD_LEFT, BTN_LEFT}, {SDL_CONTROLLER_BUTTON_DPAD_RIGHT, BTN_RIGHT},
        {SDL_CONTROLLER_BUTTON_DPAD_UP, BTN_UP},     {SDL_CONTROLLER_BUTTON_DPAD_DOWN, BTN_DOWN},
        {SDL_CONTROLLER_BUTTON_A, BTN_JUMP},         {SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, BTN_DASH},
        {SDL_CONTROLLER_BUTTON_START, BTN_START},
    };
    SDL_GameController *pad = pads[places[i].pad];
    InputState in = {BTN_CONNECTED, 0, 0};
    bool menu = g->title || g->paused;
    for (unsigned k = 0; k < sizeof map / sizeof map[0]; k++)
        if (SDL_GameControllerGetButton(pad, map[k].button))
            in.buttons |= map[k].bit;
    if (!menu && SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_X))
        in.buttons |= BTN_ATTACK;
    /* Circle dashes; in a menu it goes back, which the rules know as START in the pause menu and as attack elsewhere.
     * It keeps the meaning that it went down with: held, it goes back once, and a dash does not end another's pause. */
    if (!SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_B))
        places[i].circle = 0;
    else if (!places[i].circle)
        places[i].circle = !menu ? BTN_DASH : g->paused == PAUSE_MENU ? BTN_START : BTN_ATTACK;
    in.buttons |= places[i].circle;
    int x = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX) / 360;
    int y = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY) / 360;
    x = x > -8 && x < 8 ? 0 : x > STICK_FULL ? STICK_FULL : x < -STICK_FULL ? -STICK_FULL : x;
    if (x && !(in.buttons & (BTN_LEFT | BTN_RIGHT))) {
        in.stick_x = (int8_t)x;
        in.buttons |= x < 0 ? BTN_LEFT : BTN_RIGHT;
    }
    if (y > STICK_FULL / 2)
        in.buttons |= BTN_DOWN;
    if (y < -STICK_FULL / 2)
        in.buttons |= BTN_UP;
    if (in.buttons == BTN_CONNECTED)
        places[i].hush = false;
    return places[i].hush ? (InputState){BTN_CONNECTED, 0, 0} : in;
}

/* One step of the rules, with every player's input. */
static void tick(Game *g, bool pause)
{
    InputState in[MAX_PLAYERS] = {0};
    uint8_t computer = 0;
    g->humans = g->gone = 0;
    for (int i = 0; i < MAX_PLAYERS; i++) {
        if (has_pad(i)) {
            g->humans |= (uint8_t)(1u << i);
            in[i] = read_pad(g, i);
        } else if (i < g->player_count) {
            computer |= (uint8_t)(1u << i);
            g->gone |= (uint8_t)(places[i].out << i);
        }
    }
    cpu_play(g, computer, in);
    if (pause) {                /* as if START went down */
        in[0].buttons |= BTN_START;
        g->prev_buttons[0] &= (uint16_t)~BTN_START;
    }
    game_tick(g, in);
}

/* ---- stages ------------------------------------------------------------------- */

#define STAGES 16

static char stages[STAGES][32];
static int stage_count;
static Level level;             /* its cells are in level_data, which stays loaded */

static void read_stages(void)
{
    size_t size, start = 0;
    char *list = (char *)read_file("levels", "levels.txt", "", &size);
    for (size_t i = 0; i < size && stage_count < STAGES; i++)
        if (list[i] == '\n') {
            snprintf(stages[stage_count++], sizeof stages[0], "%.*s", (int)(i - start), list + start);
            start = i + 1;
        }
    SDL_free(list);
    if (!stage_count)
        fail("no stage in", "levels.txt");
}

/* Loads the level, and the computer players' routes for it: making them here would take a PS3 seconds. */
static void load_stage(int n, const PlayerTuning *tuning)
{
    static uint8_t *level_data;
    size_t size, dot = 0;
    char name[32];
    uint8_t *data = read_file("levels", stages[n], "", &size);
    if (level_load(&level, data, (uint32_t)size))
        fail("not a level:", stages[n]);
    SDL_free(level_data);
    level_data = data;
    level.name = stages[n];
    while (stages[n][dot] && stages[n][dot] != '.')
        dot++;
    snprintf(name, sizeof name, "%.*s", (int)dot, stages[n]);
    data = read_file("levels", name, ".nav", &size);
    if (!cpu_set_level(&level, tuning, data, (uint32_t)size))
        fail("the routes do not fit the level", stages[n]);
    SDL_free(data);
}

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;
    static Game g;
    PlayerTuning tuning;
    if (romfsMountSelf("romfs"))
        fail("no files:", "romfs");
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER))
        fail("no SDL:", SDL_GetError());
    SDL_Window *window = SDL_CreateWindow("Capture the Flag", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED, 1280, 720, 0);
    ren = window ? SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : nullptr;
    if (!ren)
        fail("no window:", SDL_GetError());

    for (int i = 0; i < SPR_COUNT; i++)
        if (i != SPR_SKY && i != SPR_SCENERY && i != SPR_TILES)
            load_sheet(i, 0, 0);
    frame = texture(SDL_TEXTUREACCESS_TARGET, W, VIEW_H, SDL_BLENDMODE_NONE);
    layer = texture(SDL_TEXTUREACCESS_TARGET, W, VIEW_H, SDL_BLENDMODE_BLEND);
    for (int i = 0; i < 2; i++)
        canvas[i].t = texture(SDL_TEXTUREACCESS_TARGET, W, VIEW_H, SDL_BLENDMODE_NONE);
    SDL_AudioDeviceID dev = open_sound();

    for (int i = 0; i < MAX_PLAYERS; i++)
        places[i].pad = -1;
    tuning_defaults(&tuning);
    read_stages();
    load_stage(0, &tuning);
    game_init(&g, &level, &tuning, ABIL_ALL);
    g.stage_count = (uint8_t)stage_count;
    game_title(&g);

    for (bool running = true; running;) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT)
                running = false;
            else if (e.type == SDL_CONTROLLERDEVICEADDED && e.cdevice.which < PADS)
                pads[e.cdevice.which] = SDL_GameControllerOpen(e.cdevice.which);
            else if (e.type == SDL_CONTROLLERBUTTONDOWN && g.title == TITLE_SCREEN &&
                     e.cbutton.button == SDL_CONTROLLER_BUTTON_BACK)
                running = false;
            else if (e.type == SDL_CONTROLLERBUTTONDOWN)
                press(&g, e.cbutton.which, e.cbutton.button);
        }
        if (!running)
            break;
        tick(&g, check_pads(&g));
        if (g.swap)
            swap_places(&g);
        if (g.title == TITLE_SETUP)
            fit_places(&g);
        if (level.name != stages[g.stage]) {
            uint8_t humans = g.humans;      /* game_set_level starts from an empty game */
            load_stage(g.stage, &tuning);
            game_set_level(&g, &level);
            g.humans = humans;
        }
        play_sounds(dev, g.sfx);
        draw(&g);
    }
    if (dev)
        SDL_CloseAudioDevice(dev);
    SDL_Quit();
    return 0;
}
