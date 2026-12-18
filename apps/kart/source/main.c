/* Kart Racer v0.1: the project's own kart race for 1 to 4 players in split-screen. One original track, 3 laps, a
 * countdown, a race timer and positions. The race is game/kart (portable integer C, the same code the host tests
 * and the big-endian lane run); this file reads the pads, runs the race in a 60 Hz fixed step (engine/src/fixedstep.c,
 * at most 5 ticks a frame), plays sounds (engine/src/mixer.c through engine/ps3/extra/audio.c) and draws one view per
 * player (engine/src/viewport.c, 016's layout) with a chase camera, using Split-Screen's lit and sprite shaders
 * (apps/split/shaders, used in place) and 012's 8x8 text for the HUD.
 * Players: every pad connected at the start is a player, in pad order; pads that connect during the countdown join
 * after them (a dropped pad changes nothing until the next race); with none, pad 1 stands in for player 1 until a
 * pad connects. Controls: Cross throttle, Square brake and reverse, left stick or D-pad steer,
 * START pauses (and after the race starts a new one), SELECT and START together exit.
 * TTY: kart: start; kart: audio port open (or the audio error line); kart: players <n>; kart: go; kart: player <p>
 * lap <n>; kart: player <p> finished <place> <m:ss.cc>; kart: race over; kart: frame <n> every 60 frames; every 120
 * frames kart: frame time avg <us> us over 120 frames, dropped <d>; kart: dropped <d> and kart: done after <n> frames
 * at exit.
 * KART_REPLAY=1 (the emulator lane's test build) plays the committed replay tests/kart/replay1.h with 4 players
 * instead of reading pads (pads only exit), at exactly KART_REPLAY_TICKS_PER_FRAME (8) ticks a frame and drawing
 * at a fixed interpolation of 0, so it does not depend on the speed of the machine; it simulates the audio port as
 * Input and Sound's test build does, prints no timing lines (the frame time shows on screen only), and at the race's
 * end prints kart: hash <16 hex digits> (race_hash, the same as tests/kart/replay1_hash.h) and exits.
 * Byte order: vertices, matrices, texels and audio floats are PPU values, big-endian, the order the RSX and the audio
 * port read; nothing is swapped. */
#include <inttypes.h>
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
#include "lit_fpo.h"
#include "lit_vpo.h"
#include "sprite_fpo.h"
#include "sprite_vpo.h"

#include "audio.h" /* engine/ps3/extra/audio.h */
#include "engine/fixedstep.h"
#include "engine/input.h"
#include "engine/mat4.h"
#include "engine/mixer.h"
#include "engine/sprite.h"
#include "engine/viewport.h"
#include "kart/race.h"
#include "kart/replay.h"
#include "kart/track.h"
#include "kart/trig.h"
#include "pad.h" /* engine/ps3/extra/pad.h */
#include "scene.h"
#include "video.h" /* engine/ps3/video.h */

#ifdef KART_REPLAY
#include "replay1_hash.h" /* tests/kart, on the include path */
static const struct replay_event replay1[] = {
#include "replay1.h"
};
#define KART_REPLAY_TICKS_PER_FRAME 8
#endif

#define TEXT_CHARS 640
#define TEXT_VERTICES (TEXT_CHARS * SPRITE_QUAD_VERTICES)
#define TEXT_BUFFERS 2 /* one per colour buffer */
#define LOGIC_HZ 60
#define MAX_STEPS 5
#define COUNTER_FRAMES 30
#define TIME_WINDOW 120
#define RATE AUDIO_RATE
#define SOUND_GAIN 150
#define SIM_BLOCKS 16
#define SIM_LEAD 14
#define SIM_ADVANCE 3
#define GO_SHOWN_TICKS 60 /* "GO" stays on screen this long after the countdown */

#define BEEP_SAMPLES (RATE * 12 / 100)   /* 0.12 s at 660 Hz: 3, 2, 1 */
#define GO_SAMPLES (RATE * 35 / 100)     /* 0.35 s at 1320 Hz */
#define LAP_SAMPLES (RATE * 10 / 100)    /* 0.1 s rising 990 to 1480 Hz */
#define FINISH_SAMPLES (RATE * 50 / 100) /* 0.5 s, two notes together: 523 and 659 Hz */

