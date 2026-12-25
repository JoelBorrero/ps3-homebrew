/* The translated SDL2 test program (apps/sdlrender, tickets 034 to 048; apps/starfall): the only file of the program
 * that compiles the runtime. It includes translator/runtime/runtime.c (with libc.c, files.c, nx.c and sdl.c) with the
 * host hooks' defines, so the hooks come from main.c: the framebuffer, the picture that the RSX scales (042), the
 * frame of a window that is not 1280x720 (048), libnx's other four (SDL's events ask rt_nx_host_running), the pads and the files (039), and the saved files (041); the sound
 * device (038), from audioport.c, or in the test build from the lanes' audio.h, which main.c includes; and in the normal
 * build the clock, while the test build keeps sdl.c's virtual one. Then it includes the C that translator/recomp.py
 * generates while the program is built from the Switch program that the Makefile's SDLRENDER_PROGRAM names:
 * SDLRENDER_GUEST_C is "<program>.c", in build/gen, from tests/switch-host/xlat_<name>/generate.sh; never committed. The generated file's
 * main is renamed sdlrender_guest_main, which main.c calls; it runs the program through rt_start and does not return
 * (the runtime calls exit when the guest's main returns). translator/runtime and build/gen are on the include path
 * only, and the build uses -std=c11, which guest.h needs. */
#define RT_NX_HOST_HOOKS
#define RT_NX_HOST_FRAMEBUFFER
#define RT_SDL_HOST_PAD
#define RT_SDL_HOST_AUDIO
#define RT_SDL_HOST_FILES
#define RT_SDL_HOST_PICTURE
#define RT_SDL_HOST_WINDOW
#define RT_HOST_SAVES
#ifndef SDLRENDER_TEST_FRAMES
#define RT_SDL_HOST_CLOCK
#endif
#include "runtime.c"

#define main sdlrender_guest_main
int sdlrender_guest_main(void);
#include SDLRENDER_GUEST_C
#undef main
