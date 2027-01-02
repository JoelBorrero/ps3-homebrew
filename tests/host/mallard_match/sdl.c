/* See SDL.h. The drawing has the rules of SDL's software renderer. The sound device is hydra_rules' one: 48,000 Hz, 3,584 frames that are
 * filled up at each picture, 60 pictures a second, or 59.94. */
#include "SDL.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "files.h"

struct SDL_Texture {
    int w, h;
    bool blend;
    uint8_t mod[3], *pixels;
};
struct SDL_GameController { int index; };

TestPad test_pads[TEST_PADS];
bool test_slow, test_no_sound, test_dead_sound;
const SDL_Texture *test_skip;
int test_wrong;

static SDL_Texture *target;
static uint8_t colour[4];
static bool new_picture = true;

uint32_t romfsMountSelf(const char *name);
uint32_t romfsMountSelf(const char *name)
{
    (void)name;
    return 0;
}

int SDL_Init(uint32_t flags)
{
    (void)flags;
    return 0;
}

void SDL_Quit(void)
{
}

const char *SDL_GetError(void)
{
    return "no reason";
}

/* Nobody looks into these two. */
SDL_Window *SDL_CreateWindow(const char *title, int x, int y, int w, int h, uint32_t flags)
{
    (void)title, (void)x, (void)y, (void)w, (void)h, (void)flags;
    return (SDL_Window *)&target;
}

SDL_Renderer *SDL_CreateRenderer(SDL_Window *window, int index, uint32_t flags)
{
    (void)index, (void)flags;
    return (SDL_Renderer *)window;
}

/* ---- pictures */

SDL_Texture *SDL_CreateTexture(SDL_Renderer *ren, uint32_t format, int access, int w, int h)
{
    (void)ren, (void)format, (void)access;
    SDL_Texture *t = calloc(1, sizeof *t);
    *t = (SDL_Texture){.w = w, .h = h, .mod = {255, 255, 255}, .pixels = calloc((size_t)(w * h), 4)};
    return t;
}

void SDL_DestroyTexture(SDL_Texture *t)
{
    free(t->pixels);
    free(t);
}

int SDL_UpdateTexture(SDL_Texture *t, const SDL_Rect *r, const void *pixels, int pitch)
{
    (void)r;
    memcpy(t->pixels, pixels, (size_t)(pitch * t->h));
    return 0;
}

int SDL_SetTextureBlendMode(SDL_Texture *t, SDL_BlendMode mode)
{
    t->blend = mode == SDL_BLENDMODE_BLEND;
    return 0;
}

int SDL_SetTextureColorMod(SDL_Texture *t, Uint8 r, Uint8 g, Uint8 b)
{
    t->mod[0] = r, t->mod[1] = g, t->mod[2] = b;
    return 0;
}

int SDL_SetRenderTarget(SDL_Renderer *ren, SDL_Texture *t)
{
    (void)ren;
    target = t;
    return 0;
}

int SDL_SetRenderDrawColor(SDL_Renderer *ren, Uint8 r, Uint8 g, Uint8 b, Uint8 a)
{
    (void)ren;
    colour[0] = r, colour[1] = g, colour[2] = b, colour[3] = a;
    return 0;
}

int SDL_SetRenderDrawBlendMode(SDL_Renderer *ren, SDL_BlendMode mode)
{
    (void)ren, (void)mode;
    return 0;
}

static bool skipped(void)
{
    return !target || target == test_skip;
}

static bool inside(int x, int y)
{
    return x >= 0 && y >= 0 && x < target->w && y < target->h;
}

int SDL_RenderFillRect(SDL_Renderer *ren, const SDL_Rect *r)
{
    (void)ren;
    if (skipped())
        return 0;
    for (int y = r->y; y < r->y + r->h; y++)
        for (int x = r->x; x < r->x + r->w; x++)
            if (inside(x, y))
                memcpy(target->pixels + 4 * (y * target->w + x), colour, 4);
    return 0;
}

int SDL_RenderClear(SDL_Renderer *ren)
{
    return skipped() ? 0 : SDL_RenderFillRect(ren, &(SDL_Rect){0, 0, target->w, target->h});
}

/* Pixel u, v of t at x, y of the target. */
static void put(const SDL_Texture *t, int u, int v, int x, int y)
{
    const uint8_t *p = t->pixels + 4 * (v * t->w + u);
    uint8_t *o = target->pixels + 4 * (y * target->w + x);
    const int a = t->blend ? p[3] : 255;
    for (int k = 0; k < 3; k++)
        o[k] = (uint8_t)((p[k] * t->mod[k] / 255 * a + o[k] * (255 - a) + 127) / 255);
    o[3] = 255;
}

static bool holds(const SDL_Texture *t, const SDL_Rect *r)
{
    const bool ok = r->x >= 0 && r->y >= 0 && r->x + r->w <= t->w && r->y + r->h <= t->h;
    test_wrong += !ok;
    return ok;
}

int SDL_RenderCopy(SDL_Renderer *ren, SDL_Texture *t, const SDL_Rect *from, const SDL_Rect *to)
{
    (void)ren;
    if (skipped())
        return 0;
    const SDL_Rect f = from ? *from : (SDL_Rect){0, 0, t->w, t->h}, d = to ? *to : (SDL_Rect){0, 0, target->w, target->h};
    if (!holds(t, &f))
        return -1;
    for (int y = 0; y < d.h; y++)
        for (int x = 0; x < d.w; x++)
            if (inside(d.x + x, d.y + y))
                put(t, f.x + x * f.w / d.w, f.y + y * f.h / d.h, d.x + x, d.y + y);
    return 0;
}

