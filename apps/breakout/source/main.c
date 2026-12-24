/* Switch Breakout (ticket 026): switch-breakout (third_party/switch-breakout, MIT), patched by
 * ports/breakout/breakout.patch, built with devkitA64 and translated to C by translator/recomp.py while the program
 * is built (guest.c), runs as a PSL1GHT program. Each frame the game draws into its libnx framebuffer (guest memory)
 * is copied to the RSX's memory and drawn over the whole screen (frame.c).
 *
 * This file sets up video, the pads, the sysutil callback and an atexit clean-up, and calls the translated game,
 * which never returns: when its main returns (+ pressed) the runtime calls exit, and the atexit handler prints
 * "breakout: done after <n> frames", waits for the RSX and ends the pads. It defines the runtime's five host hooks
 * (guest.h):
 * - rt_nx_host_buttons (padUpdate): on any pad, START is + (HidNpadButton_Plus, which quits, as on the Switch),
 *   SELECT and Cross are - (HidNpadButton_Minus, which starts a game from the attract screen), the D-pad's left and
 *   right are HidNpadButton_Left and _Right, and the left stick past its dead zone (engine/src/input.c) is
 *   HidNpadButton_StickLLeft and _StickLRight; the game reads the last two pairs as AnyLeft and AnyRight;
 * - rt_nx_host_running (appletMainLoop): 0 once the XMB asks the program to quit;
 * - rt_nx_host_present and rt_nx_host_exit (the console, which the game does not use): nothing;
 * - rt_nx_host_framebuffer (framebufferEnd): shows the frame, or skips it (below).
 * rt_nx_host_running polls the sysutil callback, and so does the framebuffer hook.
 *
 * Play speed: the game runs its logic on every third iteration of its main loop, so it plays at upstream's speed
 * when the loop runs 60 times a second. The framebuffer hook paces the loop from the time base: iteration n (from
 * 0) is due PERIOD * n after the first frame. A frame is shown (copied, drawn and flipped; video_flip waits for
 * the previous flip, so a fast game is held to the display's rate) unless the iteration ends more than one PERIOD
 * after it was due: then its upload is skipped, at most MAX_SKIPS frames in a row. When the loop falls more than
 * REBASE periods behind, the lost time is forgotten (the game then plays slower than upstream). Every TIME_WINDOW
 * iterations the TTY gets "breakout: frame time avg <us> us over <n> frames (<shown> shown, <skipped> skipped)",
 * the average time of one iteration.
 *
 * BREAKOUT_TEST_FRAMES=<n> (the emulator lane's test build) replaces the pads with
 * tests/switch-host/xlat_breakout/input.h's script, which depends only on how many padUpdate calls were made, shows
 * every frame (no pacing, no skips), prints "frame <n> hash <FNV-1a 64>" at input.h's checkpoints over the guest's
 * bytes (exactly as the switch-host test does, so the two lanes' expected outputs are the same file), quits after n
 * frames and prints nothing else.
 * Byte order: the guest's bytes go to frame.c as they are (R, G, B, A), and the RSX puts the colours in their places;
 * vertices are the PPU's own big-endian values, which the RSX reads.
 *
 * BREAKOUT_PROFILE (the profiling build, ticket 027; make BREAKOUT_PROFILE=1, normal build only) also prints, every
 * TIME_WINDOW iterations, a "breakout: profile ..." line, on the TTY and, since a real PS3 shows no TTY, appended to
 * /dev_usb000/breakout-profile.txt when a USB stick in the first port takes it: the average time, in us of the time
 * base, spent in the translated game between two framebufferEnd calls (guest code and the runtime's wrappers), in
 * the upload of a shown frame (frame_upload: the PPU copies it into RSX memory; the line calls it "convert", for until 042
 * it also converted the pixels) and in its draw and flip (frame_draw and video_flip, which waits for the previous flip).
 * docs/assessment.md says how to read them. */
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

#include "engine/input.h"
#include "frame.h"
#include "guest.h" /* translator/runtime/guest.h: the host hooks (the runtime is in guest.c) */
#include "video.h" /* engine/ps3/video.h */
#ifdef BREAKOUT_TEST_FRAMES
#include "input.h" /* tests/switch-host/xlat_breakout/input.h */
#endif

