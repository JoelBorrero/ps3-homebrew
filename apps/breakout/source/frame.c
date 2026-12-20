/* Showing Switch Breakout's frames with the RSX; see frame.h. Follows Switch Hello's draw.c (025): the sprite
 * shaders are Sprites and Text's (apps/sprites/shaders, compiled by the build with cgcomp), drawn as one quad with
 * the texture as it is (white vertex colour, no blending). FRAME_TEXTURES textures are used in turn, so the PPU
 * never rewrites texels the RSX may still read (video_flip waits only for the previous flip).
 * Byte order: the guest's bytes R, G, B, A are converted by rgba.c into uint32_t texels 0xAARRGGBB, written by the
 * PPU in its own big-endian order, which is A8R8G8B8 as the RSX reads it; vertices are the PPU's own floats. */
#include "frame.h"

#include <stdio.h>
#include <string.h>

#include <ppu-types.h>

#include <rsx/rsx.h>

/* Written by the build (bin2o) after ppu-types.h, whose u8 and u32 they use. */
#include "sprite_fpo.h"
#include "sprite_vpo.h"

#include "engine/sprite.h"
#include "rgba.h"
#include "video.h" /* engine/ps3/video.h */

#define BACKGROUND 0xff000000u /* black, under nothing: the quad covers the screen */
#define PITCH (FRAME_W * 4)

static rsxVertexProgram *vertex_program;
static rsxFragmentProgram *fragment_program;
static void *vertex_ucode;
static u32 fragment_offset;
static rsxProgramConst *screen_param;
static u8 texture_unit;
static uint32_t *texels[FRAME_TEXTURES];
static u32 texture_offset[FRAME_TEXTURES];
static sprite_vertex *quad;
static u32 position_offset, texcoord_offset, color_offset;
/* The 1280x720 virtual screen to clip space, as in draw.c: the viewport maps it to the whole video mode. */
static f32 screen_uniform[4] = {2.0f / FRAME_W, -2.0f / FRAME_H, -1.0f, 1.0f};

static int programs_load(void) {
  void *fragment_ucode;
  u32 vertex_size = 0, fragment_size = 0;
  vertex_program = (rsxVertexProgram *)sprite_vpo;
  fragment_program = (rsxFragmentProgram *)sprite_fpo;
  rsxVertexProgramGetUCode(vertex_program, &vertex_ucode, &vertex_size);
  rsxFragmentProgramGetUCode(fragment_program, &fragment_ucode, &fragment_size);
  if (vertex_ucode == NULL || vertex_size == 0 || fragment_ucode == NULL || fragment_size == 0) {
    printf("breakout: error no ucode in the sprite programs\n");
    return -1;
  }
  void *fragment_buffer = rsxMemalign(64, fragment_size);
  if (fragment_buffer == NULL) {
    printf("breakout: error out of RSX memory for the fragment program\n");
    return -1;
  }
  memcpy(fragment_buffer, fragment_ucode, fragment_size);
  if (rsxAddressToOffset(fragment_buffer, &fragment_offset) != 0) {
    printf("breakout: error no RSX offset for the fragment program\n");
    return -1;
  }
  screen_param = rsxVertexProgramGetConst(vertex_program, "screen");
  if (screen_param == NULL) {
    printf("breakout: error no screen uniform in the sprite vertex program\n");
    return -1;
  }
  rsxProgramAttrib *sampler = rsxFragmentProgramGetAttrib(fragment_program, "texture");
  if (sampler == NULL) {
    printf("breakout: error no texture sampler in the sprite fragment program\n");
    return -1;
  }
  texture_unit = (u8)sampler->index;
  return 0;
}

