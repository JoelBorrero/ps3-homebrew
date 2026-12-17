/* Sprites and Text: draws a fixed scene of textured squares and lines of bitmap-font text through the RSX, with
 * alpha blending, on a dark blue background (source/scene.c; shaders/sprite.vcg and sprite.fcg, compiled by the
 * build with cgcomp). Both textures are made in code at start: the font atlas (engine/src/sprite.c, from the
 * project's font in engine/src/font8x8.c) and a 16x16 tile. Prints the frame count to the TTY every 60 frames and
 * the average frame and CPU time every SPRITES_TIME_WINDOW frames; exits on START or Quit from the PS button menu.
 * With SPRITES_TEST_FRAMES=<n> it also stops after n frames and prints no timing numbers (the emulator lane's test
 * build). The texture and uniform calls follow PSL1GHT's rsxtest sample; tools/sprites-reference.py draws the
 * expected picture.
 * Byte order: texels (uint32_t 0xAARRGGBB, stored A, R, G, B) and vertex floats are written by the PPU and read by
 * the RSX, both big-endian, so nothing is swapped. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <ppu-asm.h>
#include <ppu-types.h>

#include <io/pad.h>
#include <rsx/rsx.h>
#include <sys/process.h>
#include <sys/systime.h>
#include <sysutil/sysutil.h>

/* Written by the build (bin2o) after ppu-types.h, whose u8 and u32 they use. */
#include "sprite_fpo.h"
#include "sprite_vpo.h"

#include "engine/sprite.h"
#include "scene.h"
#include "video.h" /* engine/ps3/video.h */

#define PADS 7

#ifndef SPRITES_TIME_WINDOW
#define SPRITES_TIME_WINDOW 600
#endif

SYS_PROCESS_PARAM(1001, 0x100000)

typedef struct {
  u32 width, height, offset;
} texture_info;

static volatile int running = 1;

static rsxVertexProgram *vertex_program;
static rsxFragmentProgram *fragment_program;
static void *vertex_ucode;
static u32 fragment_offset; /* fragment ucode in RSX memory */
static rsxProgramConst *screen_param;
static u8 texture_unit;
static texture_info tile_texture, font_texture;
static u32 position_offset, texcoord_offset, color_offset;
static scene_ranges ranges;
static f32 screen_uniform[4];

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

/* w * h texels of 128-byte aligned RSX memory for the caller to fill, or NULL after printing why. */
static uint32_t *texture_alloc(texture_info *t, u32 w, u32 h, const char *what) {
  uint32_t *texels = (uint32_t *)rsxMemalign(128, w * h * 4);
  if (texels == NULL) {
    printf("sprites: error out of RSX memory for the %s texture\n", what);
    return NULL;
  }
  if (rsxAddressToOffset(texels, &t->offset) != 0) {
    printf("sprites: error no RSX offset for the %s texture\n", what);
    return NULL;
  }
  t->width = w;
  t->height = h;
  return texels;
}

