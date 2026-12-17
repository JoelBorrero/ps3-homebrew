/* Split-Screen: draws one fixed 3D scene (a ring of 16 cubes and pyramids around a cube, source/scene.c) from up to
 * four cameras, one per player's rectangle of the screen (engine/src/viewport.c), with grey dividers between them,
 * and a frame-time counter in the top-left corner of the screen. The lit shaders are 3D Basics' (shaders/lit.vcg,
 * lit.fcg), the counter's are Sprites and Text's (shaders/sprite.vcg, sprite.fcg), all compiled by the build with
 * cgcomp; the models come from source/models.h (models/regenerate.sh). D-pad left and right change the number of
 * viewports (1 to 4, wrapping); START or Quit from the PS button menu exits. Prints the frame count to the TTY every
 * 60 frames and the average frame time every 120 frames. With SPLIT_TEST_FRAMES=<n> it stops after n frames, prints
 * no timing numbers and shows FRAME --.- MS (the emulator lane's test build); SPLIT_TEST_VIEWPORTS=<1-4> sets the
 * starting number of viewports (4 otherwise). tools/split-reference.py draws the expected picture.
 * Byte order: the .pmsh vertex floats and uint16 indices are big-endian, the PPU's and the RSX's order, so they are
 * copied unchanged; matrices, colours, counter vertices and font texels are PPU values, also big-endian. */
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
#include "lit_fpo.h"
#include "lit_vpo.h"
#include "sprite_fpo.h"
#include "sprite_vpo.h"

#include "engine/asset.h"
#include "engine/mat4.h"
#include "engine/sprite.h"
#include "engine/viewport.h"
#include "models.h"
#include "scene.h"
#include "video.h" /* engine/ps3/video.h */

#define PADS 7
#define VERTEX_STRIDE 32 /* .pmsh: position 3, normal 3, UV 2 floats */
#define NORMAL_OFFSET 12
/* Room for 16 characters; also more vertices than any mesh has, so the attributes the counter leaves bound never
 * point past its buffer during the next frame's meshes. */
#define COUNTER_VERTICES (16 * SPRITE_QUAD_VERTICES)
#define COUNTER_BUFFERS 2 /* one per colour buffer */
#define COUNTER_FRAMES 30 /* frames in the counter's average */
#define TIME_WINDOW 120   /* frames per TTY frame-time line */

#ifdef SPLIT_TEST_VIEWPORTS
#define START_VIEWPORTS (SPLIT_TEST_VIEWPORTS)
#else
#define START_VIEWPORTS 4
#endif

SYS_PROCESS_PARAM(1001, 0x100000)

/* One mesh in RSX memory: vertices, then indices, in one 128-byte aligned block. */
typedef struct {
  u32 vertex_offset, index_offset, index_count;
} gpu_mesh;

/* A compiled program pair: vertex ucode in main memory, fragment ucode copied into RSX memory. */
typedef struct {
  rsxVertexProgram *vertex;
  rsxFragmentProgram *fragment;
  void *vertex_ucode;
  u32 fragment_offset;
} programs;

/* One counter vertex buffer in RSX memory and the RSX offsets of its attributes. */
typedef struct {
  sprite_vertex *vertices;
  u32 position_offset, texcoord_offset, color_offset;
  int count;
} counter_buffer;

typedef struct {
  u32 width, height, offset;
} texture_info;

static volatile int running = 1;

static programs lit, sprite;
static rsxProgramConst *mvp_param, *model_param, *color_param, *light_param, *screen_param;
static u8 texture_unit;
static texture_info font_texture;
static counter_buffer counters[COUNTER_BUFFERS];
static gpu_mesh meshes[SCENE_MESHES];
static scene_object objects[SCENE_OBJECTS];
static mat4 mvps[SCENE_PLAYERS][SCENE_OBJECTS];
static viewport_rect rects[VIEWPORT_MAX];
static int viewports;
static float light[4];
static f32 screen_uniform[4];

static void sysutil_callback(u64 status, u64 param, void *usrdata) {
  (void)param;
  (void)usrdata;
  if (status == SYSUTIL_EXIT_GAME) running = 0;
}

/* The buttons held on any connected pad. */
typedef struct {
  int start, left, right;
} buttons;