int SDL_RenderCopyEx(SDL_Renderer *ren, SDL_Texture *t, const SDL_Rect *from, const SDL_Rect *to, double angle, const SDL_Point *centre,
                     int flip)
{
    (void)ren, (void)flip;
    if (skipped() || !holds(t, from))
        return 0;
    const double c = cos(angle * 3.14159265358979323846 / 180), s = sin(angle * 3.14159265358979323846 / 180);
    const int far = to->w + to->h;
    for (int y = to->y - far; y < to->y + to->h + far; y++)
        for (int x = to->x - far; x < to->x + to->w + far; x++) {
            const double dx = x + 0.5 - to->x - centre->x, dy = y + 0.5 - to->y - centre->y;
            const double u = c * dx + s * dy + centre->x, v = c * dy - s * dx + centre->y;
            if (inside(x, y) && u >= 0 && v >= 0 && u < to->w && v < to->h)
                put(t, from->x + (int)u * from->w / to->w, from->y + (int)v * from->h / to->h, x, y);
        }
    return 0;
}

const uint8_t *test_pixels(const SDL_Texture *t)
{
    return t->pixels;
}

/* ---- files */

void *SDL_LoadFile(const char *path, size_t *size)
{
    char name[512];
    snprintf(name, sizeof name, FILES "/romfs%s", strchr(path, '/'));
    FILE *f = fopen(name, "rb");
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    *size = (size_t)ftell(f);
    rewind(f);
    void *data = malloc(*size + 1);
    if (fread(data, 1, *size, f) != *size)
        *size = 0;
    fclose(f);
    return data;
}

void SDL_free(void *p)
{
    free(p);
}

/* ---- sound */

#define BLOCK 512

static SDL_AudioSpec spec;
static bool playing;
static uint64_t written, played, blocks;

SDL_AudioDeviceID SDL_OpenAudioDevice(const char *name, int capture, const SDL_AudioSpec *want, SDL_AudioSpec *have, int changes)
{
    (void)name, (void)capture, (void)have, (void)changes;
    spec = *want;
    return !test_no_sound;
}

void SDL_PauseAudioDevice(SDL_AudioDeviceID id, int on)
{
    (void)id;
    playing = !on;
}

void SDL_LockAudioDevice(SDL_AudioDeviceID id)
{
    (void)id;
}

void SDL_UnlockAudioDevice(SDL_AudioDeviceID id)
{
    (void)id;
}

void SDL_CloseAudioDevice(SDL_AudioDeviceID id)
{
    (void)id;
}

void SDL_RenderPresent(SDL_Renderer *ren)
{
    (void)ren;
    new_picture = true;
    if (!playing || test_dead_sound)
        return;
    static int tenths;              /* of a frame */
    tenths += test_slow ? 8008 : 8000;
    played += (uint64_t)(tenths / 10);
    tenths %= 10;
    if (written < played)
        written = played;
    if (written - played < 3584)
        written += (3584 - (written - played) + 255) / 256 * 256;
    for (; blocks * BLOCK * 48000 < written * (uint64_t)spec.freq; blocks++) {
        int16_t block[BLOCK];
        spec.callback(NULL, (Uint8 *)block, sizeof block);
    }
}

/* ---- controllers: what changed in test_pads since the last picture */

int SDL_PollEvent(SDL_Event *e)
{
    static TestPad was[TEST_PADS], now[TEST_PADS];
    static int at;
    if (new_picture) {
        memcpy(was, now, sizeof was);
        memcpy(now, test_pads, sizeof now);
        new_picture = false;
        at = 0;
    }
    for (; at < TEST_PADS * (SDL_CONTROLLER_BUTTON_MAX + 1); at++) {
        const int pad = at / (SDL_CONTROLLER_BUTTON_MAX + 1), button = at % (SDL_CONTROLLER_BUTTON_MAX + 1) - 1;
        if (!now[pad].in || (button < 0 ? was[pad].in : !(now[pad].buttons & ~was[pad].buttons & 1u << button)))
            continue;
        *e = (SDL_Event){.type = button < 0 ? SDL_CONTROLLERDEVICEADDED : SDL_CONTROLLERBUTTONDOWN};
        e->cdevice.which = e->cbutton.which = pad;
        e->cbutton.button = button;
        at++;
        return 1;
    }
    return 0;
}

SDL_GameController *SDL_GameControllerOpen(int index)
{
    static SDL_GameController pads[TEST_PADS];
    pads[index].index = index;
    return &pads[index];
}

bool SDL_GameControllerGetAttached(SDL_GameController *pad)
{
    return test_pads[pad->index].in;
}

Uint8 SDL_GameControllerGetButton(SDL_GameController *pad, int button)
{
    return test_pads[pad->index].buttons >> button & 1;
}

int16_t SDL_GameControllerGetAxis(SDL_GameController *pad, int axis)
{
    return axis == SDL_CONTROLLER_AXIS_LEFTX ? test_pads[pad->index].x : test_pads[pad->index].y;
}
