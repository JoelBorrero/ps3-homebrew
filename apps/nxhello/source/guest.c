/* The translated program (apps/nxhello, ticket 025): the only file of Switch Hello that compiles the runtime. It
 * includes translator/runtime/runtime.c (with libc.c and nx.c) with RT_NX_HOST_HOOKS defined, so the host hooks
 * come from main.c, then the C that translator/recomp.py generates from 005's libnx hello world while the program
 * is built (build/gen/nxhello.c, from tests/switch-host/xlat_nxhello/generate.sh; never committed). The generated
 * file's main is renamed nxhello_guest_main, which main.c calls; it runs the program through rt_start and does not
 * return (the runtime calls exit when the guest's main returns). translator/runtime and build/gen are on the include
 * path only, and the build uses -std=c11, which guest.h needs. */
#define RT_NX_HOST_HOOKS
#include "runtime.c"

#define main nxhello_guest_main
int nxhello_guest_main(void);
#include "nxhello.c"
#undef main