static buttons read_pads(void) {
  buttons b = {0, 0, 0};
  padInfo info;
  padData data;
  if (ioPadGetInfo(&info) != 0) return b;
  for (int i = 0; i < PADS; i++) {
    if (!info.status[i]) continue;
    if (ioPadGetData((u32)i, &data) != 0) continue;
    b.start |= data.BTN_START != 0;
    b.left |= data.BTN_LEFT != 0;
    b.right |= data.BTN_RIGHT != 0;
  }
  return b;
}

/* Loads a program pair from the embedded .vpo and .fpo, copying the fragment ucode into RSX memory. */
static int programs_load(programs *p, const void *vpo, const void *fpo, const char *what) {
  void *fragment_ucode;
  u32 vertex_size = 0, fragment_size = 0;
  p->vertex = (rsxVertexProgram *)vpo;
  p->fragment = (rsxFragmentProgram *)fpo;
  rsxVertexProgramGetUCode(p->vertex, &p->vertex_ucode, &vertex_size);
  rsxFragmentProgramGetUCode(p->fragment, &fragment_ucode, &fragment_size);
  if (p->vertex_ucode == NULL || vertex_size == 0 || fragment_ucode == NULL || fragment_size == 0) {
    printf("split: error no ucode in the %s programs\n", what);
    return -1;
  }
  void *fragment_buffer = rsxMemalign(64, fragment_size);
  if (fragment_buffer == NULL) {
    printf("split: error out of RSX memory for the %s fragment program\n", what);
    return -1;
  }
  memcpy(fragment_buffer, fragment_ucode, fragment_size);
  if (rsxAddressToOffset(fragment_buffer, &p->fragment_offset) != 0) {
    printf("split: error no RSX offset for the %s fragment program\n", what);
    return -1;
  }
  return 0;
}

static rsxProgramConst *uniform(rsxVertexProgram *program, const char *name) {
  rsxProgramConst *c = rsxVertexProgramGetConst(program, name);
  if (c == NULL) printf("split: error no %s uniform in a vertex program\n", name);
  return c;
}

/* Opens a .pmsh held in models.h and copies its vertices and indices, unchanged, into RSX memory. */
static int mesh_upload(gpu_mesh *g, const unsigned char *data, unsigned long size, const char *what) {
  asset_mesh m;
  const int rc = asset_mesh_open(data, (size_t)size, &m);
  if (rc != ASSET_OK) {
    printf("split: error the %s mesh does not open (%d)\n", what, rc);
    return -1;
  }
  if (m.vertex_count > COUNTER_VERTICES) {
    printf("split: error the %s mesh has more vertices than a counter buffer\n", what);
    return -1;
  }
  const u32 vbytes = m.vertex_count * VERTEX_STRIDE, ibytes = m.index_count * 2;
  u8 *block = (u8 *)rsxMemalign(128, vbytes + ibytes);
  if (block == NULL) {
    printf("split: error out of RSX memory for the %s mesh\n", what);
    return -1;
  }
  memcpy(block, m.vertices, vbytes);
  memcpy(block + vbytes, m.indices, ibytes);
  if (rsxAddressToOffset(block, &g->vertex_offset) != 0 || rsxAddressToOffset(block + vbytes, &g->index_offset) != 0) {
    printf("split: error no RSX offset for the %s mesh\n", what);
    return -1;
  }
  g->index_count = m.index_count;
  return 0;
}

/* The font atlas and the counter's vertex buffers, in RSX memory. */
static int counter_init(void) {
  rsxProgramAttrib *sampler = rsxFragmentProgramGetAttrib(sprite.fragment, "texture");
  if (sampler == NULL) {
    printf("split: error no texture sampler in the sprite fragment program\n");
    return -1;
  }
  texture_unit = (u8)sampler->index;
  uint32_t *atlas = (uint32_t *)rsxMemalign(128, FONT_ATLAS_WIDTH * FONT_ATLAS_HEIGHT * 4);
  if (atlas == NULL || rsxAddressToOffset(atlas, &font_texture.offset) != 0) {
    printf("split: error no RSX memory for the font texture\n");
    return -1;
  }
  font_texture.width = FONT_ATLAS_WIDTH;
  font_texture.height = FONT_ATLAS_HEIGHT;
  font_atlas_fill(atlas);
  rsxInvalidateTextureCache(video_context(), GCM_INVALIDATE_TEXTURE); /* after the texels are written */

  for (int i = 0; i < COUNTER_BUFFERS; i++) {
    counter_buffer *c = &counters[i];
    c->vertices = (sprite_vertex *)rsxMemalign(128, COUNTER_VERTICES * sizeof(sprite_vertex));
    if (c->vertices == NULL) {
      printf("split: error out of RSX memory for the counter\n");
      return -1;
    }
    memset(c->vertices, 0, COUNTER_VERTICES * sizeof(sprite_vertex));
    if (rsxAddressToOffset(&c->vertices[0].x, &c->position_offset) != 0 ||
        rsxAddressToOffset(&c->vertices[0].u, &c->texcoord_offset) != 0 ||
        rsxAddressToOffset(&c->vertices[0].r, &c->color_offset) != 0) {
      printf("split: error no RSX offset for the counter\n");
      return -1;
    }
    c->count = 0;
  }

  /* Pixels to clip space: clip x = x * 2 / W - 1, clip y = 1 - y * 2 / H. */
  screen_uniform[0] = 2.0f / (f32)video_width();
  screen_uniform[1] = -2.0f / (f32)video_height();
  screen_uniform[2] = -1.0f;
  screen_uniform[3] = 1.0f;
  return 0;
}