SYS_PROCESS_PARAM(1001, 0x100000)

typedef struct {
  rsxVertexProgram *vertex;
  rsxFragmentProgram *fragment;
  void *vertex_ucode;
  u32 fragment_offset;
} programs;

/* Vertices in RSX memory and the RSX offset of the first. */
typedef struct {
  scene_vertex *vertices;
  u32 offset;
} lit_buffer;

typedef struct {
  sprite_vertex *vertices;
  u32 position_offset, texcoord_offset, color_offset;
  int count;
} text_buffer;

typedef struct {
  u32 width, height, offset;
} texture_info;

/* What the drawing needs of a kart: position and heading in floats. */
typedef struct {
  float x, z, heading;
} kart_pose;

static volatile int running = 1;

static programs lit, sprite;
static rsxProgramConst *mvp_param, *model_param, *color_param, *light_param, *screen_param;
static u8 texture_unit;
static texture_info font_texture;
static text_buffer texts[TEXT_BUFFERS];
static f32 screen_uniform[4];
static lit_buffer track_buffer, body_buffer, top_buffer;
static scene_range ranges[SCENE_LAYERS];
static float light[4];

static struct track track;
static struct race race;
static struct kart prev_karts[RACE_MAX_KARTS]; /* the karts before the last tick, for interpolation */
static struct input_player pads[INPUT_PLAYERS];
#ifndef KART_REPLAY
static int pad_of[RACE_MAX_KARTS]; /* the pad that drives each player */
#endif
static int players;
static int paused;
static viewport_rect rects[VIEWPORT_MAX];

static struct mixer mixer;
static int16_t beep_sound[BEEP_SAMPLES], go_sound[GO_SAMPLES], lap_sound[LAP_SAMPLES];
static int16_t finish_low[FINISH_SAMPLES], finish_high[FINISH_SAMPLES];

static const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
static const float yellow[4] = {1.0f, 0.9f, 0.2f, 1.0f};

static void sysutil_callback(u64 status, u64 param, void *usrdata) {
  (void)param;
  (void)usrdata;
  if (status == SYSUTIL_EXIT_GAME) running = 0;
}

#ifndef KART_REPLAY
static uint64_t now_us(u64 freq) {
  const u64 t = __gettime();
  return (t / freq) * 1000000u + (t % freq) * 1000000u / freq;
}
#endif

static int programs_load(programs *p, const void *vpo, const void *fpo, const char *what) {
  void *fragment_ucode;
  u32 vertex_size = 0, fragment_size = 0;
  p->vertex = (rsxVertexProgram *)vpo;
  p->fragment = (rsxFragmentProgram *)fpo;
  rsxVertexProgramGetUCode(p->vertex, &p->vertex_ucode, &vertex_size);
  rsxFragmentProgramGetUCode(p->fragment, &fragment_ucode, &fragment_size);
  if (p->vertex_ucode == NULL || vertex_size == 0 || fragment_ucode == NULL || fragment_size == 0) {
    printf("kart: error no ucode in the %s programs\n", what);
    return -1;
  }
  void *fragment_buffer = rsxMemalign(64, fragment_size);
  if (fragment_buffer == NULL) {
    printf("kart: error out of RSX memory for the %s fragment program\n", what);
    return -1;
  }
  memcpy(fragment_buffer, fragment_ucode, fragment_size);
  if (rsxAddressToOffset(fragment_buffer, &p->fragment_offset) != 0) {
    printf("kart: error no RSX offset for the %s fragment program\n", what);
    return -1;
  }
  return 0;
}

static rsxProgramConst *uniform(rsxVertexProgram *program, const char *name) {
  rsxProgramConst *c = rsxVertexProgramGetConst(program, name);
  if (c == NULL) printf("kart: error no %s uniform in a vertex program\n", name);
  return c;
}

static int lit_alloc(lit_buffer *b, int count, const char *what) {
  b->vertices = (scene_vertex *)rsxMemalign(128, (u32)count * sizeof(scene_vertex));
  if (b->vertices == NULL || rsxAddressToOffset(b->vertices, &b->offset) != 0) {
    printf("kart: error no RSX memory for the %s\n", what);
    return -1;
  }
  return 0;
}

