/* 3D Basics: draws a fixed 3D scene through the RSX, a pyramid in front of part of a cube, both lit, with a
 * perspective camera and a depth buffer, on a dark blue background (source/scene.c; shaders/basics3d.vcg and
 * basics3d.fcg, compiled by the build with cgcomp). The models come from source/models.h (models/regenerate.sh,
 * from the project's own cube.gltf and pyramid.gltf through tools/assetc.py). The pyramid is drawn first, so only
 * the depth test keeps the cube from covering it. Prints the frame count to the TTY every 60 frames; exits on START
 * or Quit from the PS button menu. With BASICS3D_TEST_FRAMES=<n> it also stops after n frames (the emulator lane's
 * test build). The depth, matrix and indexed-draw calls follow PSL1GHT's rsxtest sample;
 * tools/basics3d-reference.py draws the expected picture.
 * Byte order: the .pmsh vertex floats and uint16 indices are big-endian, the PPU's and the RSX's order, so they are
 * copied unchanged; matrices and colours are PPU floats, also big-endian. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <ppu-types.h>

#include <io/pad.h>
#include <rsx/rsx.h>
#include <sys/process.h>
#include <sysutil/sysutil.h>

/* Written by the build (bin2o) after ppu-types.h, whose u8 and u32 they use. */
#include "basics3d_fpo.h"
#include "basics3d_vpo.h"

#include "engine/asset.h"
#include "engine/mat4.h"
#include "models.h"
#include "scene.h"
#include "video.h" /* engine/ps3/video.h */

#define PADS 7
#define VERTEX_STRIDE 32 /* .pmsh: position 3, normal 3, UV 2 floats */
#define NORMAL_OFFSET 12

SYS_PROCESS_PARAM(1001, 0x100000)

/* One mesh in RSX memory: vertices, then indices, in one 128-byte aligned block. */
typedef struct {
  u32 vertex_offset, index_offset, index_count;
} gpu_mesh;

static volatile int running = 1;

static rsxVertexProgram *vertex_program;
static rsxFragmentProgram *fragment_program;
static void *vertex_ucode;
static u32 fragment_offset; /* fragment ucode in RSX memory */
static rsxProgramConst *mvp_param, *model_param, *color_param, *light_param;
static gpu_mesh meshes[SCENE_OBJECTS];
static scene_object objects[SCENE_OBJECTS];
static float light[4];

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

/* Opens a .pmsh held in models.h and copies its vertices and indices, unchanged, into RSX memory. */
static int mesh_upload(gpu_mesh *g, const unsigned char *data, unsigned long size, const char *what) {
  asset_mesh m;
  const int rc = asset_mesh_open(data, (size_t)size, &m);
  if (rc != ASSET_OK) {
    printf("basics3d: error the %s mesh does not open (%d)\n", what, rc);
    return -1;
  }
  const u32 vbytes = m.vertex_count * VERTEX_STRIDE, ibytes = m.index_count * 2;
  u8 *block = (u8 *)rsxMemalign(128, vbytes + ibytes);
  if (block == NULL) {
    printf("basics3d: error out of RSX memory for the %s mesh\n", what);
    return -1;
  }
  memcpy(block, m.vertices, vbytes);
  memcpy(block + vbytes, m.indices, ibytes);
  if (rsxAddressToOffset(block, &g->vertex_offset) != 0 || rsxAddressToOffset(block + vbytes, &g->index_offset) != 0) {
    printf("basics3d: error no RSX offset for the %s mesh\n", what);
    return -1;
  }
  g->index_count = m.index_count;
  return 0;
}

static rsxProgramConst *uniform(const char *name) {
  rsxProgramConst *c = rsxVertexProgramGetConst(vertex_program, name);
  if (c == NULL) printf("basics3d: error no %s uniform in the vertex program\n", name);
  return c;
}

