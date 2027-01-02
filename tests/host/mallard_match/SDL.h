/* The part of SDL2 that Mallard uses, for tests/host/mallard_match (ticket 063). sdl.c has it; the names and numbers are SDL's. Both files
 * are hydra_match's, with the stick's other axis and a second speed of the screen. */
#ifndef MALLARD_MATCH_SDL_H
#define MALLARD_MATCH_SDL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef uint8_t Uint8;
typedef struct SDL_Texture SDL_Texture;
typedef struct SDL_Renderer SDL_Renderer;
typedef struct SDL_Window SDL_Window;
typedef struct SDL_GameController SDL_GameController;
typedef uint32_t SDL_AudioDeviceID;
typedef struct { int x, y, w, h; } SDL_Rect;
typedef struct { int x, y; } SDL_Point;
typedef enum { SDL_BLENDMODE_NONE, SDL_BLENDMODE_BLEND } SDL_BlendMode;
typedef struct {
    int freq;
    uint16_t format;
    Uint8 channels;
    uint16_t samples;
    void (*callback)(void *user, Uint8 *stream, int len);
} SDL_AudioSpec;

enum {
    SDL_INIT_AUDIO = 0x10, SDL_INIT_VIDEO = 0x20, SDL_INIT_GAMECONTROLLER = 0x2000,
    SDL_WINDOWPOS_UNDEFINED = 0x1fff0000, SDL_RENDERER_ACCELERATED = 2, SDL_RENDERER_PRESENTVSYNC = 4,
    SDL_PIXELFORMAT_RGBA32 = 376840196, SDL_TEXTUREACCESS_STATIC = 0, SDL_TEXTUREACCESS_TARGET = 2, SDL_FLIP_NONE = 0,
    AUDIO_S16LSB = 0x8010, SDL_QUIT = 0x100, SDL_CONTROLLERBUTTONDOWN = 0x651, SDL_CONTROLLERDEVICEADDED = 0x653,
    SDL_CONTROLLER_AXIS_LEFTX = 0, SDL_CONTROLLER_AXIS_LEFTY = 1
};
enum {
    SDL_CONTROLLER_BUTTON_A, SDL_CONTROLLER_BUTTON_B, SDL_CONTROLLER_BUTTON_X, SDL_CONTROLLER_BUTTON_Y, SDL_CONTROLLER_BUTTON_BACK,
    SDL_CONTROLLER_BUTTON_START = 6, SDL_CONTROLLER_BUTTON_DPAD_UP = 11, SDL_CONTROLLER_BUTTON_DPAD_DOWN,
    SDL_CONTROLLER_BUTTON_DPAD_LEFT, SDL_CONTROLLER_BUTTON_DPAD_RIGHT, SDL_CONTROLLER_BUTTON_MAX
};
typedef struct {
    int type;
    struct { int which; } cdevice;
    struct { int which, button; } cbutton;
} SDL_Event;

int SDL_Init(uint32_t flags);
void SDL_Quit(void);
const char *SDL_GetError(void);
SDL_Window *SDL_CreateWindow(const char *title, int x, int y, int w, int h, uint32_t flags);
SDL_Renderer *SDL_CreateRenderer(SDL_Window *window, int index, uint32_t flags);
SDL_Texture *SDL_CreateTexture(SDL_Renderer *ren, uint32_t format, int access, int w, int h);
void SDL_DestroyTexture(SDL_Texture *t);
int SDL_UpdateTexture(SDL_Texture *t, const SDL_Rect *r, const void *pixels, int pitch);
int SDL_SetTextureBlendMode(SDL_Texture *t, SDL_BlendMode mode);
int SDL_SetTextureColorMod(SDL_Texture *t, Uint8 r, Uint8 g, Uint8 b);
int SDL_SetRenderTarget(SDL_Renderer *ren, SDL_Texture *t);
int SDL_SetRenderDrawColor(SDL_Renderer *ren, Uint8 r, Uint8 g, Uint8 b, Uint8 a);
int SDL_SetRenderDrawBlendMode(SDL_Renderer *ren, SDL_BlendMode mode);
int SDL_RenderClear(SDL_Renderer *ren);
int SDL_RenderFillRect(SDL_Renderer *ren, const SDL_Rect *r);
int SDL_RenderCopy(SDL_Renderer *ren, SDL_Texture *t, const SDL_Rect *from, const SDL_Rect *to);
int SDL_RenderCopyEx(SDL_Renderer *ren, SDL_Texture *t, const SDL_Rect *from, const SDL_Rect *to, double angle, const SDL_Point *centre,
                     int flip);
void SDL_RenderPresent(SDL_Renderer *ren);
void *SDL_LoadFile(const char *path, size_t *size);
void SDL_free(void *p);
SDL_AudioDeviceID SDL_OpenAudioDevice(const char *name, int capture, const SDL_AudioSpec *want, SDL_AudioSpec *have, int changes);
void SDL_PauseAudioDevice(SDL_AudioDeviceID id, int on);
void SDL_LockAudioDevice(SDL_AudioDeviceID id);
void SDL_UnlockAudioDevice(SDL_AudioDeviceID id);
void SDL_CloseAudioDevice(SDL_AudioDeviceID id);
int SDL_PollEvent(SDL_Event *e);
SDL_GameController *SDL_GameControllerOpen(int index);
bool SDL_GameControllerGetAttached(SDL_GameController *pad);
Uint8 SDL_GameControllerGetButton(SDL_GameController *pad, int button);
int16_t SDL_GameControllerGetAxis(SDL_GameController *pad, int axis);

/* ---- for the test */

#define TEST_PADS 8
typedef struct {
    bool in;
    uint32_t buttons;           /* a bit for each */
    int16_t x, y;               /* the left stick */
} TestPad;
extern TestPad test_pads[TEST_PADS];
extern bool test_slow;          /* 59.94 pictures a second, as a PS3 may have, and not 60 */
extern bool test_no_sound;      /* there is no device */
extern bool test_dead_sound;    /* the device takes no samples */
extern const SDL_Texture *test_skip;    /* what is drawn into this one is left out */
extern int test_wrong;          /* copies from outside of a picture */
const uint8_t *test_pixels(const SDL_Texture *t);       /* RGBA */

#endif