/* Programs, uniforms, the track and kart meshes, the font and the text buffers, all once. */
static int screen_init(void) {
  if (programs_load(&lit, lit_vpo, lit_fpo, "lit") != 0 || programs_load(&sprite, sprite_vpo, sprite_fpo, "sprite") != 0)
    return -1;
  if ((mvp_param = uniform(lit.vertex, "mvp")) == NULL || (model_param = uniform(lit.vertex, "model")) == NULL ||
      (color_param = uniform(lit.vertex, "color")) == NULL || (light_param = uniform(lit.vertex, "light")) == NULL ||
      (screen_param = uniform(sprite.vertex, "screen")) == NULL)
    return -1;

  if (lit_alloc(&track_buffer, SCENE_TRACK_VERTICES, "track") != 0 ||
      lit_alloc(&body_buffer, SCENE_BOX_VERTICES, "kart body") != 0 ||
      lit_alloc(&top_buffer, SCENE_BOX_VERTICES, "kart top") != 0)
    return -1;
  if (scene_build_track(&track, track_buffer.vertices, SCENE_TRACK_VERTICES, ranges) < 0) {
    printf("kart: error the track does not fit its vertex buffer\n");
    return -1;
  }
  scene_kart_body(body_buffer.vertices);
  scene_kart_top(top_buffer.vertices);
  scene_light(light);

  rsxProgramAttrib *sampler = rsxFragmentProgramGetAttrib(sprite.fragment, "texture");
  if (sampler == NULL) {
    printf("kart: error no texture sampler in the sprite fragment program\n");
    return -1;
  }
  texture_unit = (u8)sampler->index;
  uint32_t *atlas = (uint32_t *)rsxMemalign(128, FONT_ATLAS_WIDTH * FONT_ATLAS_HEIGHT * 4);
  if (atlas == NULL || rsxAddressToOffset(atlas, &font_texture.offset) != 0) {
    printf("kart: error no RSX memory for the font texture\n");
    return -1;
  }
  font_texture.width = FONT_ATLAS_WIDTH;
  font_texture.height = FONT_ATLAS_HEIGHT;
  font_atlas_fill(atlas);
  rsxInvalidateTextureCache(video_context(), GCM_INVALIDATE_TEXTURE);

  for (int i = 0; i < TEXT_BUFFERS; i++) {
    text_buffer *t = &texts[i];
    t->vertices = (sprite_vertex *)rsxMemalign(128, TEXT_VERTICES * sizeof(sprite_vertex));
    if (t->vertices == NULL) {
      printf("kart: error out of RSX memory for the text\n");
      return -1;
    }
    memset(t->vertices, 0, TEXT_VERTICES * sizeof(sprite_vertex));
    if (rsxAddressToOffset(&t->vertices[0].x, &t->position_offset) != 0 ||
        rsxAddressToOffset(&t->vertices[0].u, &t->texcoord_offset) != 0 ||
        rsxAddressToOffset(&t->vertices[0].r, &t->color_offset) != 0) {
      printf("kart: error no RSX offset for the text\n");
      return -1;
    }
    t->count = 0;
  }
  screen_uniform[0] = 2.0f / (f32)video_width();
  screen_uniform[1] = -2.0f / (f32)video_height();
  screen_uniform[2] = -1.0f;
  screen_uniform[3] = 1.0f;
  return 0;
}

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

/* Binds a lit buffer: position (attribute 0) and normal (attribute 2), 24-byte vertices. The texcoord and colour
 * attributes the text pass uses are pointed at the same vertices, so no enabled attribute ever points past the end
 * of a smaller buffer while this one is drawn. */
static void bind_lit(gcmContextData *context, const lit_buffer *b) {
  const u8 stride = sizeof(scene_vertex);
  rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_POS, 0, b->offset, stride, 3, GCM_VERTEX_DATA_TYPE_F32,
                           GCM_LOCATION_RSX);
  rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_NORMAL, 0, b->offset + 12, stride, 3, GCM_VERTEX_DATA_TYPE_F32,
                           GCM_LOCATION_RSX);
  rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_TEX0, 0, b->offset, stride, 2, GCM_VERTEX_DATA_TYPE_F32,
                           GCM_LOCATION_RSX);
  rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_COLOR0, 0, b->offset, stride, 4, GCM_VERTEX_DATA_TYPE_F32,
                           GCM_LOCATION_RSX);
}

