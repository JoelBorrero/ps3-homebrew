/* Hello PS3: clears the screen every frame, draws the frame count as seven-segment digits (rectangles cleared
 * with the RSX's scissored clear), prints the count to the TTY, and exits on START or Quit from the PS button menu.
 * With HELLO_TEST_FRAMES=<n> it also stops after n frames (the emulator lane's test build).
 * Byte order: no data crosses between machines here, so nothing needs converting. */
#include <stdint.h>
#include <stdio.h>

#include <io/pad.h>
#include <sys/process.h>
#include <sysutil/sysutil.h>

#include "engine/segments.h"
#include "video.h" /* engine/ps3/video.h */

#define BACKGROUND 0xff102040u /* dark blue */
#define DIGITS 0xffffffffu     /* white */
#define MAX_RECTS 80
#define PADS 7

SYS_PROCESS_PARAM(1001, 0x100000)

static volatile int running = 1;

static void sysutil_callback(u64 status, u64 param, void *usrdata) {
  (void)param;
  (void)usrdata;
  if (status == SYSUTIL_EXIT_GAME) running = 0;
}

static int start_pressed(void) {
  padInfo info;
  padData data;
  if (ioPadGetInfo(&info) != 0) return 0;
  for (int i = 0; i < PADS; i++) {
    if (!info.status[i]) continue;
    if (ioPadGetData((u32)i, &data) == 0 && data.BTN_START) return 1;
  }
  return 0;
}

static void draw_frame(uint32_t shown) {
  seg_rect rects[MAX_RECTS];
  int32_t w = video_width(), h = video_height();
  video_begin_frame();
  video_clear_screen(BACKGROUND);
  int n = seg_layout(shown, w / 2, h / 2, h / 10, rects, MAX_RECTS);
  for (int i = 0; i < n; i++) video_clear_rect(rects[i].x, rects[i].y, rects[i].w, rects[i].h, DIGITS);
}

int main(void) {
  uint32_t frames = 0;

  printf("hello: start\n");
  fflush(stdout);
  if (video_init("hello") != 0) {
    fflush(stdout);
    sysProcessExit(1);
  }
  ioPadInit(PADS);
  sysUtilRegisterCallback(0, sysutil_callback, NULL);

  while (running) {
    sysUtilCheckCallback();
    if (start_pressed()) break;
#ifdef HELLO_TEST_FRAMES
    if (frames >= (uint32_t)(HELLO_TEST_FRAMES)) break;
#endif
    draw_frame(frames);
    video_flip();
    frames++;
    if (frames % 60 == 0) {
      printf("hello: frame %u\n", (unsigned)frames);
      fflush(stdout);
    }
  }

  printf("hello: done after %u frames\n", (unsigned)frames);
  video_finish();
  sysUtilUnregisterCallback(0);
  ioPadEnd();
  fflush(stdout);
  sysProcessExit(0);
  return 0;
}