int frame_init(void) {
  if (programs_load() != 0) return -1;
  for (int i = 0; i < FRAME_TEXTURES; i++) {
    texels[i] = (uint32_t *)rsxMemalign(128, PITCH * FRAME_H);
    if (texels[i] == NULL || rsxAddressToOffset(texels[i], &texture_offset[i]) != 0) {
      printf("breakout: error no RSX memory for the frame textures\n");
      return -1;
    }
    memset(texels[i], 0, PITCH * FRAME_H);
  }
  quad = (sprite_vertex *)rsxMemalign(128, SPRITE_QUAD_VERTICES * sizeof(sprite_vertex));
  if (quad == NULL) {
    printf("breakout: error out of RSX memory for the vertex buffer\n");
    return -1;
  }
  sprite_quad(quad, SPRITE_QUAD_VERTICES, 0.0f, 0.0f, (float)FRAME_W, (float)FRAME_H, 0.0f, 0.0f, 1.0f, 1.0f, NULL);
  if (rsxAddressToOffset(&quad[0].x, &position_offset) != 0 || rsxAddressToOffset(&quad[0].u, &texcoord_offset) != 0 ||
      rsxAddressToOffset(&quad[0].r, &color_offset) != 0) {
    printf("breakout: error no RSX offset for the vertex buffer\n");
    return -1;
  }
  return 0;
}

/* Binds texture i to the sampler's unit: A8R8G8B8 linear (1280x720 is not a power of two), rsxtest's identity
 * remap and control, nearest sampling (the game's pixels are 8x8 blocks), clamped to the edge. */
static void set_texture(gcmContextData *context, int i) {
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
  tex.width = FRAME_W;
  tex.height = FRAME_H;
  tex.depth = 1;
  tex.location = GCM_LOCATION_RSX;
  tex.pitch = PITCH;
  tex.offset = texture_offset[i];
  rsxLoadTexture(context, texture_unit, &tex);
  rsxTextureControl(context, texture_unit, GCM_TRUE, 0 << 8, 12 << 8, GCM_TEXTURE_MAX_ANISO_1);
  rsxTextureFilter(context, texture_unit, 0, GCM_TEXTURE_NEAREST, GCM_TEXTURE_NEAREST, GCM_TEXTURE_CONVOLUTION_QUINCUNX);
  rsxTextureWrapMode(context, texture_unit, GCM_TEXTURE_CLAMP_TO_EDGE, GCM_TEXTURE_CLAMP_TO_EDGE,
                     GCM_TEXTURE_CLAMP_TO_EDGE, GCM_TEXTURE_UNSIGNED_REMAP_NORMAL, GCM_TEXTURE_ZFUNC_NEVER, 0);
}

void frame_convert(const uint8_t *rgba, uint32_t stride, int texture) {
  rgba_to_argb(texels[texture], PITCH, rgba, stride, FRAME_W, FRAME_H);
}

void frame_draw(int texture) {
  gcmContextData *context = video_context();

  video_begin_frame();
  video_clear_screen(BACKGROUND);
  /* One 32-byte sprite vertex: position (attribute 0, 2 floats, offset 0), texcoord (attribute 8, 2 floats, offset
   * 8), colour (attribute 3, 4 floats, offset 16). */
  rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_POS, 0, position_offset, sizeof(sprite_vertex), 2,
                           GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
  rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_TEX0, 0, texcoord_offset, sizeof(sprite_vertex), 2,
                           GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
  rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_COLOR0, 0, color_offset, sizeof(sprite_vertex), 4,
                           GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
  rsxLoadVertexProgram(context, vertex_program, vertex_ucode);
  rsxSetVertexProgramParameter(context, vertex_program, screen_param, screen_uniform);
  rsxLoadFragmentProgramLocation(context, fragment_program, fragment_offset, GCM_LOCATION_RSX);
  set_texture(context, texture);
  rsxInvalidateTextureCache(context, GCM_INVALIDATE_TEXTURE); /* the PPU rewrote this texture's texels */
  rsxInvalidateVertexCache(context);
  rsxDrawVertexArray(context, GCM_TYPE_TRIANGLES, 0, SPRITE_QUAD_VERTICES);
}
