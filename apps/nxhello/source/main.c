/* Switch Hello (ticket 025): 005's libnx hello world (tests/switch/hello), translated to C by translator/recomp.py
 * while the program is built (guest.c), runs as a PSL1GHT program. Its console text is drawn with the engine's 8x8
 * font (console.c, draw.c), START stands in for the Switch's +, and + exits as the program's source says.
 *
 * This file sets up video, the pad, the sysutil callback and an atexit clean-up, sets the runtime's output hook to
 * feed the text console, and calls the translated program, which never returns: when its main returns the runtime
 * calls exit, and the atexit handler prints "nxhello: done after <n> frames" (after a newline, since the program's
 * last line has none), waits for the RSX and ends the pad. It defines the runtime's four host hooks (guest.h):
 * - rt_nx_host_buttons (padUpdate): HidNpadButton_Plus (bit 10) while START is held on any pad, nothing else;
 * - rt_nx_host_running (appletMainLoop): 0 once the XMB asks the program to quit;
 * - rt_nx_host_present (consoleUpdate): draws the console and flips one frame;
 * - rt_nx_host_exit (consoleExit): nothing.
 * Both rt_nx_host_running and rt_nx_host_present poll the sysutil callback. Every 600 frames the TTY gets the
 * average frame time (video_flip to video_flip). With NXHELLO_TEST_FRAMES=<n> (the emulator lane's test build) +
 * is also held from the n-th padUpdate on, since RPCS3 without a screen has no pad, and no frame time is printed.
 * Byte order: the console receives host bytes from the runtime (guest memory stays little-endian inside the
 * runtime); vertices and texels are the PPU's own big-endian values, which the RSX reads. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

/* PSL1GHT's headers write inline assembly (LV2 system calls in sys/process.h and sys/systime.h, __gettime in
 * ppu-asm.h) with the GNU keyword asm, which -std=c11 (needed by guest.h) does not have; __asm__ means the same in
 * every mode. */
#define asm __asm__
#include <io/pad.h>
#include <ppu-asm.h>
#include <sys/process.h>
#include <sys/systime.h>
#include <sysutil/sysutil.h>
#undef asm

#include "console.h"
#include "draw.h"
#include "guest.h" /* translator/runtime/guest.h: the host hooks and rt_out_hook (the runtime is in guest.c) */
#include "video.h" /* engine/ps3/video.h */

#define PADS 7
#define NX_BUTTON_PLUS (UINT64_C(1) << 10) /* HidNpadButton_Plus */
#define TIME_WINDOW 600                    /* frames per TTY frame-time line */

SYS_PROCESS_PARAM(1001, 0x100000)

/* The translated program's main (guest.c). */
int nxhello_guest_main(void);

static volatile int running = 1;
static int video_ready; /* video is set up and not yet finished: frames may be drawn */
static console screen;
static uint32_t frames;
static uint64_t pad_updates;
static uint64_t freq, last_flip, window_ticks;
static uint32_t window;

static void sysutil_callback(u64 status, u64 param, void *usrdata) {
  (void)param;
  (void)usrdata;
  if (status == SYSUTIL_EXIT_GAME) running = 0;
}

/* The time base, in ticks of sysGetTimebaseFrequency(). */
static uint64_t timebase(void) {
#define asm __asm__
  return __gettime();
#undef asm
}

static int start_held(void) {
  padInfo info;
  padData data;
  if (ioPadGetInfo(&info) != 0) return 0;
  for (int i = 0; i < PADS; i++) {
    if (!info.status[i]) continue;
    if (ioPadGetData((u32)i, &data) == 0 && data.BTN_START) return 1;
  }
  return 0;
}

uint64_t rt_nx_host_buttons(void) {
  uint64_t buttons = start_held() ? NX_BUTTON_PLUS : 0;
  pad_updates++;
#ifdef NXHELLO_TEST_FRAMES
  if (pad_updates >= (uint64_t)(NXHELLO_TEST_FRAMES)) buttons |= NX_BUTTON_PLUS;
#endif
  return buttons;
}

int rt_nx_host_running(void) {
  sysUtilCheckCallback();
  return running;
}

void rt_nx_host_present(void) {
  sysUtilCheckCallback();
  if (!video_ready) return;
  draw_console(&screen, (int)(frames % DRAW_BUFFERS));
  video_flip();
  frames++;
  const uint64_t now = timebase();
  window_ticks += now - last_flip;
  last_flip = now;
  if (++window == TIME_WINDOW) {
#ifndef NXHELLO_TEST_FRAMES
    printf("\nnxhello: frame time avg %llu us over %u frames\n",
           (unsigned long long)(window_ticks * 1000000ull / (freq * window)), (unsigned)window);
    fflush(stdout);
#endif
    window_ticks = 0;
    window = 0;
  }
}

void rt_nx_host_exit(void) {
}

/* The output hook: what the program writes to its stdout also goes to the console. */
static void console_out(const unsigned char *bytes, size_t len) {
  console_write(&screen, bytes, len);
}

/* At exit (the guest's main returned, or it called exit): no frame is drawn after this. */
static void done(void) {
  printf("\nnxhello: done after %u frames\n", (unsigned)frames);
  fflush(stdout);
  if (video_ready) {
    video_ready = 0;
    video_finish();
  }
  sysUtilUnregisterCallback(0);
  ioPadEnd();
}

int main(void) {
  console_init(&screen);
  if (video_init("nxhello") != 0 || draw_init() != 0) {
    fflush(stdout);
    sysProcessExit(1);
  }
  video_ready = 1;
  ioPadInit(PADS);
  sysUtilRegisterCallback(0, sysutil_callback, NULL);
  if (atexit(done) != 0) {
    printf("nxhello: error atexit failed\n");
    done();
    sysProcessExit(1);
  }
  freq = sysGetTimebaseFrequency();
  last_flip = timebase();
  rt_out_hook = console_out;
  return nxhello_guest_main();
}
