/* First Triangle: draws one triangle with a red, a green and a blue corner, its colours blended across it, on a
 * dark blue background, through the RSX's shader pipeline (shaders/triangle.vcg and triangle.fcg, compiled by the
 * build with cgcomp). Prints the frame count to the TTY every 60 frames and exits on START or Quit from the PS
 * button menu. With TRIANGLE_TEST_FRAMES=<n> it also stops after n frames (the emulator lane's test build).
 * The shader calls follow PSL1GHT's rsxtest sample; tools/triangle-reference.py draws the expected picture.
 * Byte order: the vertex floats are written by the PPU and read by the RSX, both big-endian, so they are stored
 * as plain floats and nothing is swapped. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <ppu-types.h>

#include <io/pad.h>
#include <rsx/rsx.h>
#include <sys/process.h>
#include <sysutil/sysutil.h>

/* Written by the build (bin2o) after ppu-types.h, whose u8 and u32 they use. */
#include "triangle_fpo.h"
#include "triangle_vpo.h"

#include "video.h" /* engine/ps3/video.h */

#define BACKGROUND 0xff102040u /* dark blue, as in Hello PS3 */
#define PADS 7
#define VERTEX_COUNT 3

SYS_PROCESS_PARAM(1001, 0x100000)

/* One vertex: position x, y, z in clip space (w = 1 is added by the vertex shader) and colour R, G, B, A from 0 to
 * 1. 28 bytes, the stride. All 32-bit floats in the PPU's big-endian order, the order the RSX reads them in. */
typedef struct {
  float pos[3];
  float color[4];
} vertex;

static const vertex triangle[VERTEX_COUNT] = {
    {{0.0f, 0.6f, 0.0f}, {1.0f, 0.0f, 0.0f, 1.0f}},   /* top: red */
    {{-0.6f, -0.6f, 0.0f}, {0.0f, 1.0f, 0.0f, 1.0f}}, /* bottom left: green */
    {{0.6f, -0.6f, 0.0f}, {0.0f, 0.0f, 1.0f, 1.0f}},  /* bottom right: blue */
};

static volatile int running = 1;

static rsxVertexProgram *vertex_program;
static rsxFragmentProgram *fragment_program;
static void *vertex_ucode;
static u32 fragment_offset; /* fragment ucode in RSX memory */
static u32 position_offset, color_offset;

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

/* Shader ucode from the embedded programs, the fragment ucode copied to RSX memory (the RSX runs it from there),
 * and the vertices written once to RSX memory. */
static int triangle_init(void) {
  void *fragment_ucode;
  u32 vertex_size = 0, fragment_size = 0;

  vertex_program = (rsxVertexProgram *)triangle_vpo;
  fragment_program = (rsxFragmentProgram *)triangle_fpo;
  rsxVertexProgramGetUCode(vertex_program, &vertex_ucode, &vertex_size);
  rsxFragmentProgramGetUCode(fragment_program, &fragment_ucode, &fragment_size);
  if (vertex_ucode == NULL || vertex_size == 0) {
    printf("triangle: error no vertex program ucode\n");
    return -1;
  }
  if (fragment_ucode == NULL || fragment_size == 0) {
    printf("triangle: error no fragment program ucode\n");
    return -1;
  }

  void *fragment_buffer = rsxMemalign(64, fragment_size);
  if (fragment_buffer == NULL) {
    printf("triangle: error out of RSX memory for the fragment program\n");
    return -1;
  }
  memcpy(fragment_buffer, fragment_ucode, fragment_size);
  if (rsxAddressToOffset(fragment_buffer, &fragment_offset) != 0) {
    printf("triangle: error no RSX offset for the fragment program\n");
    return -1;
  }

  vertex *vertices = (vertex *)rsxMemalign(128, sizeof triangle);
  if (vertices == NULL) {
    printf("triangle: error out of RSX memory for the vertices\n");
    return -1;
  }
  memcpy(vertices, triangle, sizeof triangle); /* big-endian floats, copied as they are */
  if (rsxAddressToOffset(vertices[0].pos, &position_offset) != 0 ||
      rsxAddressToOffset(vertices[0].color, &color_offset) != 0) {
    printf("triangle: error no RSX offset for the vertices\n");
    return -1;
  }
  return 0;
}

static void draw_frame(void) {
  gcmContextData *context = video_context();
  video_begin_frame();
  video_clear_screen(BACKGROUND);
  /* Attribute 0 (POSITION in the vertex shader): 3 floats; attribute 3 (COLOR): 4 floats; both 32-bit big-endian,
   * stride 28 bytes, in RSX memory. */
  rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_POS, 0, position_offset, sizeof(vertex), 3,
                           GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
  rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_COLOR0, 0, color_offset, sizeof(vertex), 4,
                           GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
  rsxLoadVertexProgram(context, vertex_program, vertex_ucode);
  rsxLoadFragmentProgramLocation(context, fragment_program, fragment_offset, GCM_LOCATION_RSX);
  rsxDrawVertexArray(context, GCM_TYPE_TRIANGLES, 0, VERTEX_COUNT);
}

int main(void) {
  uint32_t frames = 0;

  printf("triangle: start\n");
  fflush(stdout);
  if (video_init("triangle") != 0 || triangle_init() != 0) {
    fflush(stdout);
    sysProcessExit(1);
  }
  ioPadInit(PADS);
  sysUtilRegisterCallback(0, sysutil_callback, NULL);

  while (running) {
    sysUtilCheckCallback();
    if (start_pressed()) break;
#ifdef TRIANGLE_TEST_FRAMES
    if (frames >= (uint32_t)(TRIANGLE_TEST_FRAMES)) break;
#endif
    draw_frame();
    video_flip();
    frames++;
    if (frames % 60 == 0) {
      printf("triangle: frame %u\n", (unsigned)frames);
      fflush(stdout);
    }
  }

  printf("triangle: done after %u frames\n", (unsigned)frames);
  video_finish();
  sysUtilUnregisterCallback(0);
  ioPadEnd();
  fflush(stdout);
  sysProcessExit(0);
  return 0;
}