static void set_layout(int n) {
  viewport_layout(n, video_width(), video_height(), SCENE_GAP, rects);
}

/* The pose of kart i between the last two ticks, alpha thousandths of the way. */
static kart_pose pose(int i, int alpha) {
  const struct kart *a = &prev_karts[i], *b = &race.karts[i];
  const float f = (float)alpha / 1000.0f;
  kart_pose p;
  p.x = ((float)a->x + ((float)b->x - (float)a->x) * f) / 65536.0f;
  p.z = ((float)a->z + ((float)b->z - (float)a->z) * f) / 65536.0f;
  int32_t dh = b->heading - a->heading;
  if (dh > 32768) dh -= 65536;
  if (dh < -32768) dh += 65536;
  p.heading = ((float)a->heading + (float)dh * f) * (6.28318530717958647692f / 65536.0f);
  return p;
}

static const char *ordinal(int place) {
  static const char *const names[5] = {"--", "1ST", "2ND", "3RD", "4TH"};
  return place >= 1 && place <= 4 ? names[place] : names[0];
}

/* Race ticks as m:ss.cc. */
static void format_time(char *out, size_t size, int32_t ticks) {
  const int32_t cs = ticks * 100 / LOGIC_HZ;
  snprintf(out, size, "%d:%02d.%02d", (int)(cs / 6000), (int)(cs / 100 % 60), (int)(cs % 100));
}

/* Text centred on (cx, y) at the given scale (one line). */
static int text_centred(sprite_vertex *out, int max, const char *s, int cx, int y, int scale, const float rgba[4]) {
  const int w = (int)strlen(s) * 8 * scale;
  return text_layout(out, max, s, (float)(cx - w / 2), (float)y, scale, rgba);
}

/* Every view's HUD, the countdown, the pause and race-over messages and the frame counter, into one buffer. */
static void layout_text(text_buffer *t, const char *counter) {
  int n = 0, k;
  char line[96], time[16];
  for (int p = 0; p < players; p++) {
    const viewport_rect *r = &rects[p];
    const struct kart *kt = &race.karts[p];
    const int lap = kt->lap < 1 ? 1 : kt->lap > RACE_LAPS ? RACE_LAPS : kt->lap;
    format_time(time, sizeof time, kt->finished ? kt->finish_time : race.timer);
    if (kt->finished)
      snprintf(line, sizeof line, "P%d  LAP %d/%d\nTIME %s\nFINISHED %s", p + 1, lap, RACE_LAPS, time,
               ordinal(kt->place));
    else
      snprintf(line, sizeof line, "P%d  LAP %d/%d\nTIME %s\nPOS %s", p + 1, lap, RACE_LAPS, time, ordinal(kt->place));
    k = text_layout(t->vertices + n, TEXT_VERTICES - n, line, (float)(r->x + 12), (float)(r->y + 12), 2, white);
    if (k > 0) n += k;
    const int cx = r->x + r->w / 2, cy = r->y + r->h / 2;
    const int number = race_countdown_number(&race);
    if (number > 0) {
      snprintf(line, sizeof line, "%d", number);
      k = text_centred(t->vertices + n, TEXT_VERTICES - n, line, cx, cy - 64, 8, yellow);
      if (k > 0) n += k;
    } else if (race.state == RACE_RACING && race.timer < GO_SHOWN_TICKS) {
      k = text_centred(t->vertices + n, TEXT_VERTICES - n, "GO", cx, cy - 64, 8, yellow);
      if (k > 0) n += k;
    }
    if (race.state == RACE_OVER) {
      k = text_centred(t->vertices + n, TEXT_VERTICES - n, "RACE OVER", cx, cy - 40, 3, yellow);
      if (k > 0) n += k;
      k = text_centred(t->vertices + n, TEXT_VERTICES - n, "START: RACE AGAIN", cx, cy, 2, white);
      if (k > 0) n += k;
    } else if (paused) {
      k = text_centred(t->vertices + n, TEXT_VERTICES - n, "PAUSED", cx, cy - 40, 3, yellow);
      if (k > 0) n += k;
    }
  }
  k = text_layout(t->vertices + n, TEXT_VERTICES - n, counter, (float)(video_width() - 13 * 16 - 12),
                  (float)(video_height() - 28), 2, white);
  if (k > 0) n += k;
  t->count = n;
}