/* Programs, the screen uniform and the sampler's unit, both textures and the vertices, all once. */
static int sprites_init(void) {
  void *fragment_ucode;
  u32 vertex_size = 0, fragment_size = 0;
  gcmContextData *context = video_context();

  vertex_program = (rsxVertexProgram *)sprite_vpo;
  fragment_program = (rsxFragmentProgram *)sprite_fpo;
  rsxVertexProgramGetUCode(vertex_program, &vertex_ucode, &vertex_size);
  rsxFragmentProgramGetUCode(fragment_program, &fragment_ucode, &fragment_size);
  if (vertex_ucode == NULL || vertex_size == 0) {
    printf("sprites: error no vertex program ucode\n");
    return -1;
  }
  if (fragment_ucode == NULL || fragment_size == 0) {
    printf("sprites: error no fragment program ucode\n");
    return -1;
  }
  void *fragment_buffer = rsxMemalign(64, fragment_size);
  if (fragment_buffer == NULL) {
    printf("sprites: error out of RSX memory for the fragment program\n");
    return -1;
  }
  memcpy(fragment_buffer, fragment_ucode, fragment_size);
  if (rsxAddressToOffset(fragment_buffer, &fragment_offset) != 0) {
    printf("sprites: error no RSX offset for the fragment program\n");
    return -1;
  }

  screen_param = rsxVertexProgramGetConst(vertex_program, "screen");
  if (screen_param == NULL) {
    printf("sprites: error no screen uniform in the vertex program\n");
    return -1;
  }
  rsxProgramAttrib *sampler = rsxFragmentProgramGetAttrib(fragment_program, "texture");
  if (sampler == NULL) {
    printf("sprites: error no texture sampler in the fragment program\n");
    return -1;
  }
  texture_unit = (u8)sampler->index;

  const int32_t w = video_width(), h = video_height();
  if (w < SCENE_BOX_W || h < SCENE_BOX_H) {
    printf("sprites: error screen %dx%d is smaller than the %dx%d scene\n", (int)w, (int)h, SCENE_BOX_W, SCENE_BOX_H);
    return -1;
  }
  /* Pixels to clip space: clip x = x * 2 / W - 1, clip y = 1 - y * 2 / H. */
  screen_uniform[0] = 2.0f / (f32)w;
  screen_uniform[1] = -2.0f / (f32)h;
  screen_uniform[2] = -1.0f;
  screen_uniform[3] = 1.0f;

  uint32_t *tile = texture_alloc(&tile_texture, SCENE_TILE_SIZE, SCENE_TILE_SIZE, "tile");
  if (tile == NULL) return -1;
  scene_tile_fill(tile);
  uint32_t *atlas = texture_alloc(&font_texture, FONT_ATLAS_WIDTH, FONT_ATLAS_HEIGHT, "font");
  if (atlas == NULL) return -1;
  font_atlas_fill(atlas);
  rsxInvalidateTextureCache(context, GCM_INVALIDATE_TEXTURE); /* after the texels are written */

  sprite_vertex *vertices = (sprite_vertex *)rsxMemalign(128, SCENE_MAX_VERTICES * sizeof(sprite_vertex));
  if (vertices == NULL) {
    printf("sprites: error out of RSX memory for the vertices\n");
    return -1;
  }
  if (scene_build(vertices, SCENE_MAX_VERTICES, (w - SCENE_BOX_W) / 2, (h - SCENE_BOX_H) / 2, &ranges) < 0) {
    printf("sprites: error the scene does not fit in %d vertices\n", SCENE_MAX_VERTICES);
    return -1;
  }
  if (rsxAddressToOffset(&vertices[0].x, &position_offset) != 0 ||
      rsxAddressToOffset(&vertices[0].u, &texcoord_offset) != 0 ||
      rsxAddressToOffset(&vertices[0].r, &color_offset) != 0) {
    printf("sprites: error no RSX offset for the vertices\n");
    return -1;
  }
  return 0;
}

/* Binds a texture to the sampler's unit: A8R8G8B8 linear, rsxtest's identity remap and control, nearest sampling,
 * clamped to the edge, no gamma. */
static void set_texture(gcmContextData *context, const texture_info *t) {
  gcmTexture tex;
  memset(&tex, 0, sizeof tex);
  tex.format = GCM_TEXTURE_FORMAT_A8R8G8B8 | GCM_TEXTURE_FORMAT_LIN;
  tex.mipmap = 1;
  tex.dimension = GCM_TEXTURE_DIMS_2D;
  tex.cubemap = GCM_FALSE;
  tex.remap = ((GCM_TEXTURE_REMAP_TYPE_REMAP << GCM_TEXTURE_REMAP_TYPE_B_SHIFT) |
               (GCM_TEXTURE_REMAP_TYPE_REMAP << GCM_TEXTURE_REMAP_TYPE_G_SHIFT) |
               (GCM_TEXTURE_REMAP_TYPE_REMAP << GCM_TEXTURE_REMAP_TYPE_R_SHIFT) |
               (GCM_TEXTURE_REMAP_TYPE_REMAP << GCM_TEXTURE_REMAP_TYPE_A_SHIFT) |
               (GCM_TEXTURE_REMAP_COLOR_B << GCM_TEXTURE_REMAP_COLOR_B_SHIFT) |
               (GCM_TEXTURE_REMAP_COLOR_G << GCM_TEXTURE_REMAP_COLOR_G_SHIFT) |
               (GCM_TEXTURE_REMAP_COLOR_R << GCM_TEXTURE_REMAP_COLOR_R_SHIFT) |
               (GCM_TEXTURE_REMAP_COLOR_A << GCM_TEXTURE_REMAP_COLOR_A_SHIFT));
  tex.width = (u16)t->width;
  tex.height = (u16)t->height;
  tex.depth = 1;
  tex.location = GCM_LOCATION_RSX;
  tex.pitch = t->width * 4;
  tex.offset = t->offset;
  rsxLoadTexture(context, texture_unit, &tex);
  rsxTextureControl(context, texture_unit, GCM_TRUE, 0 << 8, 12 << 8, GCM_TEXTURE_MAX_ANISO_1);
  rsxTextureFilter(context, texture_unit, 0, GCM_TEXTURE_NEAREST, GCM_TEXTURE_NEAREST, GCM_TEXTURE_CONVOLUTION_QUINCUNX);
  rsxTextureWrapMode(context, texture_unit, GCM_TEXTURE_CLAMP_TO_EDGE, GCM_TEXTURE_CLAMP_TO_EDGE,
                     GCM_TEXTURE_CLAMP_TO_EDGE, GCM_TEXTURE_UNSIGNED_REMAP_NORMAL, GCM_TEXTURE_ZFUNC_NEVER, 0);
}

