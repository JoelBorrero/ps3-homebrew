/* What Fjordrally's files need of SDL2 on the host, written for this project (ticket 062): the types and names that they use, and calls
 * that do nothing. Used by make-files.c and tests/host/fjordrally_rules, which give SDL_LoadFile, the pads, the ticks and the sound's
 * calls themselves. */
#ifndef FJORDRALLY_SDL_H
#define FJORDRALLY_SDL_H

#include <stddef.h>
#include <stdint.h>

#include "maths.h"

typedef uint8_t Uint8;
typedef uint32_t Uint32;
typedef uint64_t Uint64;
typedef uint32_t SDL_AudioDeviceID;
typedef struct host_pad SDL_GameController;
typedef struct SDL_Window SDL_Window;
typedef struct SDL_Renderer SDL_Renderer;
typedef struct SDL_Texture SDL_Texture;
typedef struct { int x, y, w, h; } SDL_Rect;
typedef struct { Uint32 type; } SDL_Event;
typedef struct {
  int freq;
  uint16_t format;
  uint8_t channels;
  uint16_t samples;
  void (*callback)(void *, Uint8 *, int);
} SDL_AudioSpec;

enum {
  SDL_CONTROLLER_BUTTON_A, SDL_CONTROLLER_BUTTON_B, SDL_CONTROLLER_BUTTON_X, SDL_CONTROLLER_BUTTON_Y, SDL_CONTROLLER_BUTTON_BACK,
  SDL_CONTROLLER_BUTTON_START = 6, SDL_CONTROLLER_BUTTON_LEFTSHOULDER = 9, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER,
  SDL_CONTROLLER_BUTTON_DPAD_UP, SDL_CONTROLLER_BUTTON_DPAD_DOWN, SDL_CONTROLLER_BUTTON_DPAD_LEFT, SDL_CONTROLLER_BUTTON_DPAD_RIGHT,
  SDL_CONTROLLER_AXIS_LEFTX = 0, SDL_CONTROLLER_AXIS_LEFTY, SDL_CONTROLLER_AXIS_TRIGGERLEFT = 4, SDL_CONTROLLER_AXIS_TRIGGERRIGHT,
  SDL_QUIT = 0x100, SDL_WINDOWPOS_UNDEFINED = 0, SDL_RENDERER_ACCELERATED = 2, SDL_RENDERER_PRESENTVSYNC = 4,
  SDL_PIXELFORMAT_ABGR8888 = 0x16762004, SDL_TEXTUREACCESS_STREAMING = 1,
  SDL_INIT_AUDIO = 0x10, SDL_INIT_VIDEO = 0x20, SDL_INIT_GAMECONTROLLER = 0x2000, AUDIO_S16SYS = 0x8010
};

void *SDL_LoadFile(const char *name, size_t *size); /* the program's */
#ifndef FJ_MAKE
int SDL_GameControllerGetAttached(SDL_GameController *pad);
int SDL_GameControllerGetButton(SDL_GameController *pad, int button);
int SDL_GameControllerGetAxis(SDL_GameController *pad, int axis);
SDL_GameController *SDL_GameControllerOpen(int index);
Uint32 SDL_GetTicks(void);
static inline int SDL_NumJoysticks(void) { return 8; }

static inline const char *SDL_GetError(void) { return ""; }
static inline SDL_AudioDeviceID SDL_OpenAudioDevice(const char *name, int capture, const SDL_AudioSpec *want, SDL_AudioSpec *have, int allowed)
{
  (void)name, (void)capture, (void)want, (void)have, (void)allowed;
  return 1;
}
static inline void SDL_PauseAudioDevice(SDL_AudioDeviceID id, int pause) { (void)id, (void)pause; }
static inline void SDL_LockAudioDevice(SDL_AudioDeviceID id) { (void)id; }
static inline void SDL_UnlockAudioDevice(SDL_AudioDeviceID id) { (void)id; }
static inline void SDL_CloseAudioDevice(SDL_AudioDeviceID id) { (void)id; }

static inline int SDL_Init(Uint32 flags) { (void)flags; return 0; }
static inline void SDL_Quit(void) {}
static inline int SDL_PollEvent(SDL_Event *event) { (void)event; return 0; }
static inline void SDL_PumpEvents(void) {}
static inline Uint64 SDL_GetPerformanceCounter(void) { return 0; }
static inline Uint64 SDL_GetPerformanceFrequency(void) { return 1; }
static inline SDL_Window *SDL_CreateWindow(const char *title, int x, int y, int w, int h, Uint32 flags)
{
  (void)title, (void)x, (void)y, (void)w, (void)h, (void)flags;
  return NULL;
}
static inline SDL_Renderer *SDL_CreateRenderer(SDL_Window *window, int index, Uint32 flags) { (void)window, (void)index, (void)flags; return NULL; }
static inline SDL_Texture *SDL_CreateTexture(SDL_Renderer *r, Uint32 format, int access, int w, int h)
{
  (void)r, (void)format, (void)access, (void)w, (void)h;
  return NULL;
}
static inline int SDL_UpdateTexture(SDL_Texture *t, const SDL_Rect *part, const void *pixels, int pitch) { (void)t, (void)part, (void)pixels, (void)pitch; return 0; }
static inline int SDL_SetRenderDrawColor(SDL_Renderer *r, int red, int green, int blue, int alpha) { (void)r, (void)red, (void)green, (void)blue, (void)alpha; return 0; }
static inline int SDL_RenderClear(SDL_Renderer *r) { (void)r; return 0; }
static inline int SDL_RenderCopy(SDL_Renderer *r, SDL_Texture *t, const SDL_Rect *from, const SDL_Rect *to) { (void)r, (void)t, (void)from, (void)to; return 0; }
static inline void SDL_RenderPresent(SDL_Renderer *r) { (void)r; }
#endif

#endif