/* Programs, uniforms, meshes and the scene's matrices, all once. */
static int basics3d_init(void) {
  void *fragment_ucode;
  u32 vertex_size = 0, fragment_size = 0;

  vertex_program = (rsxVertexProgram *)basics3d_vpo;
  fragment_program = (rsxFragmentProgram *)basics3d_fpo;
  rsxVertexProgramGetUCode(vertex_program, &vertex_ucode, &vertex_size);
  rsxFragmentProgramGetUCode(fragment_program, &fragment_ucode, &fragment_size);
  if (vertex_ucode == NULL || vertex_size == 0) {
    printf("basics3d: error no vertex program ucode\n");
    return -1;
  }
  if (fragment_ucode == NULL || fragment_size == 0) {
    printf("basics3d: error no fragment program ucode\n");
    return -1;
  }
  void *fragment_buffer = rsxMemalign(64, fragment_size);
  if (fragment_buffer == NULL) {
    printf("basics3d: error out of RSX memory for the fragment program\n");
    return -1;
  }
  memcpy(fragment_buffer, fragment_ucode, fragment_size);
  if (rsxAddressToOffset(fragment_buffer, &fragment_offset) != 0) {
    printf("basics3d: error no RSX offset for the fragment program\n");
    return -1;
  }

  if ((mvp_param = uniform("mvp")) == NULL || (model_param = uniform("model")) == NULL ||
      (color_param = uniform("color")) == NULL || (light_param = uniform("light")) == NULL)
    return -1;

  if (mesh_upload(&meshes[SCENE_PYRAMID], pyramid_pmsh, pyramid_pmsh_size, "pyramid") != 0 ||
      mesh_upload(&meshes[SCENE_CUBE], cube_pmsh, cube_pmsh_size, "cube") != 0)
    return -1;

  scene_build((float)video_width() / (float)video_height(), objects);
  scene_light(light);
  return 0;
}

static void draw_frame(void) {
  gcmContextData *context = video_context();
  video_begin_frame();
  video_clear_screen(SCENE_BACKGROUND);
  video_clear_depth();
  /* video_begin_frame turns depth test and write off; this scene uses both. */
  rsxSetDepthTestEnable(context, GCM_TRUE);
  rsxSetDepthFunc(context, GCM_LESS);
  rsxSetDepthWriteEnable(context, GCM_TRUE);
  rsxSetZMinMaxControl(context, GCM_FALSE, GCM_TRUE, GCM_FALSE);
  rsxLoadVertexProgram(context, vertex_program, vertex_ucode);
  rsxLoadFragmentProgramLocation(context, fragment_program, fragment_offset, GCM_LOCATION_RSX);

  for (int i = 0; i < SCENE_OBJECTS; i++) { /* the pyramid, then the cube */
    const gpu_mesh *g = &meshes[i];
    /* Bound again for each mesh: one 32-byte vertex, position (attribute 0, 3 floats, offset 0) and normal
     * (attribute 2, 3 floats, offset 12), big-endian floats in RSX memory. */
    rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_POS, 0, g->vertex_offset, VERTEX_STRIDE, 3,
                             GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
    rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_NORMAL, 0, g->vertex_offset + NORMAL_OFFSET, VERTEX_STRIDE,
                             3, GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
    /* Matrices row-major, 16 floats row by row, for mul(M, v) in the shader. */
    rsxSetVertexProgramParameter(context, vertex_program, mvp_param, objects[i].mvp.m);
    rsxSetVertexProgramParameter(context, vertex_program, model_param, objects[i].model.m);
    rsxSetVertexProgramParameter(context, vertex_program, color_param, objects[i].color);
    rsxSetVertexProgramParameter(context, vertex_program, light_param, light);
    rsxDrawIndexArray(context, GCM_TYPE_TRIANGLES, g->index_offset, g->index_count, GCM_INDEX_TYPE_16B,
                      GCM_LOCATION_RSX);
  }
}

int main(void) {
  uint32_t frames = 0;

  printf("basics3d: start\n");
  fflush(stdout);
  if (video_init("basics3d") != 0 || basics3d_init() != 0) {
    fflush(stdout);
    sysProcessExit(1);
  }
  ioPadInit(PADS);
  sysUtilRegisterCallback(0, sysutil_callback, NULL);

  while (running) {
    sysUtilCheckCallback();
    if (start_pressed()) break;
#ifdef BASICS3D_TEST_FRAMES
    if (frames >= (uint32_t)(BASICS3D_TEST_FRAMES)) break;
#endif
    draw_frame();
    video_flip();
    frames++;
    if (frames % 60 == 0) {
      printf("basics3d: frame %u\n", (unsigned)frames);
      fflush(stdout);
    }
  }

  printf("basics3d: done after %u frames\n", (unsigned)frames);
  video_finish();
  sysUtilUnregisterCallback(0);
  ioPadEnd();
  fflush(stdout);
  sysProcessExit(0);
  return 0;
}