static void draw_dividers(void) {
  const int32_t w = video_width(), h = video_height();
  if (players >= 2) video_clear_rect(0, rects[0].h, w, SCENE_GAP, SCENE_DIVIDER);
  if (players >= 3) video_clear_rect(rects[0].w, 0, SCENE_GAP, h, SCENE_DIVIDER);
  if (players == 3) video_clear_rect(rects[1].x, rects[2].y, w - rects[1].x, h - rects[2].y, SCENE_DIVIDER);
}

/* One frame: clears; per player the flat layers (no depth test, in order) and the karts (depth test); the dividers;
 * the text. The text goes into the buffer of this frame's colour buffer, which the RSX finished reading two frames
 * ago (video_flip waits for the previous flip). */
static void draw_frame(const char *counter, int buffer, int alpha) {
  gcmContextData *context = video_context();
  text_buffer *t = &texts[buffer];
  layout_text(t, counter);
  kart_pose poses[RACE_MAX_KARTS];
  for (int i = 0; i < race.karts_count; i++) poses[i] = pose(i, alpha);
  const mat4 identity = mat4_identity();

  video_begin_frame();
  video_clear_screen(SCENE_SKY);
  video_clear_depth();
  rsxLoadVertexProgram(context, lit.vertex, lit.vertex_ucode);
  rsxLoadFragmentProgramLocation(context, lit.fragment, lit.fragment_offset, GCM_LOCATION_RSX);
  rsxSetVertexProgramParameter(context, lit.vertex, light_param, light);

  for (int p = 0; p < players; p++) {
    video_set_viewport(rects[p].x, rects[p].y, rects[p].w, rects[p].h);
    const mat4 view_proj = scene_camera(poses[p].x, poses[p].z, poses[p].heading, viewport_aspect(&rects[p]));

    /* The ground, the asphalt, the kerbs and the finish line, each over the one before. */
    rsxSetDepthTestEnable(context, GCM_FALSE);
    rsxSetDepthWriteEnable(context, GCM_FALSE);
    bind_lit(context, &track_buffer);
    rsxSetVertexProgramParameter(context, lit.vertex, mvp_param, view_proj.m);
    rsxSetVertexProgramParameter(context, lit.vertex, model_param, identity.m);
    for (int l = 0; l < SCENE_LAYERS; l++) {
      if (ranges[l].count == 0) continue;
      rsxSetVertexProgramParameter(context, lit.vertex, color_param, scene_layer_colors[l]);
      rsxDrawVertexArray(context, GCM_TYPE_TRIANGLES, (u32)ranges[l].first, (u32)ranges[l].count);
    }

    /* The karts, with depth. */
    rsxSetDepthTestEnable(context, GCM_TRUE);
    rsxSetDepthFunc(context, GCM_LESS);
    rsxSetDepthWriteEnable(context, GCM_TRUE);
    for (int part = 0; part < 2; part++) {
      bind_lit(context, part == 0 ? &body_buffer : &top_buffer);
      for (int i = 0; i < race.karts_count; i++) {
        const mat4 model = scene_kart_model(poses[i].x, poses[i].z, poses[i].heading);
        const mat4 mvp = mat4_mul(view_proj, model);
        rsxSetVertexProgramParameter(context, lit.vertex, mvp_param, mvp.m);
        rsxSetVertexProgramParameter(context, lit.vertex, model_param, model.m);
        rsxSetVertexProgramParameter(context, lit.vertex, color_param,
                                     part == 0 ? scene_kart_colors[i] : scene_kart_top_colors[i]);
        rsxDrawVertexArray(context, GCM_TYPE_TRIANGLES, 0, SCENE_BOX_VERTICES);
      }
    }
  }
  video_reset_viewport();
  draw_dividers();

  /* The text: depth off, blending on, the sprite programs, texture and attributes (the normal moved onto the text's
   * own vertices). */
  rsxSetDepthTestEnable(context, GCM_FALSE);
  rsxSetDepthWriteEnable(context, GCM_FALSE);
  rsxSetBlendEnable(context, GCM_TRUE);
  rsxSetBlendFunc(context, GCM_SRC_ALPHA, GCM_ONE_MINUS_SRC_ALPHA, GCM_SRC_ALPHA, GCM_ONE_MINUS_SRC_ALPHA);
  rsxSetBlendEquation(context, GCM_FUNC_ADD, GCM_FUNC_ADD);
  rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_POS, 0, t->position_offset, sizeof(sprite_vertex), 2,
                           GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
  rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_NORMAL, 0, t->position_offset, sizeof(sprite_vertex), 3,
                           GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
  rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_TEX0, 0, t->texcoord_offset, sizeof(sprite_vertex), 2,
                           GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
  rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_COLOR0, 0, t->color_offset, sizeof(sprite_vertex), 4,
                           GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
  rsxLoadVertexProgram(context, sprite.vertex, sprite.vertex_ucode);
  rsxSetVertexProgramParameter(context, sprite.vertex, screen_param, screen_uniform);
  rsxLoadFragmentProgramLocation(context, sprite.fragment, sprite.fragment_offset, GCM_LOCATION_RSX);
  set_font_texture(context);
  rsxInvalidateVertexCache(context);
  if (t->count > 0) rsxDrawVertexArray(context, GCM_TYPE_TRIANGLES, 0, (u32)t->count);
  rsxSetBlendEnable(context, GCM_FALSE);
}

