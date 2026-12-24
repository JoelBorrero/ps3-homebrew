/* The PS3 video module shared by every app: RSX setup, double buffering, per-frame draw state and clears; see
 * video.h. Follows PSL1GHT's rsxtest sample. Written for Hello PS3 (010), extended by First Triangle (011), moved here
 * by 012; per-viewport drawing for split-screen added by 016. */
#include "video.h"

#include <malloc.h>
#include <stdio.h>
#include <unistd.h>

#include <ppu-types.h>
#include <rsx/rsx.h>
#include <sysutil/video.h>

#define COMMAND_BUFFER_SIZE 0x80000                  /* 512 KiB */
#define HOST_ALIGNMENT (1024 * 1024)
#define HOST_BUFFER_SIZE (1024 * 1024)               /* main memory the RSX sees: only the command buffer is in it */
#define BUFFER_COUNT 2
#define CLEAR_COLOR (GCM_CLEAR_R | GCM_CLEAR_G | GCM_CLEAR_B | GCM_CLEAR_A)
#define LABEL_INDEX 255
#define VIEWPORT_CLIPS 8

static const char *program = "video";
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
  /* 1280x720 first, so an HDTV shows square pixels; 960x1080 is shown stretched 2:1 sideways. */
  static const u32 ids[] = {VIDEO_RESOLUTION_720, VIDEO_RESOLUTION_960x1080, VIDEO_RESOLUTION_480,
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
    printf("%s: error no usable video resolution\n", program);
    return -1;
  }
  videoConfiguration config = {(u8)id, VIDEO_BUFFER_FORMAT_XRGB, VIDEO_ASPECT_AUTO, {0, 0, 0, 0, 0, 0, 0, 0, 0},
                               (u32)res.width * 4};
  if (videoConfigure(VIDEO_PRIMARY, &config, NULL, 0) != 0) {
    printf("%s: error videoConfigure failed\n", program);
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

int video_init(const char *name) {
  if (name != NULL) program = name;
  void *host = memalign(HOST_ALIGNMENT, HOST_BUFFER_SIZE);
  if (host == NULL) {
    printf("%s: error out of memory for the RSX host buffer\n", program);
    return -1;
  }
  if (rsxInit(&context, COMMAND_BUFFER_SIZE, HOST_BUFFER_SIZE, host) != 0 || context == NULL) {
    printf("%s: error rsxInit failed\n", program);
    return -1;
  }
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
      printf("%s: error out of RSX memory for a colour buffer\n", program);
      return -1;
    }
    rsxAddressToOffset(buf, &color_offset[i]);
    gcmSetDisplayBuffer(i, color_offset[i], color_pitch, (u32)screen_w, (u32)screen_h);
  }
  void *depth = rsxMemalign(64, (u32)screen_h * depth_pitch);
  if (depth == NULL) {
    printf("%s: error out of RSX memory for the depth buffer\n", program);
    return -1;
  }
  rsxAddressToOffset(depth, &depth_offset);
  return 0;
}

int32_t video_width(void) { return screen_w; }
int32_t video_height(void) { return screen_h; }
gcmContextData *video_context(void) { return context; }

/* Clip space to pixels: x_px = (x + 1) / 2 * W, y_px = (1 - y) / 2 * H. The negative y scale flips y, which is up in
 * clip space and down on the screen (as in rsxtest; a positive y scale would draw the picture upside down). */
static void set_viewport(void) {
  const f32 w = (f32)screen_w, h = (f32)screen_h;
  const f32 scale[4] = {w * 0.5f, h * -0.5f, 0.5f, 0.0f};
  const f32 offset[4] = {w * 0.5f, h * 0.5f, 0.5f, 0.0f};
  rsxSetViewport(context, 0, 0, (u16)screen_w, (u16)screen_h, 0.0f, 1.0f, scale, offset);
  for (u8 i = 0; i < VIEWPORT_CLIPS; i++) rsxSetViewportClip(context, i, (u16)screen_w, (u16)screen_h);
}