/* Lays out the rectangles of n players and every object's projection * view * model for each of them. */
static int set_viewports(int n) {
  if (viewport_layout(n, video_width(), video_height(), SCENE_GAP, rects) != n) {
    printf("split: error no layout for %d viewports at %dx%d\n", n, (int)video_width(), (int)video_height());
    return -1;
  }
  for (int p = 0; p < n; p++) {
    const mat4 view_proj = scene_camera(p, viewport_aspect(&rects[p]));
    for (int i = 0; i < SCENE_OBJECTS; i++) mvps[p][i] = mat4_mul(view_proj, objects[i].model);
  }
  viewports = n;
  printf("split: viewports %d\n", n);
  fflush(stdout);
  return 0;
}

/* Programs, uniforms, meshes, the counter and the scene, all once. Meshes first, so that the counter's buffers
 * follow them in RSX memory. */
static int split_init(void) {
  if (programs_load(&lit, lit_vpo, lit_fpo, "lit") != 0 || programs_load(&sprite, sprite_vpo, sprite_fpo, "sprite") != 0)
    return -1;
  if ((mvp_param = uniform(lit.vertex, "mvp")) == NULL || (model_param = uniform(lit.vertex, "model")) == NULL ||
      (color_param = uniform(lit.vertex, "color")) == NULL || (light_param = uniform(lit.vertex, "light")) == NULL ||
      (screen_param = uniform(sprite.vertex, "screen")) == NULL)
    return -1;
  if (mesh_upload(&meshes[SCENE_MESH_CUBE], cube_pmsh, cube_pmsh_size, "cube") != 0 ||
      mesh_upload(&meshes[SCENE_MESH_PYRAMID], pyramid_pmsh, pyramid_pmsh_size, "pyramid") != 0)
    return -1;
  if (counter_init() != 0) return -1;
  scene_build(objects);
  scene_light(light);
  return 0;
}

/* Binds the font texture to the sampler's unit: A8R8G8B8 linear, rsxtest's identity remap and control, nearest
 * sampling, clamped to the edge (as Sprites and Text does). */
static void set_font_texture(gcmContextData *context) {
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
  tex.width = (u16)font_texture.width;
  tex.height = (u16)font_texture.height;
  tex.depth = 1;
  tex.location = GCM_LOCATION_RSX;
  tex.pitch = font_texture.width * 4;
  tex.offset = font_texture.offset;
  rsxLoadTexture(context, texture_unit, &tex);
  rsxTextureControl(context, texture_unit, GCM_TRUE, 0 << 8, 12 << 8, GCM_TEXTURE_MAX_ANISO_1);
  rsxTextureFilter(context, texture_unit, 0, GCM_TEXTURE_NEAREST, GCM_TEXTURE_NEAREST, GCM_TEXTURE_CONVOLUTION_QUINCUNX);
  rsxTextureWrapMode(context, texture_unit, GCM_TEXTURE_CLAMP_TO_EDGE, GCM_TEXTURE_CLAMP_TO_EDGE,
                     GCM_TEXTURE_CLAMP_TO_EDGE, GCM_TEXTURE_UNSIGNED_REMAP_NORMAL, GCM_TEXTURE_ZFUNC_NEVER, 0);
}

/* The dividers between the rectangles and, with 3 players, the empty bottom-right quadrant, all in grey. */
static void draw_dividers(void) {
  const int32_t w = video_width(), h = video_height();
  if (viewports >= 2) video_clear_rect(0, rects[0].h, w, SCENE_GAP, SCENE_DIVIDER);
  if (viewports >= 3) video_clear_rect(rects[0].w, 0, SCENE_GAP, h, SCENE_DIVIDER);
  if (viewports == 3) video_clear_rect(rects[1].x, rects[2].y, w - rects[1].x, h - rects[2].y, SCENE_DIVIDER);
}