/* Each player's sound pan: the side of the screen its view is on. */
static int pan_of(int p) {
  if (players <= 1) return 0;
  if (players == 2) return p == 0 ? -128 : 128;
  return p % 2 == 0 ? -192 : 192;
}

static void play(const int16_t *s, uint32_t n, int pan) {
  mixer_play(&mixer, s, n, SOUND_GAIN, pan);
}

/* Sounds and TTY lines for what the last race_step did. */
static void race_events(void) {
  const uint32_t ev = race.events;
  if (ev == 0) return;
  if (ev & RACE_EV_BEEP) play(beep_sound, BEEP_SAMPLES, 0);
  if (ev & RACE_EV_GO) {
    play(go_sound, GO_SAMPLES, 0);
    printf("kart: go\n");
  }
  for (int i = 0; i < race.karts_count; i++) {
    const struct kart *k = &race.karts[i];
    if (ev & RACE_EV_LAP(i)) {
      play(lap_sound, LAP_SAMPLES, pan_of(i));
      printf("kart: player %d lap %d\n", i + 1, (int)k->lap);
    }
    if (ev & RACE_EV_FINISH(i)) {
      char time[16];
      play(finish_low, FINISH_SAMPLES, pan_of(i));
      play(finish_high, FINISH_SAMPLES, pan_of(i));
      format_time(time, sizeof time, k->finish_time);
      printf("kart: player %d finished %s %s\n", i + 1, ordinal(k->place), time);
    }
  }
  if (ev & RACE_EV_OVER) printf("kart: race over\n");
  fflush(stdout);
}

static void tick(const struct kart_input inputs[RACE_MAX_KARTS]) {
  memcpy(prev_karts, race.karts, sizeof prev_karts);
  race_step(&race, inputs);
  race_events();
}

/* A new race of n players. In the normal build map[p] is the pad that drives player p, copied into pad_of here and
 * nowhere else, so a pad that comes or goes between races never moves a player to another pad. */
static void start_race(int n, const int map[RACE_MAX_KARTS]) {
#ifndef KART_REPLAY
  for (int p = 0; p < RACE_MAX_KARTS; p++) pad_of[p] = p < n ? map[p] : 0;
#else
  (void)map;
#endif
  race_init(&race, &track, n);
  memcpy(prev_karts, race.karts, sizeof prev_karts);
  players = n;
  set_layout(n);
  paused = 0;
  printf("kart: players %d\n", n);
  fflush(stdout);
}

#ifndef KART_REPLAY
/* The connected pads, in order, as players (pad 1 alone when none is connected), into map; returns how many. Only
 * counts: pad_of changes in start_race. */
static int choose_players(int map[RACE_MAX_KARTS]) {
  int n = 0;
  for (int i = 0; i < INPUT_PLAYERS && n < RACE_MAX_KARTS; i++)
    if (pads[i].connected) map[n++] = i;
  if (n == 0) map[n++] = 0;
  return n;
}

/* During the countdown: the current players' pads, in their order, then every other connected pad, into map;
 * returns how many. A pad that joins never moves an existing player to another pad or view. */
