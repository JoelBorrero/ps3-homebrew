/* Input and Sound: shows four pads in four panels (the 4-viewport layout of engine/src/viewport.c, used only for
 * positions, with grey dividers) and plays a sound effect on a button. Each panel shows P<n> and CONNECTED or
 * NO PAD, the left and right stick values, the names of the held buttons, and a 16x16 square that the D-pad and the
 * left stick move. The top line shows the logic steps since start and the frame time. Text is drawn with Sprites and
 * Text's code (engine/src/sprite.c, the 8x8 font, shaders/sprite.vcg and sprite.fcg compiled with cgcomp); the
 * squares, the background and the dividers are rectangle clears.
 * Logic runs in a 60 Hz fixed step (engine/src/fixedstep.c, at most 5 steps a frame); pads are read once a frame
 * (engine/ps3/extra/pad.c) and their presses wait in the pending masks until a step takes them (engine/src/input.c).
 * X plays a high blip and O a low one (engine/src/mixer.c's synth_blip, made at start), panned by player, through
 * the audio port (engine/ps3/extra/audio.c). SELECT and START held together on any pad, or Quit from the PS button
 * menu, exits.
 * TTY: input: start; input: audio port open (or the error line); input: pads <n> when the number of connected pads
 * changes; input: frame <n> every 60 frames; every 600 frames input: ticks <t> frames <f> dropped <d> and, with the
 * port open, input: audio underruns <n>; input: sound <player> <x|o> per sound; input: done after <n> frames.
 * With INPUT_TEST_FRAMES=<n> (the emulator lane's test build) it stops after n frames, prints no pad, tick, timing
 * or sound-per-button lines, shows TICKS -- and FRAME --.- MS, and never opens the audio port: the mixer renders
 * into a 16-block buffer in RAM through audio_ring_due with a read index that advances 3 blocks a frame. It plays
 * the high blip at frame 30 (input: sound played) and ends input: done after <n> frames, sound finished (or sound
 * not finished).
 * Byte order: vertices, texels and audio floats are PPU values, big-endian, the order the RSX and the audio port
 * read; nothing is swapped. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <ppu-asm.h>
#include <ppu-types.h>

#include <rsx/rsx.h>
#include <sys/process.h>
#include <sys/systime.h>
#include <sysutil/sysutil.h>

/* Written by the build (bin2o) after ppu-types.h, whose u8 and u32 they use. */
#include "sprite_fpo.h"
#include "sprite_vpo.h"

#include "audio.h" /* engine/ps3/extra/audio.h */
#include "engine/fixedstep.h"
#include "engine/input.h"
#include "engine/mixer.h"
#include "engine/sprite.h"
#include "engine/viewport.h"
#include "pad.h"   /* engine/ps3/extra/pad.h */
#include "video.h" /* engine/ps3/video.h */

#define TEXT_CHARS 640 /* more than the top line and four panels ever show */
#define TEXT_VERTICES (TEXT_CHARS * SPRITE_QUAD_VERTICES)
#define TEXT_BUFFERS 2 /* one per colour buffer */
#define TEXT_SCALE 2
#define LINE_CHARS 36 /* button names per panel line: 36 characters of 16 pixels fit a 638-pixel panel */
#define GAP 4
#define SQUARE 16
#define STEP_MILLI 4000 /* 4 pixels per logic step, in thousandths of a pixel */
#define LOGIC_HZ 60
#define MAX_STEPS 5
#define COUNTER_FRAMES 30 /* frames in the counter's average */
#define BACKGROUND 0xff182030u
#define DIVIDER 0xff808080u
#define RATE AUDIO_RATE
#define BLIP_X_SAMPLES (RATE * 15 / 100) /* 0.15 s, 880 to 440 Hz */
#define BLIP_O_SAMPLES (RATE * 25 / 100) /* 0.25 s, 220 to 110 Hz */
#define SOUND_GAIN 160
#define SIM_BLOCKS 16
#define SIM_LEAD 14
#define SIM_ADVANCE 3 /* blocks the simulated reader moves per frame: 16 ms of 48 kHz audio */
#define SOUND_FRAME 30

SYS_PROCESS_PARAM(1001, 0x100000)

/* A compiled program pair: vertex ucode in main memory, fragment ucode copied into RSX memory. */
typedef struct {
  rsxVertexProgram *vertex;
  rsxFragmentProgram *fragment;
  void *vertex_ucode;
  u32 fragment_offset;
} programs;