/* One frame, in the order of the plan: clears; the lit pass, one viewport per player; back to the whole screen;
 * the dividers; the counter. The counter's text goes into the buffer of this frame's colour buffer, which the RSX
 * finished reading two frames ago (video_flip waits for the previous flip). */
static void draw_frame(const char *text, int buffer) {
  gcmContextData *context = video_context();
  counter_buffer *counter = &counters[buffer];
  static const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
  const int n = text_layout(counter->vertices, COUNTER_VERTICES, text, (float)SCENE_COUNTER_X,
                            (float)SCENE_COUNTER_Y, SCENE_COUNTER_SCALE, white);
  counter->count = n < 0 ? 0 : n;

  /* 1. The whole screen: colour and depth. */
  video_begin_frame();
  video_clear_screen(SCENE_BACKGROUND);
  video_clear_depth();

  /* 2. Depth test and write on (video_begin_frame turns them off); the lit programs. */
  rsxSetDepthTestEnable(context, GCM_TRUE);
  rsxSetDepthFunc(context, GCM_LESS);
  rsxSetDepthWriteEnable(context, GCM_TRUE);
  rsxSetZMinMaxControl(context, GCM_FALSE, GCM_TRUE, GCM_FALSE);
  rsxLoadVertexProgram(context, lit.vertex, lit.vertex_ucode);
  rsxLoadFragmentProgramLocation(context, lit.fragment, lit.fragment_offset, GCM_LOCATION_RSX);
  rsxSetVertexProgramParameter(context, lit.vertex, light_param, light);

  /* 3. Each player's rectangle: viewport and scissor, then every object with that player's camera. */
  for (int p = 0; p < viewports; p++) {
    video_set_viewport(rects[p].x, rects[p].y, rects[p].w, rects[p].h);
    for (int i = 0; i < SCENE_OBJECTS; i++) {
      const gpu_mesh *g = &meshes[objects[i].mesh];
      /* Bound for each mesh: one 32-byte vertex, position (attribute 0, 3 floats, offset 0) and normal (attribute
       * 2, 3 floats, offset 12), big-endian floats in RSX memory. */
      rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_POS, 0, g->vertex_offset, VERTEX_STRIDE, 3,
                               GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
      rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_NORMAL, 0, g->vertex_offset + NORMAL_OFFSET, VERTEX_STRIDE,
                               3, GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
      /* Matrices row-major, 16 floats row by row, for mul(M, v) in the shader. */
      rsxSetVertexProgramParameter(context, lit.vertex, mvp_param, mvps[p][i].m);
      rsxSetVertexProgramParameter(context, lit.vertex, model_param, objects[i].model.m);
      rsxSetVertexProgramParameter(context, lit.vertex, color_param, objects[i].color);
      rsxDrawIndexArray(context, GCM_TYPE_TRIANGLES, g->index_offset, g->index_count, GCM_INDEX_TYPE_16B,
                        GCM_LOCATION_RSX);
    }
  }

  /* 4. The whole screen again, as video_begin_frame set it. */
  video_reset_viewport();

  /* 5. Dividers and the empty quadrant. */
  draw_dividers();

  /* 6. The counter: depth off, blending on, the sprite programs, texture and attributes. */
  rsxSetDepthTestEnable(context, GCM_FALSE);
  rsxSetDepthWriteEnable(context, GCM_FALSE);
  rsxSetBlendEnable(context, GCM_TRUE);
  rsxSetBlendFunc(context, GCM_SRC_ALPHA, GCM_ONE_MINUS_SRC_ALPHA, GCM_SRC_ALPHA, GCM_ONE_MINUS_SRC_ALPHA);
  rsxSetBlendEquation(context, GCM_FUNC_ADD, GCM_FUNC_ADD);
  /* One 32-byte sprite vertex: position (attribute 0, 2 floats, offset 0), texcoord (attribute 8, 2 floats, offset
   * 8), colour (attribute 3, 4 floats, offset 16). The normal (attribute 2), unused by the sprite program, is moved
   * off the last mesh onto the counter's own vertices, so nothing is fetched past the end of a buffer. */
  rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_POS, 0, counter->position_offset, sizeof(sprite_vertex), 2,
                           GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
  rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_NORMAL, 0, counter->position_offset, sizeof(sprite_vertex), 3,
                           GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
  rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_TEX0, 0, counter->texcoord_offset, sizeof(sprite_vertex), 2,
                           GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
  rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_COLOR0, 0, counter->color_offset, sizeof(sprite_vertex), 4,
                           GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
  rsxLoadVertexProgram(context, sprite.vertex, sprite.vertex_ucode);
  rsxSetVertexProgramParameter(context, sprite.vertex, screen_param, screen_uniform);
  rsxLoadFragmentProgramLocation(context, sprite.fragment, sprite.fragment_offset, GCM_LOCATION_RSX);
  set_font_texture(context);
  rsxInvalidateVertexCache(context); /* the PPU rewrote this buffer's vertices */
  if (counter->count > 0) rsxDrawVertexArray(context, GCM_TYPE_TRIANGLES, 0, (u32)counter->count);
}

