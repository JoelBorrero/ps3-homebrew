/* nx.c: libnx by symbol (ticket 024; docs/translator.md, "libnx programs (024)"). Included at the end of runtime.c,
 * after libc.c, so it shares their includes and static helpers; it has no includes of its own.
 *
 * A libnx program translated with --nx-map starts at main through rt_start, as a C library program does (libnx's
 * start-up code is not run), and each libnx function it calls goes to an rt_nx_ wrapper here, with its arguments and
 * result as AAPCS64 passes them. The wrappers stand in for exactly what 005's hello world calls. What the platform
 * does is left to four host hooks (guest.h, ticket 025): rt_nx_host_buttons for padUpdate, rt_nx_host_running for
 * appletMainLoop, rt_nx_host_present for consoleUpdate and rt_nx_host_exit for consoleExit. Unless RT_NX_HOST_HOOKS
 * is defined they are defined here as the lanes' behaviour: the console makes no output of its own (printf and puts
 * go to libc.c's wrappers), the applet loop always runs, and the pad follows a fixed script that depends only on how
 * many times padUpdate was called, never on a clock. A program that defines RT_NX_HOST_HOOKS before including
 * runtime.c defines the hooks itself (apps/nxhello, on the PS3). Guest memory stays little-endian: guest values are
 * read and written with the g_ld and g_st helpers. */

/* libnx 4.12.0's PadState (switch/runtime/pad.h): 56 bytes, buttons_cur at 0x10 and buttons_old at 0x18. */
#define NX_PAD_STATE_SIZE 0x38
#define NX_PAD_BUTTONS_CUR 0x10
#define NX_PAD_BUTTONS_OLD 0x18
#define NX_BUTTON_PLUS (UINT64_C(1) << 10) /* HidNpadButton_Plus */
#define NX_PAD_PLUS_FROM 4                 /* + is held from the 4th padUpdate call on */
#define NX_CONSOLE_SIZE 64                 /* the guest block consoleInit returns (its contents are never read) */

static uint64_t nx_console;

#ifndef RT_NX_HOST_HOOKS
static uint64_t nx_pad_updates;

/* The scripted pad: nothing for the first NX_PAD_PLUS_FROM - 1 calls, + from then on. */
uint64_t rt_nx_host_buttons(void)
{
  if (nx_pad_updates < NX_PAD_PLUS_FROM)
    nx_pad_updates++;
  return nx_pad_updates >= NX_PAD_PLUS_FROM ? NX_BUTTON_PLUS : 0;
}

/* Always running: the program leaves its loop on +. */
int rt_nx_host_running(void)
{
  return 1;
}

/* No output of its own: the program's output is written as it is made. */
void rt_nx_host_present(void)
{
}

void rt_nx_host_exit(void)
{
}
#endif

/* PrintConsole *consoleInit(PrintConsole *console): a non-zero guest pointer to a zeroed block, the same every call. */
void rt_nx_consoleInit(guest_cpu *cpu, uint64_t at)
{
  if (!nx_console) {
    nx_console = c_alloc(NX_CONSOLE_SIZE, at);
    if (!nx_console) {
      fprintf(stderr, "recomp: out of guest heap for consoleInit at 0x%llx\n", (unsigned long long)at);
      rt_fatal();
    }
    memset(c_ptr(nx_console, NX_CONSOLE_SIZE, at), 0, NX_CONSOLE_SIZE);
  }
  cpu->x[0] = nx_console;
}

/* void consoleUpdate(PrintConsole *console): the host's present hook. */
void rt_nx_consoleUpdate(guest_cpu *cpu, uint64_t at)
{
  (void)cpu;
  (void)at;
  rt_nx_host_present();
}

/* void consoleExit(PrintConsole *console): the host's exit hook. */
void rt_nx_consoleExit(guest_cpu *cpu, uint64_t at)
{
  (void)cpu;
  (void)at;
  rt_nx_host_exit();
}

/* void padConfigureInput(u32 max_players, u32 style_set): nothing to do. */
void rt_nx_padConfigureInput(guest_cpu *cpu, uint64_t at)
{
  (void)cpu;
  (void)at;
}

/* void padInitializeWithMask(PadState *pad, u64 mask): zeroes the guest PadState. */
void rt_nx_padInitializeWithMask(guest_cpu *cpu, uint64_t at)
{
  memset(c_ptr(cpu->x[0], NX_PAD_STATE_SIZE, at), 0, NX_PAD_STATE_SIZE);
}

/* void padUpdate(PadState *pad): buttons_old takes the previous buttons_cur; buttons_cur takes the host's buttons
 * (by default the scripted pad: 0 for the first NX_PAD_PLUS_FROM - 1 calls and + from then on). */
void rt_nx_padUpdate(guest_cpu *cpu, uint64_t at)
{
  uint64_t pad = cpu->x[0];
  c_ptr(pad, NX_PAD_STATE_SIZE, at);
  g_st64(pad + NX_PAD_BUTTONS_OLD, g_ld64(pad + NX_PAD_BUTTONS_CUR, at), at);
  g_st64(pad + NX_PAD_BUTTONS_CUR, rt_nx_host_buttons(), at);
}

/* bool appletMainLoop(void): the host's running hook as 1 or 0 (by default always 1: the program leaves its loop on
 * +). */
void rt_nx_appletMainLoop(guest_cpu *cpu, uint64_t at)
{
  (void)at;
  cpu->x[0] = rt_nx_host_running() ? 1 : 0;
}
