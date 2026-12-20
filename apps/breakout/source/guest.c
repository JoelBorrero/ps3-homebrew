/* The translated game (apps/breakout, ticket 026): the only file of Switch Breakout that compiles the runtime. It
 * includes translator/runtime/runtime.c (with libc.c and nx.c) with RT_NX_HOST_HOOKS and RT_NX_HOST_FRAMEBUFFER
 * defined, so all five host hooks come from main.c, then the C that translator/recomp.py generates from the patched
 * switch-breakout while the program is built (build/gen/breakout.c, from tests/switch-host/xlat_breakout/
 * generate.sh; never committed). The generated file's main is renamed breakout_guest_main, which main.c calls; it
 * runs the game through rt_start and does not return (the runtime calls exit when the guest's main returns).
 * translator/runtime and build/gen are on the include path only, and the build uses -std=c11, which guest.h needs. */
#define RT_NX_HOST_HOOKS
#define RT_NX_HOST_FRAMEBUFFER
#include "runtime.c"

#define main breakout_guest_main
int breakout_guest_main(void);
#include "breakout.c"
#undef main
