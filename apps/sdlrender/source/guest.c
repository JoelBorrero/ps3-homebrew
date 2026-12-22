/* The translated SDL2 test program (apps/sdlrender, tickets 034 and 035): the only file of the program that compiles
 * the runtime. It includes translator/runtime/runtime.c (with libc.c, nx.c and sdl.c) with RT_NX_HOST_FRAMEBUFFER
 * defined, so the framebuffer hook comes from main.c (the other four host hooks keep nx.c's defaults: the program
 * calls no libnx function), then the C that translator/recomp.py generates while the program is built from the Switch
 * program that the Makefile's SDLRENDER_PROGRAM names: SDLRENDER_GUEST_C is "sdlrender.c" or "sdlview.c", in build/gen,
 * from tests/switch-host/xlat_<name>/generate.sh; never committed. The generated file's main is renamed
 * sdlrender_guest_main, which main.c calls; it runs the program through rt_start and does not return (the runtime calls
 * exit when the guest's main returns). translator/runtime and build/gen are on the include path only, and the build
 * uses -std=c11, which guest.h needs. */
#define RT_NX_HOST_FRAMEBUFFER
#include "runtime.c"

#define main sdlrender_guest_main
int sdlrender_guest_main(void);
#include SDLRENDER_GUEST_C
#undef main