/* "FRAME 16.7 MS": the average of the last n frame times in ms, one decimal, at most 99.9. */
static void counter_text(char *out, size_t size, u64 ticks, u64 freq, u32 n) {
#ifdef SPLIT_TEST_FRAMES
  (void)ticks;
  (void)freq;
  (void)n;
  snprintf(out, size, "FRAME --.- MS");
#else
  if (n == 0) {
    snprintf(out, size, "FRAME --.- MS");
    return;
  }
  unsigned long long tenths = (ticks * 10000ull + freq * n / 2) / (freq * n);
  if (tenths > 999) tenths = 999;
  snprintf(out, size, "FRAME %llu.%llu MS", tenths / 10, tenths % 10);
#endif
}

int main(void) {
  uint32_t frames = 0;

  printf("split: start\n");
  fflush(stdout);
  if (video_init("split") != 0 || split_init() != 0 || set_viewports(START_VIEWPORTS) != 0) {
    fflush(stdout);
    sysProcessExit(1);
  }
  ioPadInit(PADS);
  sysUtilRegisterCallback(0, sysutil_callback, NULL);

  /* Frame time: from one return of video_flip to the next (the first from the end of setup), in time base ticks,
   * as Sprites and Text measures it. The counter averages the last COUNTER_FRAMES frames; the TTY line averages
   * each window of TIME_WINDOW frames. */
  const u64 freq = sysGetTimebaseFrequency();
  u64 recent[COUNTER_FRAMES] = {0}, recent_sum = 0, window_ticks = 0;
  uint32_t recent_count = 0, window = 0;
  u64 last_flip = __gettime();
  buttons held = read_pads();
  char text[32];

  while (running) {
    sysUtilCheckCallback();
    const buttons now_held = read_pads();
    if (now_held.start) break;
    /* On the press only: a button that was up and is now down. */
    if ((now_held.right && !held.right) || (now_held.left && !held.left)) {
      const int step = now_held.right && !held.right ? 1 : SCENE_PLAYERS - 1;
      if (set_viewports((viewports - 1 + step) % SCENE_PLAYERS + 1) != 0) break;
    }
    held = now_held;
#ifdef SPLIT_TEST_FRAMES
    if (frames >= (uint32_t)(SPLIT_TEST_FRAMES)) break;
#endif
    counter_text(text, sizeof text, recent_sum, freq, recent_count);
    draw_frame(text, (int)(frames % COUNTER_BUFFERS));
    video_flip();
    const u64 now = __gettime(), ticks = now - last_flip;
    last_flip = now;
    const uint32_t slot = frames % COUNTER_FRAMES;
    if (recent_count == COUNTER_FRAMES) recent_sum -= recent[slot];
    else recent_count++;
    recent[slot] = ticks;
    recent_sum += ticks;
    window_ticks += ticks;
    frames++;
    window++;
    if (frames % 60 == 0) {
      printf("split: frame %u\n", (unsigned)frames);
      fflush(stdout);
    }
    if (window == TIME_WINDOW) {
#ifndef SPLIT_TEST_FRAMES
      printf("split: frame time avg %llu us over %u frames\n",
             (unsigned long long)(window_ticks * 1000000ull / (freq * window)), (unsigned)window);
      fflush(stdout);
#endif
      window_ticks = 0;
      window = 0;
    }
  }

  printf("split: done after %u frames\n", (unsigned)frames);
  video_finish();
  sysUtilUnregisterCallback(0);
  ioPadEnd();
  fflush(stdout);
  sysProcessExit(0);
  return 0;
}