/* One text vertex buffer in RSX memory and the RSX offsets of its attributes. */
typedef struct {
  sprite_vertex *vertices;
  u32 position_offset, texcoord_offset, color_offset;
  int count;
} text_buffer;

typedef struct {
  u32 width, height, offset;
} texture_info;

static volatile int running = 1;

static programs sprite;
static rsxProgramConst *screen_param;
static u8 texture_unit;
static texture_info font_texture;
static text_buffer texts[TEXT_BUFFERS];
static f32 screen_uniform[4];
static viewport_rect rects[VIEWPORT_MAX];

static struct input_player players[INPUT_PLAYERS];
static int32_t square_x[INPUT_PLAYERS], square_y[INPUT_PLAYERS]; /* thousandths of a pixel, in the panel */
static uint64_t ticks;

static struct mixer mixer;
static int16_t blip_x[BLIP_X_SAMPLES], blip_o[BLIP_O_SAMPLES];
static const int pans[INPUT_PLAYERS] = {-192, -64, 64, 192};

static const uint32_t square_colors[INPUT_PLAYERS] = {0xffe04040u, 0xff4080f0u, 0xff40c060u, 0xfff0c020u};
static const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
static const float grey[4] = {0.6f, 0.6f, 0.6f, 1.0f};

static const char *const button_names[INPUT_BUTTONS] = {"UP", "DOWN", "LEFT", "RIGHT", "CROSS", "CIRCLE",
                                                        "SQUARE", "TRIANGLE", "L1", "R1", "L2", "R2",
                                                        "L3", "R3", "START", "SELECT"};

static void sysutil_callback(u64 status, u64 param, void *usrdata) {
  (void)param;
  (void)usrdata;
  if (status == SYSUTIL_EXIT_GAME) running = 0;
}

/* Time base ticks to microseconds, with no overflow and no rounding drift. */
static uint64_t now_us(u64 freq) {
  const u64 t = __gettime();
  return (t / freq) * 1000000u + (t % freq) * 1000000u / freq;
}

/* Loads the program pair from the embedded .vpo and .fpo, copying the fragment ucode into RSX memory. */
static int programs_load(programs *p, const void *vpo, const void *fpo) {
  void *fragment_ucode;
  u32 vertex_size = 0, fragment_size = 0;
  p->vertex = (rsxVertexProgram *)vpo;
  p->fragment = (rsxFragmentProgram *)fpo;
  rsxVertexProgramGetUCode(p->vertex, &p->vertex_ucode, &vertex_size);
  rsxFragmentProgramGetUCode(p->fragment, &fragment_ucode, &fragment_size);
  if (p->vertex_ucode == NULL || vertex_size == 0 || fragment_ucode == NULL || fragment_size == 0) {
    printf("input: error no ucode in the sprite programs\n");
    return -1;
  }
  void *fragment_buffer = rsxMemalign(64, fragment_size);
  if (fragment_buffer == NULL) {
    printf("input: error out of RSX memory for the sprite fragment program\n");
    return -1;
  }
  memcpy(fragment_buffer, fragment_ucode, fragment_size);
  if (rsxAddressToOffset(fragment_buffer, &p->fragment_offset) != 0) {
    printf("input: error no RSX offset for the sprite fragment program\n");
    return -1;
  }
  return 0;
}