static int join_players(int map[RACE_MAX_KARTS]) {
  int n = 0;
  /* With no pad at the start, player 1 was given pad 1 as a stand-in: the first pads to connect replace it. */
  const int stand_in = players == 1 && !pads[pad_of[0]].connected;
  if (!stand_in)
    for (int p = 0; p < players; p++) map[n++] = pad_of[p];
  for (int i = 0; i < INPUT_PLAYERS && n < RACE_MAX_KARTS; i++) {
    if (!pads[i].connected) continue;
    int known = 0;
    for (int p = 0; p < n; p++)
      if (map[p] == i) known = 1;
    if (!known) map[n++] = i;
  }
  return n;
}

static struct kart_input pad_input(const struct input_player *pl) {
  struct kart_input in;
  in.throttle = (pl->held & INPUT_CROSS) ? 1 : 0;
  in.brake = (pl->held & INPUT_SQUARE) ? 1 : 0;
  int steer = pl->lx * 127 / 1000;
  if (pl->held & INPUT_LEFT) steer = -128;
  if (pl->held & INPUT_RIGHT) steer = 127;
  if (steer < -128) steer = -128;
  if (steer > 127) steer = 127;
  in.steer = (int8_t)steer;
  return in;
}
#endif

static void counter_text(char *out, size_t size, u64 ticks, u64 freq, u32 n) {
  if (n == 0) {
    snprintf(out, size, "FRAME --.- MS");
    return;
  }
  unsigned long long tenths = (ticks * 10000ull + freq * n / 2) / (freq * n);
  if (tenths > 999) tenths = 999;
  snprintf(out, size, "FRAME %llu.%llu MS", tenths / 10, tenths % 10);
}

#ifdef KART_REPLAY
static float sim_port[SIM_BLOCKS * 2 * 256];
static struct audio_ring sim_ring;

static void sim_pump(uint32_t frame) {
  unsigned due[AUDIO_RING_MAX_BLOCKS];
  const unsigned n = audio_ring_due(&sim_ring, (unsigned)((frame * SIM_ADVANCE) % SIM_BLOCKS), due);
  for (unsigned i = 0; i < n; i++) mixer_render(&mixer, sim_port + (size_t)due[i] * 2 * 256, 256);
}
#endif

static void make_sounds(void) {
  synth_blip(beep_sound, BEEP_SAMPLES, RATE, 660, 660);
  synth_blip(go_sound, GO_SAMPLES, RATE, 1320, 1320);
  synth_blip(lap_sound, LAP_SAMPLES, RATE, 990, 1480);
  synth_blip(finish_low, FINISH_SAMPLES, RATE, 523, 523);
  synth_blip(finish_high, FINISH_SAMPLES, RATE, 659, 659);
  mixer_init(&mixer);
}