static void draw_frame(void) {
  gcmContextData *context = video_context();
  video_begin_frame();
  video_clear_screen(SCENE_BACKGROUND);
  /* video_begin_frame turns blending off; every sprite blends with its texel and vertex alpha. */
  rsxSetBlendEnable(context, GCM_TRUE);
  rsxSetBlendFunc(context, GCM_SRC_ALPHA, GCM_ONE_MINUS_SRC_ALPHA, GCM_SRC_ALPHA, GCM_ONE_MINUS_SRC_ALPHA);
  rsxSetBlendEquation(context, GCM_FUNC_ADD, GCM_FUNC_ADD);
  /* One 32-byte vertex: position (attribute 0, 2 floats, offset 0), texcoord (attribute 8, 2 floats, offset 8),
   * colour (attribute 3, 4 floats, offset 16); all 32-bit big-endian floats in RSX memory. */
  rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_POS, 0, position_offset, sizeof(sprite_vertex), 2,
                           GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
  rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_TEX0, 0, texcoord_offset, sizeof(sprite_vertex), 2,
                           GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
  rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_COLOR0, 0, color_offset, sizeof(sprite_vertex), 4,
                           GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
  rsxLoadVertexProgram(context, vertex_program, vertex_ucode);
  rsxSetVertexProgramParameter(context, vertex_program, screen_param, screen_uniform);
  rsxLoadFragmentProgramLocation(context, fragment_program, fragment_offset, GCM_LOCATION_RSX);

  set_texture(context, &tile_texture);
  rsxDrawVertexArray(context, GCM_TYPE_TRIANGLES, (u32)ranges.tile_first, (u32)ranges.tile_count);
  set_texture(context, &font_texture);
  rsxDrawVertexArray(context, GCM_TYPE_TRIANGLES, (u32)ranges.text_first, (u32)ranges.text_count);
}

/* Whole microseconds of an average of ticks over n frames, at freq time base ticks per second. */
static unsigned long long average_us(u64 ticks, u64 freq, u32 n) {
  return (unsigned long long)(ticks * 1000000ull / (freq * n));
}

int main(void) {
  uint32_t frames = 0;

  printf("sprites: start\n");
  fflush(stdout);
  if (video_init("sprites") != 0 || sprites_init() != 0) {
    fflush(stdout);
    sysProcessExit(1);
  }
  ioPadInit(PADS);
  sysUtilRegisterCallback(0, sysutil_callback, NULL);

  /* Frame time: from one return of video_flip to the next (the first from the end of setup). CPU time: from the
   * start of a frame to just before video_flip. Both in time base ticks, averaged over each window. */
  const u64 freq = sysGetTimebaseFrequency();
  u64 frame_ticks = 0, cpu_ticks = 0;
  uint32_t window = 0;
  u64 last_flip = __gettime();

  while (running) {
    sysUtilCheckCallback();
    if (start_pressed()) break;
#ifdef SPRITES_TEST_FRAMES
    if (frames >= (uint32_t)(SPRITES_TEST_FRAMES)) break;
#endif
    const u64 frame_start = __gettime();
    draw_frame();
    const u64 cpu_end = __gettime();
    video_flip();
    const u64 now = __gettime();
    frame_ticks += now - last_flip;
    cpu_ticks += cpu_end - frame_start;
    last_flip = now;
    frames++;
    window++;
    if (frames % 60 == 0) {
      printf("sprites: frame %u\n", (unsigned)frames);
      fflush(stdout);
    }
    if (window == SPRITES_TIME_WINDOW) {
#ifdef SPRITES_TEST_FRAMES
      (void)average_us;
      (void)freq;
      printf("sprites: frame time recorded over %u frames\n", (unsigned)window);
#else
      printf("sprites: frame time avg %llu us, cpu avg %llu us over %u frames\n",
             average_us(frame_ticks, freq, window), average_us(cpu_ticks, freq, window), (unsigned)window);
#endif
      fflush(stdout);
      frame_ticks = cpu_ticks = 0;
      window = 0;
    }
  }

  printf("sprites: done after %u frames\n", (unsigned)frames);
  video_finish();
  sysUtilUnregisterCallback(0);
  ioPadEnd();
  fflush(stdout);
  sysProcessExit(0);
  return 0;
}