/* The programs, the font atlas, the text vertex buffers and the panel layout, all once. */
static int screen_init(void) {
  if (programs_load(&sprite, sprite_vpo, sprite_fpo) != 0) return -1;
  screen_param = rsxVertexProgramGetConst(sprite.vertex, "screen");
  if (screen_param == NULL) {
    printf("input: error no screen uniform in the sprite vertex program\n");
    return -1;
  }
  rsxProgramAttrib *sampler = rsxFragmentProgramGetAttrib(sprite.fragment, "texture");
  if (sampler == NULL) {
    printf("input: error no texture sampler in the sprite fragment program\n");
    return -1;
  }
  texture_unit = (u8)sampler->index;
  uint32_t *atlas = (uint32_t *)rsxMemalign(128, FONT_ATLAS_WIDTH * FONT_ATLAS_HEIGHT * 4);
  if (atlas == NULL || rsxAddressToOffset(atlas, &font_texture.offset) != 0) {
    printf("input: error no RSX memory for the font texture\n");
    return -1;
  }
  font_texture.width = FONT_ATLAS_WIDTH;
  font_texture.height = FONT_ATLAS_HEIGHT;
  font_atlas_fill(atlas);
  rsxInvalidateTextureCache(video_context(), GCM_INVALIDATE_TEXTURE); /* after the texels are written */

  for (int i = 0; i < TEXT_BUFFERS; i++) {
    text_buffer *t = &texts[i];
    t->vertices = (sprite_vertex *)rsxMemalign(128, TEXT_VERTICES * sizeof(sprite_vertex));
    if (t->vertices == NULL) {
      printf("input: error out of RSX memory for the text\n");
      return -1;
    }
    memset(t->vertices, 0, TEXT_VERTICES * sizeof(sprite_vertex));
    if (rsxAddressToOffset(&t->vertices[0].x, &t->position_offset) != 0 ||
        rsxAddressToOffset(&t->vertices[0].u, &t->texcoord_offset) != 0 ||
        rsxAddressToOffset(&t->vertices[0].r, &t->color_offset) != 0) {
      printf("input: error no RSX offset for the text\n");
      return -1;
    }
    t->count = 0;
  }

  /* Pixels to clip space: clip x = x * 2 / W - 1, clip y = 1 - y * 2 / H. */
  screen_uniform[0] = 2.0f / (f32)video_width();
  screen_uniform[1] = -2.0f / (f32)video_height();
  screen_uniform[2] = -1.0f;
  screen_uniform[3] = 1.0f;

  if (viewport_layout(VIEWPORT_MAX, video_width(), video_height(), GAP, rects) != VIEWPORT_MAX) {
    printf("input: error no layout for 4 panels at %dx%d\n", (int)video_width(), (int)video_height());
    return -1;
  }
  for (int p = 0; p < INPUT_PLAYERS; p++) {
    square_x[p] = (rects[p].w - SQUARE) / 2 * 1000;
    square_y[p] = (rects[p].h - SQUARE) / 2 * 1000;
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

/* Appends s to out (size bytes in all), wrapping before a word that would pass LINE_CHARS on its line. */
static void append_word(char *out, size_t size, int *line, const char *s) {
  const int n = (int)strlen(s);
  size_t used = strlen(out);
  if (*line > 0 && *line + 1 + n > LINE_CHARS) {
    if (used + 1 < size) out[used++] = '\n';
    *line = 0;
  } else if (*line > 0) {
    if (used + 1 < size) out[used++] = ' ';
    (*line)++;
  }
  out[used] = '\0';
  snprintf(out + used, size - used, "%s", s);
  *line += n;
}

/* A panel's text: P<n> and its state, the sticks, then the held buttons. */
static void panel_text(char *out, size_t size, int p) {
  const struct input_player *pl = &players[p];
  snprintf(out, size, "P%d %s\nL %d %d\nR %d %d\n", p + 1, pl->connected ? "CONNECTED" : "NO PAD", pl->lx, pl->ly,
           pl->rx, pl->ry);
  int line = 0;
  for (int b = 0; b < INPUT_BUTTONS; b++)
    if (pl->held & (1u << b)) append_word(out, size, &line, button_names[b]);
}

/* Lays out the top line and the four panels into this frame's text buffer. */
static void layout_text(text_buffer *t, const char *top) {
  char text[256];
  int n = 0, k = text_layout(t->vertices, TEXT_VERTICES, top, 8.0f, 8.0f, TEXT_SCALE, white);
  if (k > 0) n += k;
  for (int p = 0; p < INPUT_PLAYERS; p++) {
    panel_text(text, sizeof text, p);
    k = text_layout(t->vertices + n, TEXT_VERTICES - n, text, (float)(rects[p].x + 16), (float)(rects[p].y + 40),
                    TEXT_SCALE, players[p].connected ? white : grey);
    if (k > 0) n += k;
  }
  t->count = n;
}

/* One frame: the background, the dividers, the squares, then the text. The text goes into the buffer of this
 * frame's colour buffer, which the RSX finished reading two frames ago (video_flip waits for the previous flip). */
static void draw_frame(const char *top, int buffer) {
  gcmContextData *context = video_context();
  text_buffer *t = &texts[buffer];
  layout_text(t, top);

  video_begin_frame();
  video_clear_screen(BACKGROUND);
  const int32_t w = video_width(), h = video_height();
  video_clear_rect(0, rects[0].h, w, GAP, DIVIDER);
  video_clear_rect(rects[0].w, 0, GAP, h, DIVIDER);
  for (int p = 0; p < INPUT_PLAYERS; p++)
    video_clear_rect(rects[p].x + square_x[p] / 1000, rects[p].y + square_y[p] / 1000, SQUARE, SQUARE,
                     square_colors[p]);

  /* The text: blending on, the sprite programs, texture and attributes. One 32-byte sprite vertex: position
   * (attribute 0, 2 floats, offset 0), texcoord (attribute 8, 2 floats, offset 8), colour (attribute 3, 4 floats,
   * offset 16). */
  rsxSetBlendEnable(context, GCM_TRUE);
  rsxSetBlendFunc(context, GCM_SRC_ALPHA, GCM_ONE_MINUS_SRC_ALPHA, GCM_SRC_ALPHA, GCM_ONE_MINUS_SRC_ALPHA);
  rsxSetBlendEquation(context, GCM_FUNC_ADD, GCM_FUNC_ADD);
  rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_POS, 0, t->position_offset, sizeof(sprite_vertex), 2,
                           GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
  rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_TEX0, 0, t->texcoord_offset, sizeof(sprite_vertex), 2,
                           GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
  rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_COLOR0, 0, t->color_offset, sizeof(sprite_vertex), 4,
                           GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
  rsxLoadVertexProgram(context, sprite.vertex, sprite.vertex_ucode);
  rsxSetVertexProgramParameter(context, sprite.vertex, screen_param, screen_uniform);
  rsxLoadFragmentProgramLocation(context, sprite.fragment, sprite.fragment_offset, GCM_LOCATION_RSX);
  set_font_texture(context);
  rsxInvalidateVertexCache(context); /* the PPU rewrote this buffer's vertices */
  if (t->count > 0) rsxDrawVertexArray(context, GCM_TYPE_TRIANGLES, 0, (u32)t->count);
}

static int32_t clamp(int32_t v, int32_t lo, int32_t hi) {
  return v < lo ? lo : v > hi ? hi : v;
}

/* One 60 Hz logic step: the pending presses (the first step after a frame's read takes them; later steps that
 * frame see none), the sounds (normal build) and the squares. */
static void logic_step(void) {
  for (int p = 0; p < INPUT_PLAYERS; p++) {
    struct input_player *pl = &players[p];
    uint16_t pressed = 0;
    input_take(pl, &pressed, NULL);
#ifndef INPUT_TEST_FRAMES
    if ((pressed & INPUT_CROSS) && mixer_play(&mixer, blip_x, BLIP_X_SAMPLES, SOUND_GAIN, pans[p]) >= 0) {
      printf("input: sound %d x\n", p + 1);
      fflush(stdout);
    }
    if ((pressed & INPUT_CIRCLE) && mixer_play(&mixer, blip_o, BLIP_O_SAMPLES, SOUND_GAIN, pans[p]) >= 0) {
      printf("input: sound %d o\n", p + 1);
      fflush(stdout);
    }
#else
    (void)pressed;
#endif
    int32_t dx = pl->lx * (STEP_MILLI / 1000), dy = pl->ly * (STEP_MILLI / 1000);
    if (pl->held & INPUT_LEFT) dx -= STEP_MILLI;
    if (pl->held & INPUT_RIGHT) dx += STEP_MILLI;
    if (pl->held & INPUT_UP) dy -= STEP_MILLI;
    if (pl->held & INPUT_DOWN) dy += STEP_MILLI;
    square_x[p] = clamp(square_x[p] + dx, 0, (rects[p].w - SQUARE) * 1000);
    square_y[p] = clamp(square_y[p] + dy, 0, (rects[p].h - SQUARE) * 1000);
  }
  ticks++;
}

/* "TICKS <n>   FRAME 16.7 MS": the logic steps since start and the average of the last n frame times in ms, one
 * decimal, at most 99.9. */
static void top_text(char *out, size_t size, u64 frame_ticks, u64 freq, u32 n) {
#ifdef INPUT_TEST_FRAMES
  (void)frame_ticks;
  (void)freq;
  (void)n;
  snprintf(out, size, "TICKS --   FRAME --.- MS");
#else
  if (n == 0) {
    snprintf(out, size, "TICKS %llu   FRAME --.- MS", (unsigned long long)ticks);
    return;
  }
  unsigned long long tenths = (frame_ticks * 10000ull + freq * n / 2) / (freq * n);
  if (tenths > 999) tenths = 999;
  snprintf(out, size, "TICKS %llu   FRAME %llu.%llu MS", (unsigned long long)ticks, tenths / 10, tenths % 10);
#endif
}

#ifdef INPUT_TEST_FRAMES
/* The test build's audio: a 16-block ring in RAM read by a simulated reader 3 blocks a frame. */
static float sim_port[SIM_BLOCKS * 2 * 256];
static struct audio_ring sim_ring;

static void sim_pump(uint32_t frame) {
  unsigned due[AUDIO_RING_MAX_BLOCKS];
  const unsigned n = audio_ring_due(&sim_ring, (unsigned)((frame * SIM_ADVANCE) % SIM_BLOCKS), due);
  for (unsigned i = 0; i < n; i++) mixer_render(&mixer, sim_port + (size_t)due[i] * 2 * 256, 256);
}
#endif

int main(void) {
  uint32_t frames = 0;

  printf("input: start\n");
  fflush(stdout);
  if (video_init("input") != 0 || screen_init() != 0) {
    fflush(stdout);
    sysProcessExit(1);
  }
  synth_blip(blip_x, BLIP_X_SAMPLES, RATE, 880, 440);
  synth_blip(blip_o, BLIP_O_SAMPLES, RATE, 220, 110);
  mixer_init(&mixer);
#ifdef INPUT_TEST_FRAMES
  audio_ring_init(&sim_ring, SIM_BLOCKS, SIM_LEAD);
  printf("input: audio simulated\n");
#else
  const int audio = audio_open(&mixer) == 0;
  if (audio) printf("input: audio port open\n");
#endif
  fflush(stdout);
  const int pad_rc = pad_init();
  if (pad_rc != 0) {
    printf("input: error pad ioPadInit %08x\n", (unsigned)pad_rc);
    fflush(stdout);
  }
  sysUtilRegisterCallback(0, sysutil_callback, NULL);

  /* Frame time: from one return of video_flip to the next, in time base ticks, as Split-Screen measures it. */
  const u64 freq = sysGetTimebaseFrequency();
  u64 recent[COUNTER_FRAMES] = {0}, recent_sum = 0;
  uint32_t recent_count = 0;
  u64 last_flip = __gettime();
  struct fixedstep step;
  fixedstep_init(&step, LOGIC_HZ, MAX_STEPS);
#ifndef INPUT_TEST_FRAMES
  int pads = 0;
#endif
  char top[48];

  while (running) {
    sysUtilCheckCallback();
    const int now_pads = pad_read(players);
#ifndef INPUT_TEST_FRAMES
    if (now_pads != pads) {
      printf("input: pads %d\n", now_pads);
      fflush(stdout);
    }
    pads = now_pads;
#else
    (void)now_pads;
#endif
    int quit = 0;
    for (int p = 0; p < INPUT_PLAYERS; p++)
      if ((players[p].held & (INPUT_SELECT | INPUT_START)) == (INPUT_SELECT | INPUT_START)) quit = 1;
    if (quit) break;
#ifdef INPUT_TEST_FRAMES
    if (frames >= (uint32_t)(INPUT_TEST_FRAMES)) break;
    if (frames == SOUND_FRAME && mixer_play(&mixer, blip_x, BLIP_X_SAMPLES, SOUND_GAIN, pans[0]) >= 0) {
      printf("input: sound played\n");
      fflush(stdout);
    }
#endif

    const int steps = fixedstep_advance(&step, now_us(freq));
    for (int s = 0; s < steps; s++) logic_step();
#ifdef INPUT_TEST_FRAMES
    sim_pump(frames);
#else
    audio_pump();
#endif

    top_text(top, sizeof top, recent_sum, freq, recent_count);
    draw_frame(top, (int)(frames % TEXT_BUFFERS));
    video_flip();
    const u64 now = __gettime(), dt = now - last_flip;
    last_flip = now;
    const uint32_t slot = frames % COUNTER_FRAMES;
    if (recent_count == COUNTER_FRAMES) recent_sum -= recent[slot];
    else recent_count++;
    recent[slot] = dt;
    recent_sum += dt;
    frames++;
    if (frames % 60 == 0) {
      printf("input: frame %u\n", (unsigned)frames);
      fflush(stdout);
    }
#ifndef INPUT_TEST_FRAMES
    if (frames % 600 == 0) {
      printf("input: ticks %llu frames %u dropped %llu\n", (unsigned long long)ticks, (unsigned)frames,
             (unsigned long long)step.dropped);
      if (audio) printf("input: audio underruns %u\n", audio_underruns());
      fflush(stdout);
    }
#endif
  }

#ifdef INPUT_TEST_FRAMES
  printf("input: done after %u frames, sound %s\n", (unsigned)frames, mixer.finished == 1 ? "finished" : "not finished");
#else
  printf("input: done after %u frames\n", (unsigned)frames);
#endif
  video_finish();
#ifndef INPUT_TEST_FRAMES
  audio_close();
#endif
  sysUtilUnregisterCallback(0);
  pad_end();
  fflush(stdout);
  sysProcessExit(0);
  return 0;
}
