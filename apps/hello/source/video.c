#include "video.h"

#include <malloc.h>
#include <stdio.h>
#include <unistd.h>

#include <ppu-types.h>
#include <rsx/rsx.h>
#include <sysutil/video.h>

#define COMMAND_BUFFER_SIZE 0x80000                  /* 512 KiB */
#define HOST_ALIGNMENT (1024 * 1024)
#define HOST_BUFFER_SIZE (128 * 1024 * 1024)
#define BUFFER_COUNT 2
#define CLEAR_ALL (GCM_CLEAR_R | GCM_CLEAR_G | GCM_CLEAR_B | GCM_CLEAR_A)
#define LABEL_INDEX 255

static gcmContextData *context;
static int32_t screen_w, screen_h;
static u32 color_pitch, depth_pitch, depth_offset;
static u32 color_offset[BUFFER_COUNT];
static u32 current;      /* buffer being drawn into */
static int first_flip = 1;
static u32 label_value = 1;

static void wait_label(void) {
  rsxSetWriteBackendLabel(context, LABEL_INDEX, label_value);
  rsxFlushBuffer(context);
  while (*(vu32 *)gcmGetLabelAddress(LABEL_INDEX) != label_value) usleep(30);
  label_value++;
}

static int configure_video(void) {
  static const u32 ids[] = {VIDEO_RESOLUTION_960x1080, VIDEO_RESOLUTION_720, VIDEO_RESOLUTION_480,
                            VIDEO_RESOLUTION_576};
  videoResolution res;
  s32 id = 0, rc = -1;
  for (size_t i = 0; i < sizeof ids / sizeof ids[0]; i++) {
    if (videoGetResolutionAvailability(VIDEO_PRIMARY, ids[i], VIDEO_ASPECT_AUTO, 0) != 1) continue;
    id = (s32)ids[i];
    rc = videoGetResolution(id, &res);
    if (rc == 0) break;
  }
  if (rc != 0) {
    printf("hello: no usable video resolution\n");
    return -1;
  }
  videoConfiguration config = {(u8)id, VIDEO_BUFFER_FORMAT_XRGB, VIDEO_ASPECT_AUTO, {0, 0, 0, 0, 0, 0, 0, 0, 0},
                               (u32)res.width * 4};
  if (videoConfigure(VIDEO_PRIMARY, &config, NULL, 0) != 0) {
    printf("hello: videoConfigure failed\n");
    return -1;
  }
  screen_w = (int32_t)res.width;
  screen_h = (int32_t)res.height;
  return 0;
}

static void set_render_target(u32 index) {
  gcmSurface sf;
  sf.colorFormat = GCM_SURFACE_X8R8G8B8;
  sf.colorTarget = GCM_SURFACE_TARGET_0;
  sf.colorLocation[0] = GCM_LOCATION_RSX;
  sf.colorOffset[0] = color_offset[index];
  sf.colorPitch[0] = color_pitch;
  for (int i = 1; i < 4; i++) {
    sf.colorLocation[i] = GCM_LOCATION_RSX;
    sf.colorOffset[i] = 0;
    sf.colorPitch[i] = 64;
  }
  sf.depthFormat = GCM_SURFACE_ZETA_Z24S8;
  sf.depthLocation = GCM_LOCATION_RSX;
  sf.depthOffset = depth_offset;
  sf.depthPitch = depth_pitch;
  sf.type = GCM_SURFACE_TYPE_LINEAR;
  sf.antiAlias = GCM_SURFACE_CENTER_1;
  sf.width = (u32)screen_w;
  sf.height = (u32)screen_h;
  sf.x = 0;
  sf.y = 0;
  rsxSetSurface(context, &sf);
}

int video_init(void) {
  void *host = memalign(HOST_ALIGNMENT, HOST_BUFFER_SIZE);
  if (host == NULL) {
    printf("hello: out of memory for the RSX host buffer\n");
    return -1;
  }
  rsxInit(&context, COMMAND_BUFFER_SIZE, HOST_BUFFER_SIZE, host);
  if (configure_video() != 0) return -1;

  /* Wait until the RSX is idle before touching the buffers. */
  rsxSetWriteBackendLabel(context, LABEL_INDEX, label_value);
  rsxSetWaitLabel(context, LABEL_INDEX, label_value);
  label_value++;
  wait_label();

  gcmSetFlipMode(GCM_FLIP_VSYNC);
  color_pitch = (u32)screen_w * 4;
  depth_pitch = (u32)screen_w * 4;
  for (u32 i = 0; i < BUFFER_COUNT; i++) {
    void *buf = rsxMemalign(64, (u32)screen_h * color_pitch);
    if (buf == NULL) {
      printf("hello: out of RSX memory\n");
      return -1;
    }
    rsxAddressToOffset(buf, &color_offset[i]);
    gcmSetDisplayBuffer(i, color_offset[i], color_pitch, (u32)screen_w, (u32)screen_h);
  }
  void *depth = rsxMemalign(64, (u32)screen_h * depth_pitch);
  if (depth == NULL) {
    printf("hello: out of RSX memory\n");
    return -1;
  }
  rsxAddressToOffset(depth, &depth_offset);
  return 0;
}

int32_t video_width(void) { return screen_w; }
int32_t video_height(void) { return screen_h; }

static void scissor(int32_t x, int32_t y, int32_t w, int32_t h) {
  rsxSetScissor(context, (u16)x, (u16)y, (u16)w, (u16)h);
}

void video_begin_frame(void) {
  set_render_target(current);
  scissor(0, 0, screen_w, screen_h);
}

void video_clear_screen(uint32_t color) {
  scissor(0, 0, screen_w, screen_h);
  rsxSetClearColor(context, color);
  rsxClearSurface(context, CLEAR_ALL);
}

void video_clear_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color) {
  int32_t x1 = x + w, y1 = y + h;
  if (x < 0) x = 0;
  if (y < 0) y = 0;
  if (x1 > screen_w) x1 = screen_w;
  if (y1 > screen_h) y1 = screen_h;
  if (x1 <= x || y1 <= y) return;
  scissor(x, y, x1 - x, y1 - y);
  rsxSetClearColor(context, color);
  rsxClearSurface(context, CLEAR_ALL);
}

void video_flip(void) {
  if (!first_flip) {
    while (gcmGetFlipStatus() != 0) usleep(200);
  }
  gcmResetFlipStatus();
  gcmSetFlip(context, current);
  rsxFlushBuffer(context);
  gcmSetWaitFlip(context);
  current ^= 1;
  first_flip = 0;
}

void video_finish(void) {
  gcmSetWaitFlip(context);
  rsxFinish(context, 1);
}