#define PADS 7
/* HidNpadButton bits (libnx 4.12.0, switch/services/hid.h). */
#define NX_PLUS (UINT64_C(1) << 10)
#define NX_MINUS (UINT64_C(1) << 11)
#define NX_LEFT (UINT64_C(1) << 12)
#define NX_RIGHT (UINT64_C(1) << 14)
#define NX_STICK_L_LEFT (UINT64_C(1) << 16)
#define NX_STICK_L_RIGHT (UINT64_C(1) << 18)
#define TIME_WINDOW 120 /* iterations per TTY frame-time line */
#define MAX_SKIPS 1     /* frames skipped in a row, at most */
#define REBASE 4        /* periods behind after which the lost time is forgotten */

SYS_PROCESS_PARAM(1001, 0x100000)

/* The translated game's main (guest.c). */
int breakout_guest_main(void);

#if defined(BREAKOUT_PROFILE) && !defined(BREAKOUT_TEST_FRAMES)
#define PROFILE 1
static uint64_t timebase(void);
static uint64_t prof_guest, prof_convert, prof_draw, prof_exit; /* time base ticks in this window */
static uint32_t prof_frames, prof_shown;                        /* frames timed in this window */
#define PROFILE_FILE "/dev_usb000/breakout-profile.txt"
static FILE *prof_file; /* PROFILE_FILE, appended to; NULL when no USB stick takes it */
static int prof_file_tried;
#endif

static volatile int running = 1;
static int video_ready; /* video is set up and not yet finished: frames may be drawn */
static uint32_t frames; /* framebufferEnd calls */
static uint32_t shown;  /* frames drawn and flipped */

static void sysutil_callback(u64 status, u64 param, void *usrdata) {
  (void)param;
  (void)usrdata;
  if (status == SYSUTIL_EXIT_GAME) running = 0;
}

int rt_nx_host_running(void) {
  sysUtilCheckCallback();
#ifdef BREAKOUT_TEST_FRAMES
  if (frames >= (uint32_t)(BREAKOUT_TEST_FRAMES)) return 0;
#endif
  return running;
}

void rt_nx_host_present(void) {
}

void rt_nx_host_exit(void) {
}

/* Shows one frame: into the texture the RSX finished reading FRAME_TEXTURES shown frames ago. */
static void show(const uint8_t *rgba, uint32_t stride) {
  if (!video_ready) return;
  const int texture = (int)(shown % FRAME_TEXTURES);
#ifdef PROFILE
  const uint64_t t0 = timebase();
#endif
  frame_upload(rgba, stride, texture);
#ifdef PROFILE
  const uint64_t t1 = timebase();
#endif
  frame_draw(texture);
  video_flip();
#ifdef PROFILE
  prof_convert += t1 - t0;
  prof_draw += timebase() - t1;
  prof_shown++;
#endif
  shown++;
}

#ifdef BREAKOUT_TEST_FRAMES
static uint64_t pad_calls;

uint64_t rt_nx_host_buttons(void) {
  return breakout_script_buttons(pad_calls++);
}

void rt_nx_host_framebuffer(const uint8_t *rgba, uint32_t stride) {
  sysUtilCheckCallback();
  frames++;
  if (breakout_checkpoint(frames)) {
    printf("frame %u hash %016llx\n", (unsigned)frames,
           (unsigned long long)breakout_fnv1a64(rgba, (size_t)stride * FRAME_H));
    fflush(stdout);
  }
  show(rgba, stride);
}
#else
/* Each pad's last state: PSL1GHT reports length 0 when nothing changed since the last read. */
static uint16_t pad_buttons[PADS];
static uint8_t pad_lx[PADS];
static uint64_t freq, period, start, window_start;
static uint32_t skips_in_row, window_shown, window_skipped;

/* The time base, in ticks of sysGetTimebaseFrequency(). */
static uint64_t timebase(void) {
#define asm __asm__
  return __gettime();
#undef asm
}

uint64_t rt_nx_host_buttons(void) {
  padInfo info;
  padData data;
  uint64_t buttons = 0;
  if (ioPadGetInfo(&info) != 0) return 0;
  for (int i = 0; i < PADS; i++) {
    if (!info.status[i]) {
      pad_buttons[i] = 0;
      pad_lx[i] = 128;
      continue;
    }
    if (ioPadGetData((u32)i, &data) == 0 && data.len > 0) {
      pad_buttons[i] = input_from_pad((uint8_t)(data.button[2] & 0xff), (uint8_t)(data.button[3] & 0xff));
      pad_lx[i] = (uint8_t)data.ANA_L_H;
    }
    const uint16_t b = pad_buttons[i];
    const int16_t x = input_stick(pad_lx[i]);
    if (b & INPUT_START) buttons |= NX_PLUS;
    if (b & (INPUT_SELECT | INPUT_CROSS)) buttons |= NX_MINUS;
    if (b & INPUT_LEFT) buttons |= NX_LEFT;
    if (b & INPUT_RIGHT) buttons |= NX_RIGHT;
    if (x < 0) buttons |= NX_STICK_L_LEFT;
    if (x > 0) buttons |= NX_STICK_L_RIGHT;
  }
  return buttons;
}