int main(void) {
  uint32_t frames = 0;

  printf("kart: start\n");
  fflush(stdout);
  if (track_init(&track) != 0) {
    printf("kart: error the track's segments are too close\n");
    fflush(stdout);
    sysProcessExit(1);
  }
  if (video_init("kart") != 0 || screen_init() != 0) {
    fflush(stdout);
    sysProcessExit(1);
  }
  make_sounds();
#ifdef KART_REPLAY
  audio_ring_init(&sim_ring, SIM_BLOCKS, SIM_LEAD);
  printf("kart: audio simulated\n");
#else
  const int audio = audio_open(&mixer) == 0;
  if (audio) printf("kart: audio port open\n");
#endif
  fflush(stdout);
  const int pad_rc = pad_init();
  if (pad_rc != 0) {
    printf("kart: error pad ioPadInit %08x\n", (unsigned)pad_rc);
    fflush(stdout);
  }
  sysUtilRegisterCallback(0, sysutil_callback, NULL);

#ifdef KART_REPLAY
  struct replay replay;
  replay_start(&replay, replay1, (int32_t)(sizeof replay1 / sizeof replay1[0]));
  pad_read(pads);
  start_race(4, NULL);
#else
  pad_read(pads);
  {
    int map[RACE_MAX_KARTS];
    const int n = choose_players(map);
    start_race(n, map);
  }
#endif

  const u64 freq = sysGetTimebaseFrequency();
  u64 recent[COUNTER_FRAMES] = {0}, recent_sum = 0, window_ticks = 0;
  uint32_t recent_count = 0, window = 0;
  u64 last_flip = __gettime();
  struct fixedstep step;
  fixedstep_init(&step, LOGIC_HZ, MAX_STEPS);
  char counter[32];

  while (running) {
    sysUtilCheckCallback();
    pad_read(pads);
    int quit = 0;
    for (int p = 0; p < INPUT_PLAYERS; p++)
      if ((pads[p].held & (INPUT_SELECT | INPUT_START)) == (INPUT_SELECT | INPUT_START)) quit = 1;
    if (quit) break;

#ifdef KART_REPLAY
    for (int s = 0; s < KART_REPLAY_TICKS_PER_FRAME && race.state != RACE_OVER; s++)
      tick(replay_inputs(&replay, race.tick));
    const int alpha = 0;
    sim_pump(frames);
#else
    int start_pressed = 0;
    for (int p = 0; p < INPUT_PLAYERS; p++)
      if ((pads[p].pressed & INPUT_START) && !(pads[p].held & INPUT_SELECT)) start_pressed = 1;
    int map[RACE_MAX_KARTS];
    if (start_pressed) {
      if (race.state == RACE_OVER) {
        const int n = choose_players(map);
        start_race(n, map);
      } else {
        paused = !paused;
      }
    }
    /* Pads that connect during the countdown join after the players already in; a pad that drops changes nothing
     * until the next race; pads that connect after GO wait for the next race. */
    if (race.state == RACE_COUNTDOWN && !paused) {
      const int n = join_players(map);
      if (n > players || (n == players && map[0] != pad_of[0])) {
        const int32_t countdown = race.countdown, ticks = race.tick;
        start_race(n, map);
        race.countdown = countdown;
        race.tick = ticks;
      }
    }
    const int steps = fixedstep_advance(&step, now_us(freq));
    if (!paused) {
      for (int s = 0; s < steps; s++) {
        struct kart_input inputs[RACE_MAX_KARTS];
        for (int p = 0; p < RACE_MAX_KARTS; p++) {
          const struct kart_input none = {0, 0, 0};
          inputs[p] = p < players ? pad_input(&pads[pad_of[p]]) : none;
        }
        tick(inputs);
      }
    }
    const int alpha = paused || race.state == RACE_OVER ? 1000 : fixedstep_alpha(&step);
    audio_pump();
#endif

    counter_text(counter, sizeof counter, recent_sum, freq, recent_count);
    draw_frame(counter, (int)(frames % TEXT_BUFFERS), alpha);
    video_flip();
    const u64 now = __gettime(), dt = now - last_flip;
    last_flip = now;
    const uint32_t slot = frames % COUNTER_FRAMES;
    if (recent_count == COUNTER_FRAMES) recent_sum -= recent[slot];
    else recent_count++;
    recent[slot] = dt;
    recent_sum += dt;
    window_ticks += dt;
    frames++;
    window++;
    if (frames % 60 == 0) {
      printf("kart: frame %u\n", (unsigned)frames);
      fflush(stdout);
    }
    if (window == TIME_WINDOW) {
#ifndef KART_REPLAY
      printf("kart: frame time avg %llu us over %u frames, dropped %llu\n",
             (unsigned long long)(window_ticks * 1000000ull / (freq * window)), (unsigned)window,
             (unsigned long long)step.dropped);
      fflush(stdout);
#endif
      window_ticks = 0;
      window = 0;
    }
#ifdef KART_REPLAY
    if (race.state == RACE_OVER) {
      printf("kart: hash %016" PRIx64 "\n", race_hash(&race));
      printf("kart: %s after %d ticks\n", race.tick == KART_REPLAY1_TICKS ? "replay ended" : "replay ended early",
             (int)race.tick);
      printf("kart: sounds finished %u\n", (unsigned)mixer.finished);
      break;
    }
#endif
  }

#ifndef KART_REPLAY
  printf("kart: dropped %llu\n", (unsigned long long)step.dropped);
#endif
  printf("kart: done after %u frames\n", (unsigned)frames);
  video_finish();
#ifndef KART_REPLAY
  audio_close();
#endif
  sysUtilUnregisterCallback(0);
  pad_end();
  fflush(stdout);
  sysProcessExit(0);
  return 0;
}
