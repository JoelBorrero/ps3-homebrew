/* Drawing Switch Hello's text console with the RSX; see draw.h. Follows Split-Screen's frame counter (016): the
 * sprite shaders are Sprites and Text's (apps/sprites/shaders, compiled by the build with cgcomp), the font atlas is
 * uploaded to RSX memory once, and DRAW_BUFFERS vertex buffers are used in turn, so the PPU never rewrites vertices
 * the RSX may still read (video_flip waits only for the previous flip).
 * Byte order: vertices are floats and atlas texels uint32_t 0xAARRGGBB, written by the PPU in its own big-endian
 * order, which the RSX reads; nothing is swapped. */
#include "draw.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <ppu-types.h>

#include <rsx/rsx.h>

/* Written by the build (bin2o) after ppu-types.h, whose u8 and u32 they use. */
#include "sprite_fpo.h"
#include "sprite_vpo.h"

#include "engine/sprite.h"
#include "video.h" /* engine/ps3/video.h */

#define BACKGROUND 0xff000000u /* black */
#define CELL (8 * DRAW_SCALE)
#define BUFFER_VERTICES (CONSOLE_COLS * CONSOLE_ROWS * SPRITE_QUAD_VERTICES) /* 21,600: a full grid */

/* One vertex buffer in RSX memory and the RSX offsets of its attributes. */
typedef struct {
  sprite_vertex *vertices;
  u32 position_offset, texcoord_offset, color_offset;
} vertex_buffer;

static rsxVertexProgram *vertex_program;
static rsxFragmentProgram *fragment_program;
static void *vertex_ucode;
static u32 fragment_offset;
static rsxProgramConst *screen_param;
static u8 texture_unit;
static u32 font_offset;
static vertex_buffer buffers[DRAW_BUFFERS];
/* The 1280x720 virtual screen to clip space: clip x = x * 2 / 1280 - 1, clip y = 1 - y * 2 / 720. The viewport
 * (video_begin_frame: the whole screen) maps clip space to the video mode, whatever its size. */
static f32 screen_uniform[4] = {2.0f / DRAW_SCREEN_W, -2.0f / DRAW_SCREEN_H, -1.0f, 1.0f};

static int programs_load(void) {
  void *fragment_ucode;
  u32 vertex_size = 0, fragment_size = 0;
  vertex_program = (rsxVertexProgram *)sprite_vpo;
  fragment_program = (rsxFragmentProgram *)sprite_fpo;
  rsxVertexProgramGetUCode(vertex_program, &vertex_ucode, &vertex_size);
  rsxFragmentProgramGetUCode(fragment_program, &fragment_ucode, &fragment_size);
  if (vertex_ucode == NULL || vertex_size == 0 || fragment_ucode == NULL || fragment_size == 0) {
    printf("nxhello: error no ucode in the sprite programs\n");
    return -1;
  }
  void *fragment_buffer = rsxMemalign(64, fragment_size);
  if (fragment_buffer == NULL) {
    printf("nxhello: error out of RSX memory for the fragment program\n");
    return -1;
  }
  memcpy(fragment_buffer, fragment_ucode, fragment_size);
  if (rsxAddressToOffset(fragment_buffer, &fragment_offset) != 0) {
    printf("nxhello: error no RSX offset for the fragment program\n");
    return -1;
  }
  screen_param = rsxVertexProgramGetConst(vertex_program, "screen");
  if (screen_param == NULL) {
    printf("nxhello: error no screen uniform in the sprite vertex program\n");
    return -1;
  }
  rsxProgramAttrib *sampler = rsxFragmentProgramGetAttrib(fragment_program, "texture");
  if (sampler == NULL) {
    printf("nxhello: error no texture sampler in the sprite fragment program\n");
    return -1;
  }
  texture_unit = (u8)sampler->index;
  return 0;
}