void rt_nx_host_framebuffer(const uint8_t *rgba, uint32_t stride) {
  sysUtilCheckCallback();
  const uint64_t now = timebase();
  if (frames == 0) start = window_start = now;
#ifdef PROFILE
  if (frames > 0) { /* the first frame's guest time holds the start-up */
    prof_guest += now - prof_exit;
    prof_frames++;
  }
#endif
  uint64_t due = start + period * frames; /* when this iteration should have ended */
  if (now > due + period * REBASE) {      /* too far behind: forget the lost time */
    start = now - period * frames;
    due = now;
  }
  frames++;
  if (now > due + period && skips_in_row < MAX_SKIPS) {
    skips_in_row++;
    window_skipped++;
  } else {
    skips_in_row = 0;
    window_shown++;
    show(rgba, stride);
  }
  if (frames % TIME_WINDOW == 0) {
    const uint64_t end = timebase();
    printf("breakout: frame time avg %llu us over %u frames (%u shown, %u skipped)\n",
           (unsigned long long)((end - window_start) * 1000000ull / (freq * TIME_WINDOW)), (unsigned)TIME_WINDOW,
           (unsigned)window_shown, (unsigned)window_skipped);
    fflush(stdout);
    window_start = end;
    window_shown = window_skipped = 0;
#ifdef PROFILE
    const uint64_t f = prof_frames ? prof_frames : 1, n = prof_shown ? prof_shown : 1; /* ticks to us: * 1e6 / freq */
    char line[200];
    snprintf(line, sizeof line,
             "breakout: profile guest avg %llu us over %u frames, convert avg %llu us and draw+flip avg %llu us over "
             "%u shown\n",
             (unsigned long long)(prof_guest * 1000000ull / (freq * f)), (unsigned)prof_frames,
             (unsigned long long)(prof_convert * 1000000ull / (freq * n)),
             (unsigned long long)(prof_draw * 1000000ull / (freq * n)), (unsigned)prof_shown);
    fputs(line, stdout);
    fflush(stdout);
    if (!prof_file_tried) { /* a real PS3 shows no TTY: the lines also go to a USB stick, when one is in */
      prof_file_tried = 1;
      prof_file = fopen(PROFILE_FILE, "a");
    }
    if (prof_file) {
      fputs(line, prof_file);
      fflush(prof_file);
    }
    prof_guest = prof_convert = prof_draw = 0;
    prof_frames = prof_shown = 0;
#endif
  }
#ifdef PROFILE
  prof_exit = timebase();
#endif
}
#endif

/* At exit (the guest's main returned, or it called exit): no frame is drawn after this. */
static void done(void) {
#ifndef BREAKOUT_TEST_FRAMES
  printf("breakout: done after %u frames (%u shown)\n", (unsigned)frames, (unsigned)shown);
  fflush(stdout);
#endif
#ifdef PROFILE
  if (prof_file) {
    fclose(prof_file);
    prof_file = NULL;
  }
#endif
  if (video_ready) {
    video_ready = 0;
    video_finish();
  }
  sysUtilUnregisterCallback(0);
  ioPadEnd();
}

int main(void) {
  if (video_init("breakout") != 0 || frame_init() != 0) {
    fflush(stdout);
    sysProcessExit(1);
  }
  video_ready = 1;
  ioPadInit(PADS);
  sysUtilRegisterCallback(0, sysutil_callback, NULL);
  if (atexit(done) != 0) {
    printf("breakout: error atexit failed\n");
    done();
    sysProcessExit(1);
  }
#ifndef BREAKOUT_TEST_FRAMES
  for (int i = 0; i < PADS; i++) pad_lx[i] = 128; /* the stick's centre until a pad reports */
  freq = sysGetTimebaseFrequency();
  period = freq * 1001 / 60000; /* one frame at 59.94 Hz, the PS3's 720p rate */
#endif
  return breakout_guest_main();
}