void video_set_viewport(int32_t x, int32_t y, int32_t w, int32_t h) {
  /* Clip space to the rectangle: x_px = x + (x_ndc + 1) / 2 * w, y_px = y + (1 - y_ndc) / 2 * h, y top-down like the
   * scissor (not the bottom-up recipe in PSL1GHT's header, which would swap the top and bottom players). Only the
   * viewport and the scissor change; the clips stay the whole screen (see video.h). */
  const f32 fw = (f32)w, fh = (f32)h;
  const f32 scale[4] = {fw * 0.5f, fh * -0.5f, 0.5f, 0.0f};
  const f32 offset[4] = {(f32)x + fw * 0.5f, (f32)y + fh * 0.5f, 0.5f, 0.0f};
  rsxSetViewport(context, (u16)x, (u16)y, (u16)w, (u16)h, 0.0f, 1.0f, scale, offset);
  rsxSetScissor(context, (u16)x, (u16)y, (u16)w, (u16)h);
}

void video_reset_viewport(void) {
  rsxSetScissor(context, 0, 0, (u16)screen_w, (u16)screen_h);
  set_viewport();
}

void video_begin_frame(void) {
  set_render_target(current);
  rsxSetScissor(context, 0, 0, (u16)screen_w, (u16)screen_h);
  set_viewport();
  rsxSetColorMask(context, GCM_COLOR_MASK_R | GCM_COLOR_MASK_G | GCM_COLOR_MASK_B | GCM_COLOR_MASK_A);
  rsxSetShadeModel(context, GCM_SHADE_MODEL_SMOOTH);
  /* Fixed state, blending and depth off: an app that blends or tests depth turns it on after this (and clears the
   * depth buffer with video_clear_depth). */
  rsxSetCullFaceEnable(context, GCM_FALSE);
  rsxSetDepthTestEnable(context, GCM_FALSE);
  rsxSetDepthWriteEnable(context, GCM_FALSE);
  rsxSetBlendEnable(context, GCM_FALSE);
  rsxSetAlphaTestEnable(context, GCM_FALSE);
  rsxSetStencilTestEnable(context, GCM_FALSE);
}

void video_clear_screen(uint32_t color) {
  rsxSetScissor(context, 0, 0, (u16)screen_w, (u16)screen_h);
  rsxSetClearColor(context, color);
  rsxClearSurface(context, CLEAR_COLOR);
}

void video_clear_depth(void) {
  rsxSetScissor(context, 0, 0, (u16)screen_w, (u16)screen_h);
  /* Depth write on to clear (rsxtest clears with it on); it is left on. */
  rsxSetDepthWriteEnable(context, GCM_TRUE);
  rsxSetClearDepthStencil(context, 0xffffff00);
  rsxClearSurface(context, GCM_CLEAR_Z | GCM_CLEAR_S);
}

void video_clear_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint32_t color) {
  int32_t x1 = x + w, y1 = y + h;
  if (x < 0) x = 0;
  if (y < 0) y = 0;
  if (x1 > screen_w) x1 = screen_w;
  if (y1 > screen_h) y1 = screen_h;
  if (x1 <= x || y1 <= y) return;
  rsxSetScissor(context, (u16)x, (u16)y, (u16)(x1 - x), (u16)(y1 - y));
  rsxSetClearColor(context, color);
  rsxClearSurface(context, CLEAR_COLOR);
  rsxSetScissor(context, 0, 0, (u16)screen_w, (u16)screen_h);
}

void video_flip(void) {
  if (!first_flip) {
    while (gcmGetFlipStatus() != 0) usleep(200);
  }
  gcmResetFlipStatus();
  /* Flush the frame's commands before queuing the flip: the system's flip call advances PUT by the size of the
   * flip command it writes, counting from PUT, so PUT must already equal the write position. Without this flush
   * PUT briefly pointed into the middle of an earlier method, and the RSX could fetch a method's argument past PUT
   * (RPCS3 stops with "Verification failed" in the FIFO fetch; ticket 019). */
  rsxFlushBuffer(context);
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