int draw_init(void) {
  if (programs_load() != 0) return -1;

  uint32_t *atlas = (uint32_t *)rsxMemalign(128, FONT_ATLAS_WIDTH * FONT_ATLAS_HEIGHT * 4);
  if (atlas == NULL || rsxAddressToOffset(atlas, &font_offset) != 0) {
    printf("nxhello: error no RSX memory for the font texture\n");
    return -1;
  }
  font_atlas_fill(atlas);
  rsxInvalidateTextureCache(video_context(), GCM_INVALIDATE_TEXTURE); /* after the texels are written */

  for (int i = 0; i < DRAW_BUFFERS; i++) {
    vertex_buffer *b = &buffers[i];
    b->vertices = (sprite_vertex *)rsxMemalign(128, BUFFER_VERTICES * sizeof(sprite_vertex));
    if (b->vertices == NULL) {
      printf("nxhello: error out of RSX memory for the vertex buffers\n");
      return -1;
    }
    memset(b->vertices, 0, BUFFER_VERTICES * sizeof(sprite_vertex));
    if (rsxAddressToOffset(&b->vertices[0].x, &b->position_offset) != 0 ||
        rsxAddressToOffset(&b->vertices[0].u, &b->texcoord_offset) != 0 ||
        rsxAddressToOffset(&b->vertices[0].r, &b->color_offset) != 0) {
      printf("nxhello: error no RSX offset for the vertex buffers\n");
      return -1;
    }
  }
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
  tex.width = FONT_ATLAS_WIDTH;
  tex.height = FONT_ATLAS_HEIGHT;
  tex.depth = 1;
  tex.location = GCM_LOCATION_RSX;
  tex.pitch = FONT_ATLAS_WIDTH * 4;
  tex.offset = font_offset;
  rsxLoadTexture(context, texture_unit, &tex);
  rsxTextureControl(context, texture_unit, GCM_TRUE, 0 << 8, 12 << 8, GCM_TEXTURE_MAX_ANISO_1);
  rsxTextureFilter(context, texture_unit, 0, GCM_TEXTURE_NEAREST, GCM_TEXTURE_NEAREST, GCM_TEXTURE_CONVOLUTION_QUINCUNX);
  rsxTextureWrapMode(context, texture_unit, GCM_TEXTURE_CLAMP_TO_EDGE, GCM_TEXTURE_CLAMP_TO_EDGE,
                     GCM_TEXTURE_CLAMP_TO_EDGE, GCM_TEXTURE_UNSIGNED_REMAP_NORMAL, GCM_TEXTURE_ZFUNC_NEVER, 0);
}

void draw_console(const console *c, int buffer) {
  static const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
  gcmContextData *context = video_context();
  vertex_buffer *b = &buffers[buffer];
  int count = 0;

  /* One text_layout call per row: the row's 80 characters at (0, row * 16), scale 2. Spaces write nothing, and the
   * console holds only printable ASCII, so a row never needs more than 80 quads. */
  for (int r = 0; r < CONSOLE_ROWS; r++) {
    const int n = text_layout(b->vertices + count, BUFFER_VERTICES - count, console_row(c, r), 0.0f,
                              (float)(r * CELL), DRAW_SCALE, white);
    if (n > 0) count += n;
  }

  video_begin_frame();
  video_clear_screen(BACKGROUND);
  if (count == 0) return;

  rsxSetBlendEnable(context, GCM_TRUE);
  rsxSetBlendFunc(context, GCM_SRC_ALPHA, GCM_ONE_MINUS_SRC_ALPHA, GCM_SRC_ALPHA, GCM_ONE_MINUS_SRC_ALPHA);
  rsxSetBlendEquation(context, GCM_FUNC_ADD, GCM_FUNC_ADD);
  /* One 32-byte sprite vertex: position (attribute 0, 2 floats, offset 0), texcoord (attribute 8, 2 floats, offset
   * 8), colour (attribute 3, 4 floats, offset 16). */
  rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_POS, 0, b->position_offset, sizeof(sprite_vertex), 2,
                           GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
  rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_TEX0, 0, b->texcoord_offset, sizeof(sprite_vertex), 2,
                           GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
  rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_COLOR0, 0, b->color_offset, sizeof(sprite_vertex), 4,
                           GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
  rsxLoadVertexProgram(context, vertex_program, vertex_ucode);
  rsxSetVertexProgramParameter(context, vertex_program, screen_param, screen_uniform);
  rsxLoadFragmentProgramLocation(context, fragment_program, fragment_offset, GCM_LOCATION_RSX);
  set_font_texture(context);
  rsxInvalidateVertexCache(context); /* the PPU rewrote this buffer's vertices */
  rsxDrawVertexArray(context, GCM_TYPE_TRIANGLES, 0, (u32)count);
}
