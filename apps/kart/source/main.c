/* Kart Racer v0.1: the project's own kart race for 1 to 4 players in split-screen, always with 4 karts: the computer
 * drives those without a player (game/kart/src/bot.c), at a level chosen in the select. Two original tracks, 3 laps, a
 * countdown, a race timer and positions. The race is game/kart (portable integer C, the same code the host tests
 * and the big-endian lane run); this file reads the pads, runs the race in a 60 Hz fixed step (engine/src/fixedstep.c,
 * at most 5 ticks a frame), plays its sounds (game/kart/src/sound.c, on engine/src/mixer.c) and draws one view per
 * player (engine/src/viewport.c, 016's layout) with a chase camera, using Split-Screen's lit and sprite shaders
 * (apps/split/shaders, used in place) and 012's 8x8 text for the HUD. The karts are the drivers' meshes and textures
 * from packs (018, packs.c: the built-in default pack and the packs installed under /dev_hdd0/game/KPAK*), drawn
 * with Kart Racer's own textured lit shader (shaders/kartlit), as are the things beside the road (props.c); the HUD
 * shows each driver's portrait and name.
 * The sound: a thread (engine/ps3/extra/ticker.c) writes the audio port's blocks (engine/ps3/extra/audio.c), so it
 * goes on while a frame takes long. Every call of sound.c that uses the mixer is between ticker_lock and ticker_unlock.
 * Driver select (before each race): one panel per player; left and right change driver across all packs, Cross
 * confirms, Circle un-confirms; up and down change the rivals' level, Triangle the track and Square the music, one for
 * all; the countdown starts when every player has confirmed. Players keep their last choice for the next select; a pad
 * that connects during the select joins with the first driver. Packs only change looks.
 * Players (game/kart/src/lineup.c): every pad connected at the select is a player, in pad order; pads that connect
 * during the countdown join after them, each taking over a rival's kart (a dropped pad changes nothing until the next
 * race); with none, pad 1 stands in for player 1 until a pad connects. Controls: Cross throttle, Square brake and
 * reverse, left stick or D-pad steer, START pauses (and goes back to the select once every player has finished),
 * SELECT and START together exit.
 * TTY: kart: start; kart: pack <folder> skipped: <rule> for each pack folder that fails; kart: packs <n> and kart:
 * pack <i> <folder>: <name>: <drivers>; kart: audio port open (or the audio error line, or the ticker's); kart:
 * player <p> drives <driver> (<pack>), kart: players <n> and kart: rivals <n> <level> seed <s> at each
 * race start (the first two again when a pad joins), after kart: track <name>; kart: go; kart: player <p> lap <n>; kart: player <p> finished <place>
 * <m:ss.cc>; kart: rival <kart> finished <place> <m:ss.cc>; kart: race over; kart: frame <n> every 60 frames; every 120
 * frames kart: frame time avg <us> us over 120 frames, dropped <d>; kart: dropped <d> and kart: done after <n> frames
 * at exit.
 * KART_REPLAY=1 (the emulator lane's test build) plays the committed replay tests/kart/replay1.h with 4 players
 * instead of reading pads (pads only exit), at exactly KART_REPLAY_TICKS_PER_FRAME (8) ticks a frame and drawing
 * at a fixed interpolation of 0, so it does not depend on the speed of the machine; it simulates the audio port as
 * Input and Sound's test build does, prints no timing lines (the frame time shows on screen only), and at the race's
 * end prints kart: hash <16 hex digits> (race_hash, the same as tests/kart/replay1_hash.h) and kart: sound hash <16 hex
 * digits> (all samples, the same as in tests/host/kart_sound_test.expected) and exits. After kart: start it prints
 * kart: things <n> vertices <n> places <8 hex digits> for each track (the same as in
 * tests/host/kart_props_test.expected). It skips the select, uses the default pack's drivers 1 to 4, and neither scans
 * for packs nor prints pack lines.
 * KART_RIVALS_TEST=1, together with KART_REPLAY=1 (the emulator lane's rivals test), runs four races in place of the
 * replay, with 1, 2 and 3 players against easy, normal and hard rivals, at 54 ticks a frame, and prints each race's
 * hash; the fourth is the second one again on the second track. The players' inputs are made as pads would make them,
 * before tick, by a second struct bots with another seed; the second player of races 2 and 4 joins during the
 * countdown. The hashes are those of tests/host/kart_bot_test.c and kart_bot_track2_test.c.
 * KART_PACKS_TEST=1 (the emulator lane's packs test) makes its own pack folders under /dev_hdd0/game (packs.h),
 * scans and prints them, draws the select screen with 4 players, confirms the first driver for each, draws a few
 * race frames without running the race, removes its folders and exits; it opens no audio port.
 * Byte order: vertices, matrices, texels and audio floats are PPU values, big-endian, the order the RSX and the audio
 * port read; nothing is swapped. */
#include <inttypes.h>
#include <math.h>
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
#include "default_kpk.h"
#include "kartlit_fpo.h"
#include "kartlit_vpo.h"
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
#include "kart/bot.h"
#include "kart/lineup.h"
#include "kart/race.h"
#include "kart/replay.h"
#include "kart/sound.h"
#include "kart/track.h"
#include "kart/trig.h"
#include "packs.h"
#include "pad.h" /* engine/ps3/extra/pad.h */
#include "props.h"
#include "scene.h"
#include "ticker.h" /* engine/ps3/extra/ticker.h */
#include "video.h" /* engine/ps3/video.h */

#ifdef KART_RIVALS_TEST
#define KART_REPLAY_TICKS_PER_FRAME 54 /* at most GO_SHOWN_TICKS, so that every number of the countdown is drawn */
#define RIVALS_TEST_RACES 4
#define RIVALS_TEST_TRACK2 4 /* this race is race 2 again, on the second track */
#define RIVALS_TEST_PLAYERS_SEED 1000 /* as in tests/host/kart_bot_test.c */
#elif defined(KART_REPLAY)
#include "replay1_hash.h" /* tests/kart, on the include path */
static const struct replay_event replay1[] = {
#include "replay1.h"
};
#define KART_REPLAY_TICKS_PER_FRAME 8
#endif
/* The normal build reads pads for the select and the race; the two test builds script them. */
#if !defined(KART_REPLAY) && !defined(KART_PACKS_TEST)
#define KART_PADS 1
#endif
#ifdef KART_PACKS_TEST
#include "pack_test.h" /* tests/kart, on the include path: the test pack */
#define PACKS_TEST_SELECT_FRAMES 3
#define PACKS_TEST_RACE_FRAMES 3
#endif

#define TEXT_CHARS 1200 /* 4 views with their HUD and the results */
#define PORTRAITS RACE_MAX_KARTS /* one portrait quad per view, at the start of the text buffer */
#define TEXT_VERTICES ((TEXT_CHARS + PORTRAITS) * SPRITE_QUAD_VERTICES)
#define TEXT_BUFFERS 2 /* one per colour buffer */
#define LOGIC_HZ 60
#define MAX_STEPS 5
#define COUNTER_FRAMES 30
#define TIME_WINDOW 120
#define PUMP_US 4000 /* between two looks at the audio port; a block lasts 5,333 */
#define SIM_BLOCKS 16
#define SIM_LEAD 14
#define SIM_ADVANCE 3
#define GO_SHOWN_TICKS 60 /* "GO" stays on screen this long after the countdown */
#define HUD_PORTRAIT 64
#define SELECT_PORTRAIT 128
#define SELECT_HEIGHT 340 /* a panel of the select; in a lower view it has no map */
#define MAP_SIZE 112      /* the small map of the track, beside the portrait */
#define MAP_DOTS 72
#define SELECT_BACKGROUND 0xff1c2030u
#define STICK_EDGE 600 /* stick travel (of 1000) that counts as a left or right press in the select */
#define PACK_VERTEX_STRIDE 32 /* .pmsh: position 3, normal 3, UV 2 floats */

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
  int portraits;                                    /* quads at the start, one per entry of portrait */
  const struct kart_texture *portrait[PORTRAITS];
  int count;                                        /* all vertices, portraits included */
} text_buffer;

typedef struct {
  u32 width, height, offset;
} texture_info;

/* What the drawing needs of a kart: position and heading in floats. */
typedef struct {
  float x, z, heading;
} kart_pose;

static volatile int running = 1;

static programs lit, sprite, kartlit;
static rsxProgramConst *mvp_param, *model_param, *color_param, *light_param, *screen_param;
static rsxProgramConst *kart_mvp_param, *kart_model_param, *kart_light_param;
static u8 texture_unit, kart_texture_unit;
static texture_info font_texture;
static text_buffer texts[TEXT_BUFFERS];
static f32 screen_uniform[4];
static lit_buffer track_buffers[TRACKS]; /* every track, built once at the start */
static scene_range ranges[TRACKS][SCENE_LAYERS];
static float light[4];

/* What stands beside a track's road, built once at the start: vertices like a pack's mesh, coloured by a small texture. */
static struct {
  u32 vertex_offset;
  texture_info palette;
  struct prop list[PROPS_MAX];
  int count;
} props[TRACKS];

static struct track tracks[TRACKS];
static int track = TRACK_HAYFIELD; /* one for all players; kept between races, changed only in the select */
static struct race race;
static struct kart prev_karts[RACE_MAX_KARTS]; /* the karts before the last tick, for interpolation */
static struct input_player pads[INPUT_PLAYERS];
static struct lineup lineup; /* the players, their pads, and every kart's driver (an index in packs_drivers) */
static struct bots rivals;   /* they drive karts lineup.players to 3 */
static int level = BOTS_EASY; /* the rivals', for all players: a first race can be won; kept between races */
static const char *const level_names[BOTS_LEVELS] = {"EASY", "NORMAL", "HARD"};
static int paused;
#ifndef KART_REPLAY
static int selecting;               /* the driver select is on screen */
static int ready[RACE_MAX_KARTS];   /* the player has confirmed its driver */
#endif
#ifdef KART_PADS
static int stick_dir[INPUT_PLAYERS]; /* each pad's last stick direction in the select, LINEUP_* */
#endif
static viewport_rect rects[VIEWPORT_MAX];

static struct mixer mixer;
static struct kart_sound sound;

static const float white[4] = {1.0f, 1.0f, 1.0f, 1.0f};
static const float yellow[4] = {1.0f, 0.9f, 0.2f, 1.0f};

static void sysutil_callback(u64 status, u64 param, void *usrdata) {
  (void)param;
  (void)usrdata;
  if (status == SYSUTIL_EXIT_GAME) running = 0;
}

#ifdef KART_PADS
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

/* Makes the things beside every track's road. */
static int props_init(void) {
  for (int i = 0; i < TRACKS; i++) {
    prop_vertex *vertices = (prop_vertex *)rsxMemalign(128, PROPS_VERTICES * sizeof(prop_vertex));
    uint32_t *texels = (uint32_t *)rsxMemalign(128, sizeof props_palette[i]);
    if (vertices == NULL || texels == NULL || rsxAddressToOffset(vertices, &props[i].vertex_offset) != 0 ||
        rsxAddressToOffset(texels, &props[i].palette.offset) != 0) {
      printf("kart: error no RSX memory for the things beside the road\n");
      return -1;
    }
    memcpy(texels, props_palette[i], sizeof props_palette[i]);
    props[i].palette.width = PROPS_COLORS;
    props[i].palette.height = 1;
    const int n = props_build(&tracks[i], i, vertices, PROPS_VERTICES, props[i].list, PROPS_MAX, &props[i].count);
    if (n < 0) {
      printf("kart: error the things beside the road do not fit\n");
      return -1;
    }
#if defined(KART_REPLAY) && !defined(KART_RIVALS_TEST)
    printf("kart: things %d vertices %d places %08x\n", props[i].count, n, (unsigned)props_hash(props[i].list, props[i].count));
#endif
  }
  return 0;
}

/* Programs, uniforms, the tracks and what is beside them, the font and the text buffers, all once. */
static int screen_init(void) {
  if (programs_load(&lit, lit_vpo, lit_fpo, "lit") != 0 || programs_load(&sprite, sprite_vpo, sprite_fpo, "sprite") != 0 ||
      programs_load(&kartlit, kartlit_vpo, kartlit_fpo, "kartlit") != 0)
    return -1;
  if ((mvp_param = uniform(lit.vertex, "mvp")) == NULL || (model_param = uniform(lit.vertex, "model")) == NULL ||
      (color_param = uniform(lit.vertex, "color")) == NULL || (light_param = uniform(lit.vertex, "light")) == NULL ||
      (screen_param = uniform(sprite.vertex, "screen")) == NULL ||
      (kart_mvp_param = uniform(kartlit.vertex, "mvp")) == NULL ||
      (kart_model_param = uniform(kartlit.vertex, "model")) == NULL ||
      (kart_light_param = uniform(kartlit.vertex, "light")) == NULL)
    return -1;

  for (int i = 0; i < TRACKS; i++) {
    if (lit_alloc(&track_buffers[i], SCENE_TRACK_VERTICES, "track") != 0) return -1;
    if (scene_build_track(&tracks[i], track_buffers[i].vertices, SCENE_TRACK_VERTICES, ranges[i]) < 0) {
      printf("kart: error the track does not fit its vertex buffer\n");
      return -1;
    }
  }
  if (props_init() != 0) return -1;
  scene_light(light);

  rsxProgramAttrib *kart_sampler = rsxFragmentProgramGetAttrib(kartlit.fragment, "texture");
  if (kart_sampler == NULL) {
    printf("kart: error no texture sampler in the kartlit fragment program\n");
    return -1;
  }
  kart_texture_unit = (u8)kart_sampler->index;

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
    t->portraits = 0;
  }
  screen_uniform[0] = 2.0f / (f32)video_width();
  screen_uniform[1] = -2.0f / (f32)video_height();
  screen_uniform[2] = -1.0f;
  screen_uniform[3] = 1.0f;
  return 0;
}

/* Binds a linear A8R8G8B8 texture to a unit, nearest filtering, clamped. */
static void set_texture(gcmContextData *context, u8 unit, u32 offset, u32 width, u32 height) {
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
  tex.width = (u16)width;
  tex.height = (u16)height;
  tex.depth = 1;
  tex.location = GCM_LOCATION_RSX;
  tex.pitch = width * 4;
  tex.offset = offset;
  rsxLoadTexture(context, unit, &tex);
  rsxTextureControl(context, unit, GCM_TRUE, 0 << 8, 12 << 8, GCM_TEXTURE_MAX_ANISO_1);
  rsxTextureFilter(context, unit, 0, GCM_TEXTURE_NEAREST, GCM_TEXTURE_NEAREST, GCM_TEXTURE_CONVOLUTION_QUINCUNX);
  rsxTextureWrapMode(context, unit, GCM_TEXTURE_CLAMP_TO_EDGE, GCM_TEXTURE_CLAMP_TO_EDGE, GCM_TEXTURE_CLAMP_TO_EDGE,
                     GCM_TEXTURE_UNSIGNED_REMAP_NORMAL, GCM_TEXTURE_ZFUNC_NEVER, 0);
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

/* Adds text to t (nothing when it does not fit). */
static void add_text(text_buffer *t, const char *s, int x, int y, int scale, const float rgba[4]) {
  const int k = text_layout(t->vertices + t->count, TEXT_VERTICES - t->count, s, (float)x, (float)y, scale, rgba);
  if (k > 0) t->count += k;
}

static void add_centred(text_buffer *t, const char *s, int cx, int y, int scale, const float rgba[4]) {
  const int k = text_centred(t->vertices + t->count, TEXT_VERTICES - t->count, s, cx, y, scale, rgba);
  if (k > 0) t->count += k;
}

/* Starts a frame's text buffer with one portrait quad per entry of tex at the given places and sizes. Portraits come
 * first, so they are drawn first and text may lie over them. */
static void begin_text(text_buffer *t, int n, const struct kart_texture *const tex[], const int x[], const int y[],
                       int size) {
  t->count = 0;
  t->portraits = 0;
  for (int i = 0; i < n && i < PORTRAITS; i++) {
    if (sprite_quad(t->vertices + t->count, TEXT_VERTICES - t->count, (float)x[i], (float)y[i], (float)size,
                    (float)size, 0.0f, 0.0f, 1.0f, 1.0f, white) != SPRITE_QUAD_VERTICES)
      break;
    t->count += SPRITE_QUAD_VERTICES;
    t->portrait[t->portraits++] = tex[i];
  }
}

/* The driver of kart i in this race. */
static const struct kart_driver *driver_of(int i) { return &packs_drivers[lineup.driver[i]]; }

/* The 4 places with their drivers and times, below the middle of player p's view, p's own line in yellow. */
static void add_results(text_buffer *t, int p, int cx, int y) {
  char line[48], time[16];
  for (int i = 0; i < race.karts_count; i++) {
    const struct kart *k = &race.karts[i];
    if (k->finished) format_time(time, sizeof time, k->finish_time);
    else snprintf(time, sizeof time, "-:--.--");
    snprintf(line, sizeof line, "%s %-16s %s", ordinal(k->place), driver_of(i)->name, time);
    add_centred(t, line, cx, y + 20 * (k->place - 1), 2, i == p ? yellow : white);
  }
}

/* Every view's HUD (portrait, driver name, lap, time, position), the countdown, the seconds left, the pause and
 * race-over messages with the results, and the frame counter, into one buffer. The rivals' level, when there are any,
 * stands under the countdown and in the results. */
static void layout_text(text_buffer *t, const char *counter) {
  const int players = lineup.players;
  const int done = race.state == RACE_OVER || lineup_all_finished(&race, players);
  const int left = lineup_seconds_left(&race);
  char line[96], time[16], level_line[24];
  const char *rivals_text = NULL;
  if (players < RACE_MAX_KARTS) {
    snprintf(level_line, sizeof level_line, "RIVALS %s", level_names[level]);
    rivals_text = level_line;
  }
  const struct kart_texture *tex[PORTRAITS];
  int px[PORTRAITS], py[PORTRAITS];
  for (int p = 0; p < players; p++) {
    tex[p] = &driver_of(p)->portrait;
    px[p] = rects[p].x + 12;
    py[p] = rects[p].y + 12;
  }
  begin_text(t, players, tex, px, py, HUD_PORTRAIT);
  for (int p = 0; p < players; p++) {
    const viewport_rect *r = &rects[p];
    const struct kart *kt = &race.karts[p];
    const int lap = kt->lap < 1 ? 1 : kt->lap > RACE_LAPS ? RACE_LAPS : kt->lap;
    const int tx = r->x + 12 + HUD_PORTRAIT + 10, ty = r->y + 12;
    format_time(time, sizeof time, kt->finished ? kt->finish_time : race.timer);
    snprintf(line, sizeof line, "P%d", p + 1);
    add_text(t, line, tx, ty, 2, white);
    add_text(t, driver_of(p)->name, tx + 4 * 16, ty, 2, driver_of(p)->color);
    if (kt->finished)
      snprintf(line, sizeof line, "LAP %d/%d\nTIME %s\nFINISHED %s", lap, RACE_LAPS, time, ordinal(kt->place));
    else
      snprintf(line, sizeof line, "LAP %d/%d\nTIME %s\nPOS %s", lap, RACE_LAPS, time, ordinal(kt->place));
    add_text(t, line, tx, ty + 20, 2, white);
    const int cx = r->x + r->w / 2, cy = r->y + r->h / 2;
    const int number = race_countdown_number(&race);
    if (number > 0 || (race.state == RACE_RACING && race.timer < GO_SHOWN_TICKS)) {
      if (number > 0) snprintf(line, sizeof line, "%d", number);
      else snprintf(line, sizeof line, "GO");
      add_centred(t, line, cx, cy - 64, 8, yellow);
      if (rivals_text) add_centred(t, rivals_text, cx, cy + 12, 2, white);
    }
    if (done) {
      add_centred(t, race.state == RACE_OVER ? "RACE OVER" : "FINISHED", cx, cy - 40, 3, yellow);
      if (rivals_text) add_centred(t, rivals_text, cx, cy - 12, 2, white);
      add_centred(t, "START: RACE AGAIN", cx, cy + 8, 2, white);
      add_results(t, p, cx, cy + 32);
    } else if (paused) {
      add_centred(t, "PAUSED", cx, cy - 40, 3, yellow);
    } else if (left > 0 && !kt->finished) {
      snprintf(line, sizeof line, "TIME LEFT %d", left);
      add_centred(t, line, cx, cy - 64, 2, yellow);
    }
  }
  add_text(t, counter, video_width() - 13 * 16 - 12, video_height() - 28, 2, white);
}

static void draw_dividers(void) {
  const int players = lineup.players;
  const int32_t w = video_width(), h = video_height();
  if (players >= 2) video_clear_rect(0, rects[0].h, w, SCENE_GAP, SCENE_DIVIDER);
  if (players >= 3) video_clear_rect(rects[0].w, 0, SCENE_GAP, h, SCENE_DIVIDER);
  if (players == 3) video_clear_rect(rects[1].x, rects[2].y, w - rects[1].x, h - rects[2].y, SCENE_DIVIDER);
}

/* The text pass: depth off, blending on, the sprite programs and attributes (the normal moved onto the text's own
 * vertices); the portrait quads, each with its own texture, then the text with the font. */
static void draw_text(gcmContextData *context, const text_buffer *t) {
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
  rsxInvalidateVertexCache(context);
  for (int i = 0; i < t->portraits; i++) {
    const struct kart_texture *pt = t->portrait[i];
    set_texture(context, texture_unit, pt->offset, pt->width, pt->height);
    rsxDrawVertexArray(context, GCM_TYPE_TRIANGLES, (u32)(i * SPRITE_QUAD_VERTICES), SPRITE_QUAD_VERTICES);
  }
  const int first = t->portraits * SPRITE_QUAD_VERTICES;
  set_texture(context, texture_unit, font_texture.offset, font_texture.width, font_texture.height);
  if (t->count > first) rsxDrawVertexArray(context, GCM_TYPE_TRIANGLES, (u32)first, (u32)(t->count - first));
  rsxSetBlendEnable(context, GCM_FALSE);
}

/* Binds a mesh for the kartlit programs. One 32-byte .pmsh vertex: position (attribute 0, offset 0), normal (attribute 2,
 * offset 12), UV (attribute 8, offset 24); the colour attribute the text pass uses is pointed at the same vertex (16
 * bytes, inside it). */
static void bind_mesh(gcmContextData *context, u32 vertex_offset) {
  rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_POS, 0, vertex_offset, PACK_VERTEX_STRIDE, 3,
                           GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
  rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_NORMAL, 0, vertex_offset + 12, PACK_VERTEX_STRIDE, 3,
                           GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
  rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_TEX0, 0, vertex_offset + 24, PACK_VERTEX_STRIDE, 2,
                           GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
  rsxBindVertexArrayAttrib(context, GCM_VERTEX_ATTRIB_COLOR0, 0, vertex_offset, PACK_VERTEX_STRIDE, 4,
                           GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
}

/* The things beside the chosen track's road, with the kartlit programs (already loaded), in one draw; one more for each
 * object left out because it stands between this view's camera and its kart. */
static void draw_props(gcmContextData *context, const mat4 *view_proj, const mat4 *identity, const kart_pose *kart) {
  struct prop_run runs[PROPS_MAX];
  const int n = props_runs(props[track].list, props[track].count, kart->x, kart->z, cosf(kart->heading), sinf(kart->heading), runs);
  bind_mesh(context, props[track].vertex_offset);
  set_texture(context, kart_texture_unit, props[track].palette.offset, props[track].palette.width, props[track].palette.height);
  rsxSetVertexProgramParameter(context, kartlit.vertex, kart_mvp_param, view_proj->m);
  rsxSetVertexProgramParameter(context, kartlit.vertex, kart_model_param, identity->m);
  for (int i = 0; i < n; i++) rsxDrawVertexArray(context, GCM_TYPE_TRIANGLES, (u32)runs[i].first, (u32)runs[i].count);
}

/* One kart: its driver's mesh and texture from packs.c, with the kartlit programs (already loaded). */
static void draw_kart(gcmContextData *context, const struct kart_driver *d, const mat4 *mvp, const mat4 *model) {
  bind_mesh(context, d->vertex_offset);
  set_texture(context, kart_texture_unit, d->texture.offset, d->texture.width, d->texture.height);
  rsxSetVertexProgramParameter(context, kartlit.vertex, kart_mvp_param, mvp->m);
  rsxSetVertexProgramParameter(context, kartlit.vertex, kart_model_param, model->m);
  rsxDrawIndexArray(context, GCM_TYPE_TRIANGLES, d->index_offset, d->index_count, GCM_INDEX_TYPE_16B,
                    GCM_LOCATION_RSX);
}

/* One frame: clears; per player the flat layers (no depth test, in order), the things beside the road and the karts
 * (depth test); the dividers; the text. The text goes into the buffer of this frame's colour buffer, which the RSX
 * finished reading two frames ago (video_flip waits for the previous flip). */
static void draw_frame(const char *counter, int buffer, int alpha) {
  gcmContextData *context = video_context();
  text_buffer *t = &texts[buffer];
  layout_text(t, counter);
  kart_pose poses[RACE_MAX_KARTS];
  for (int i = 0; i < race.karts_count; i++) poses[i] = pose(i, alpha);
  const mat4 identity = mat4_identity();

  video_begin_frame();
  video_clear_screen(scene_sky[track]);
  video_clear_depth();

  for (int p = 0; p < lineup.players; p++) {
    video_set_viewport(rects[p].x, rects[p].y, rects[p].w, rects[p].h);
    const mat4 view_proj = scene_camera(poses[p].x, poses[p].z, poses[p].heading, viewport_aspect(&rects[p]));

    /* The ground, the asphalt, the kerbs and the finish line, each over the one before. */
    rsxLoadVertexProgram(context, lit.vertex, lit.vertex_ucode);
    rsxLoadFragmentProgramLocation(context, lit.fragment, lit.fragment_offset, GCM_LOCATION_RSX);
    rsxSetVertexProgramParameter(context, lit.vertex, light_param, light);
    rsxSetDepthTestEnable(context, GCM_FALSE);
    rsxSetDepthWriteEnable(context, GCM_FALSE);
    bind_lit(context, &track_buffers[track]);
    rsxSetVertexProgramParameter(context, lit.vertex, mvp_param, view_proj.m);
    rsxSetVertexProgramParameter(context, lit.vertex, model_param, identity.m);
    for (int l = 0; l < SCENE_LAYERS; l++) {
      const scene_range *layer = &ranges[track][l];
      if (layer->count == 0) continue;
      rsxSetVertexProgramParameter(context, lit.vertex, color_param, scene_layer_colors[track][l]);
      rsxDrawVertexArray(context, GCM_TYPE_TRIANGLES, (u32)layer->first, (u32)layer->count);
    }

    /* What stands beside the road and the karts, with depth. */
    rsxSetDepthTestEnable(context, GCM_TRUE);
    rsxSetDepthFunc(context, GCM_LESS);
    rsxSetDepthWriteEnable(context, GCM_TRUE);
    rsxLoadVertexProgram(context, kartlit.vertex, kartlit.vertex_ucode);
    rsxLoadFragmentProgramLocation(context, kartlit.fragment, kartlit.fragment_offset, GCM_LOCATION_RSX);
    rsxSetVertexProgramParameter(context, kartlit.vertex, kart_light_param, light);
    draw_props(context, &view_proj, &identity, &poses[p]);
    for (int i = 0; i < race.karts_count; i++) {
      const mat4 model = scene_kart_model(poses[i].x, poses[i].z, poses[i].heading);
      const mat4 mvp = mat4_mul(view_proj, model);
      draw_kart(context, driver_of(i), &mvp, &model);
    }
  }
  video_reset_viewport();
  draw_dividers();
  draw_text(context, t);
}

#ifndef KART_REPLAY
/* The driver select: one panel per player, in its view, with the portrait, "< name >" in the driver's colour, the
 * pack's name, the driver's number of all, whether the player has confirmed, the track with a small map, whether the
 * music is on, and the rivals' level when there are any. In a view lower than a panel the level takes the map's place, and
 * the track's name the pack's line; the lines below it may not fit. */
static void layout_select(text_buffer *t, const char *counter) {
  const int players = lineup.players;
  char line[64];
  const struct kart_texture *tex[PORTRAITS];
  int px[PORTRAITS], py[PORTRAITS], top[PORTRAITS];
  for (int p = 0; p < players; p++) {
    const viewport_rect *r = &rects[p];
    top[p] = r->y + (r->h > SELECT_HEIGHT ? (r->h - SELECT_HEIGHT) / 2 : 4);
    tex[p] = &packs_drivers[lineup.choice[p]].portrait;
    px[p] = r->x + r->w / 2 - SELECT_PORTRAIT / 2;
    py[p] = top[p] + 40;
  }
  begin_text(t, players, tex, px, py, SELECT_PORTRAIT);
  for (int p = 0; p < players; p++) {
    const viewport_rect *r = &rects[p];
    const struct kart_driver *d = &packs_drivers[lineup.choice[p]];
    const int cx = r->x + r->w / 2, y = top[p], low = r->h < SELECT_HEIGHT;
    snprintf(line, sizeof line, "PLAYER %d", p + 1);
    add_centred(t, line, cx, y, 3, white);
    snprintf(line, sizeof line, "< %s >", d->name);
    add_centred(t, line, cx, y + 40 + SELECT_PORTRAIT + 12, 3, d->color);
    if (!low) add_centred(t, packs_list[d->pack].name, cx, y + 40 + SELECT_PORTRAIT + 48, 2, white);
    snprintf(line, sizeof line, "DRIVER %d/%d", lineup.choice[p] + 1, packs_driver_count);
    add_centred(t, line, cx, y + 40 + SELECT_PORTRAIT + 72, 2, white);
    if (ready[p]) add_centred(t, "READY  CIRCLE: CHANGE", cx, y + 40 + SELECT_PORTRAIT + 108, 2, yellow);
    else add_centred(t, "CROSS: READY", cx, y + 40 + SELECT_PORTRAIT + 108, 2, white);
    /* Without the colon the longest name still fits a quadrant at 720x480. */
    snprintf(line, sizeof line, "%s%s", ready[p] ? "" : low ? "TRIANGLE " : "TRIANGLE: ", track_names[track]);
    add_centred(t, line, cx, y + 40 + SELECT_PORTRAIT + (low ? 48 : 132), 2, white);
    if (players < RACE_MAX_KARTS && low) {
      /* Three lines right of the portrait, as wide as those on its left; the first is empty when ready. */
      snprintf(line, sizeof line, "%s\nRIVALS\n%s", ready[p] ? "" : "UP/DN", level_names[level]);
      add_text(t, line, cx + SELECT_PORTRAIT / 2 + 8, y + 74, 2, white);
    } else if (players < RACE_MAX_KARTS) {
      snprintf(line, sizeof line, "%sRIVALS %s", ready[p] ? "" : "UP DOWN: ", level_names[level]);
      add_centred(t, line, cx, y + 40 + SELECT_PORTRAIT + 156, 2, white);
    }
    /* Three lines left of the portrait: 96 pixels, which a quadrant at 720x480 has too. */
    snprintf(line, sizeof line, "SQUARE\nMUSIC\n%s", sound.music_on ? "ON" : "OFF");
    add_text(t, line, cx - SELECT_PORTRAIT / 2 - 8 - 6 * 16, y + 74, 2, white);
    for (int i = 0; i < MAP_DOTS && !low; i++) {
      int x, z;
      scene_map_dot(&tracks[track], i, MAP_DOTS, MAP_SIZE, &x, &z);
      /* The font's full stop is a dot of 2 pixels, 3 across and 5 down in its cell. */
      add_text(t, ".", cx + SELECT_PORTRAIT / 2 + 40 + x - 3, y + 48 + z - 5, 1, i == 0 ? yellow : white);
    }
  }
  add_text(t, counter, video_width() - 13 * 16 - 12, video_height() - 28, 2, white);
}

static void draw_select(const char *counter, int buffer) {
  gcmContextData *context = video_context();
  text_buffer *t = &texts[buffer];
  layout_select(t, counter);
  video_begin_frame();
  video_clear_screen(SELECT_BACKGROUND);
  video_clear_depth();
  draw_dividers();
  draw_text(context, t);
}
#endif

/* TTY lines for what the last race_step did. Of rivals only the finish is printed. */
static void race_events(void) {
  const uint32_t ev = race.events;
  if (ev == 0) return;
  if (ev & RACE_EV_GO) printf("kart: go\n");
  for (int i = 0; i < race.karts_count; i++) {
    const struct kart *k = &race.karts[i];
    if (i >= lineup.players) {
      if (ev & RACE_EV_FINISH(i)) {
        char time[16];
        format_time(time, sizeof time, k->finish_time);
        printf("kart: rival %d finished %s %s\n", i + 1, ordinal(k->place), time);
      }
      continue;
    }
    if (ev & RACE_EV_LAP(i)) printf("kart: player %d lap %d\n", i + 1, (int)k->lap);
    if (ev & RACE_EV_FINISH(i)) {
      char time[16];
      format_time(time, sizeof time, k->finish_time);
      printf("kart: player %d finished %s %s\n", i + 1, ordinal(k->place), time);
    }
  }
  if (ev & RACE_EV_OVER) printf("kart: race over\n");
  fflush(stdout);
}

/* One tick: players_inputs holds the players' inputs, and the rivals' are added here, for every build. */
static void tick(const struct kart_input players_inputs[RACE_MAX_KARTS]) {
  struct kart_input inputs[RACE_MAX_KARTS];
  memcpy(inputs, players_inputs, sizeof inputs);
  bots_drive(&rivals, &race, lineup.players, inputs);
  memcpy(prev_karts, race.karts, sizeof prev_karts);
  race_step(&race, inputs);
  ticker_lock();
  kart_sound_tick(&sound, &race, lineup.players);
  ticker_unlock();
  race_events();
}

#if defined(KART_PADS) || defined(KART_RIVALS_TEST)
static void print_track(void) { printf("kart: track %s\n", track_names[track]); }
#endif

/* The TTY's lines about players from first on. The replay build does not print drivers. */
static void print_players(int first) {
  printf("kart: players %d\n", lineup.players);
#ifndef KART_REPLAY
  for (int p = first; p < lineup.players; p++)
    printf("kart: player %d drives %s (%s)\n", p + 1, driver_of(p)->name, packs_list[driver_of(p)->pack].name);
#else
  (void)first;
#endif
}

/* A new race of 4 karts on the chosen track for the players in lineup, whose pads and choices stay as they are. seed
 * makes the rivals' race another one each time. */
static void start_race(uint32_t seed) {
  lineup_start(&lineup, packs_driver_count);
  race_init(&race, &tracks[track], RACE_MAX_KARTS);
  bots_init(&rivals, &tracks[track], level, seed);
  ticker_lock();
  kart_sound_race(&sound, &race, track, lineup.players);
  ticker_unlock();
  memcpy(prev_karts, race.karts, sizeof prev_karts);
  set_layout(lineup.players);
  paused = 0;
#ifdef KART_PADS
  print_track();
#endif
  print_players(0);
  if (lineup.players < RACE_MAX_KARTS)
    printf("kart: rivals %d %s seed %u\n", RACE_MAX_KARTS - lineup.players, level_names[level], (unsigned)seed);
  fflush(stdout);
}

#if defined(KART_PADS) || defined(KART_RIVALS_TEST)
/* Pads that connect during the countdown join after the players already in, each taking over a rival's kart; the
 * countdown runs on. */
static void join_race(const int connected[LINEUP_PADS]) {
  const int before = lineup_join_race(&lineup, connected);
  if (before < 0) return;
  set_layout(lineup.players);
  print_players(before);
  fflush(stdout);
}
#endif

#ifdef KART_PADS
static void connected_pads(int out[LINEUP_PADS]) {
  for (int i = 0; i < LINEUP_PADS; i++) out[i] = pads[i].connected;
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

/* Starts the driver select with the connected pads in order (pad 1 alone when none), each player on its last
 * choice, nobody confirmed. */
static void begin_select(void) {
  int connected[LINEUP_PADS];
  connected_pads(connected);
  lineup_begin(&lineup, connected);
  for (int p = 0; p < RACE_MAX_KARTS; p++) ready[p] = 0;
  for (int i = 0; i < INPUT_PLAYERS; i++) stick_dir[i] = LINEUP_CENTRE;
  set_layout(lineup.players);
  paused = 0;
  selecting = 1;
}

/* The direction pad i has just pressed on its D-pad, or with its stick past STICK_EDGE, else LINEUP_CENTRE. */
static int direction_press(int i) {
  const int press = lineup_stick_press(&stick_dir[i], pads[i].lx, pads[i].ly, STICK_EDGE);
  if (pads[i].pressed & INPUT_LEFT) return LINEUP_LEFT;
  if (pads[i].pressed & INPUT_RIGHT) return LINEUP_RIGHT;
  if (pads[i].pressed & INPUT_UP) return LINEUP_UP;
  if (pads[i].pressed & INPUT_DOWN) return LINEUP_DOWN;
  return press;
}

/* One frame of the select: pads that connect join with the first driver (as during the countdown, no player moves
 * to another pad or view); left and right change the driver across all packs, up and down the rivals' level, Triangle
 * the track, Cross confirms, Circle un-confirms. A player who has confirmed changes none of them. Square turns the
 * music off and on, also for those who have confirmed. Returns 1 when every player has confirmed. */
static int select_step(void) {
  int connected[LINEUP_PADS];
  connected_pads(connected);
  const int before = lineup_join_select(&lineup, connected);
  if (before >= 0) {
    for (int p = before; p < lineup.players; p++) ready[p] = 0;
    set_layout(lineup.players);
  }
  int triangle[RACE_MAX_KARTS] = {0}, square[RACE_MAX_KARTS] = {0}, press[RACE_MAX_KARTS] = {0}, harder[RACE_MAX_KARTS] = {0};
  for (int p = 0; p < lineup.players; p++) {
    triangle[p] = (pads[lineup.pad[p]].pressed & INPUT_TRIANGLE) != 0;
    square[p] = (pads[lineup.pad[p]].pressed & INPUT_SQUARE) != 0;
    press[p] = direction_press(lineup.pad[p]); /* once a frame: it remembers the stick */
    harder[p] = press[p] == LINEUP_UP ? 1 : press[p] == LINEUP_DOWN ? -1 : 0;
  }
  track = lineup_next_track(track, TRACKS, lineup.players, ready, triangle);
  level = lineup_next_level(level, BOTS_LEVELS, lineup.players, ready, harder);
  ticker_lock();
  kart_sound_select(&sound, track);
  kart_sound_music(&sound, kart_sound_press(sound.music_on, lineup.players, square));
  ticker_unlock();
  int all = lineup.players > 0;
  for (int p = 0; p < lineup.players; p++) {
    const struct input_player *pl = &pads[lineup.pad[p]];
    if (!ready[p]) {
      const int move = press[p] == LINEUP_LEFT ? -1 : press[p] == LINEUP_RIGHT ? 1 : 0;
      lineup.choice[p] = (lineup.choice[p] + move + packs_driver_count) % packs_driver_count;
    }
    if (pl->pressed & INPUT_CROSS) ready[p] = 1;
    if (pl->pressed & INPUT_CIRCLE) ready[p] = 0;
    if (!ready[p]) all = 0;
  }
  return all;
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
#ifndef KART_RIVALS_TEST
static uint64_t sound_hash = RACE_HASH_START; /* FNV-1a, as race_hash, over the floats' bits */
#endif

static void sim_pump(uint32_t frame) {
  unsigned due[AUDIO_RING_MAX_BLOCKS];
  const unsigned n = audio_ring_due(&sim_ring, (unsigned)((frame * SIM_ADVANCE) % SIM_BLOCKS), due);
  for (unsigned i = 0; i < n; i++) {
    float *const block = sim_port + (size_t)due[i] * 2 * 256;
    mixer_render(&mixer, block, 256);
#ifndef KART_RIVALS_TEST
    for (int k = 0; k < 2 * 256; k++) {
      uint32_t v;
      memcpy(&v, &block[k], 4);
      sound_hash = (sound_hash ^ v) * 0x100000001b3ull;
    }
#endif
  }
}
#endif

#ifdef KART_RIVALS_TEST
/* Test race n, 1 to 3: n players against level n - 1, on the first track. Race 4 is race 2 again on the second track.
 * The second player of races 2 and 4 joins during the countdown. */
static void rivals_test_start(int n, struct bots *test_players) {
  track = n == RIVALS_TEST_TRACK2 ? TRACK_COPPER_QUARRY : TRACK_HAYFIELD;
  if (n == RIVALS_TEST_TRACK2) {
    n = 2;
    print_track(); /* only here: the lines of the first three races are those of 047 */
  }
  const int start[LINEUP_PADS] = {1, n >= 3, n >= 3, 0};
  lineup_begin(&lineup, start);
  level = n - 1;
  bots_init(test_players, &tracks[track], BOTS_NORMAL, RIVALS_TEST_PLAYERS_SEED + (uint32_t)n);
  start_race((uint32_t)n);
}
#elif !defined(KART_PADS)
static const int four_pads[LINEUP_PADS] = {1, 1, 1, 1};
#endif

int main(void) {
  uint32_t frames = 0;

  printf("kart: start\n");
  fflush(stdout);
  for (int i = 0; i < TRACKS; i++) {
    if (track_init(&tracks[i], i) == 0) continue;
    printf("kart: error the track's segments are too close\n");
    fflush(stdout);
    sysProcessExit(1);
  }
  if (video_init("kart") != 0 || screen_init() != 0 || packs_load_default(default_kpk, default_kpk_size) != 0) {
    fflush(stdout);
    sysProcessExit(1);
  }
#ifdef KART_PACKS_TEST
  packs_test_setup(pack_test_kpk, (uint32_t)pack_test_kpk_size);
#endif
#ifndef KART_REPLAY
  packs_scan();
  packs_print();
#endif
#ifdef KART_PACKS_TEST
  packs_test_cleanup();
  printf("kart: test folders left %d\n", packs_test_left());
#endif
  /* Player p starts on driver p (the default pack's four karts in 017's colours). */
  for (int p = 0; p < RACE_MAX_KARTS; p++) lineup.choice[p] = p % packs_driver_count;
  mixer_init(&mixer);
  kart_sound_init(&sound, &mixer);
#ifdef KART_REPLAY
  audio_ring_init(&sim_ring, SIM_BLOCKS, SIM_LEAD);
  printf("kart: audio simulated\n");
#elif !defined(KART_PACKS_TEST)
  const int audio = audio_open(&mixer) == 0;
  if (audio) printf("kart: audio port open\n");
  const int threaded = audio && ticker_start(audio_pump, PUMP_US) == 0; /* else each frame pumps */
#endif
  fflush(stdout);
  const int pad_rc = pad_init();
  if (pad_rc != 0) {
    printf("kart: error pad ioPadInit %08x\n", (unsigned)pad_rc);
    fflush(stdout);
  }
  sysUtilRegisterCallback(0, sysutil_callback, NULL);

#ifdef KART_RIVALS_TEST
  int test_race = 1;
  struct bots test_players;
  pad_read(pads);
  rivals_test_start(test_race, &test_players);
#elif defined(KART_REPLAY)
  struct replay replay;
  replay_start(&replay, replay1, (int32_t)(sizeof replay1 / sizeof replay1[0]));
  pad_read(pads);
  lineup_begin(&lineup, four_pads);
  start_race(0);
#elif defined(KART_PACKS_TEST)
  /* A scripted select: 4 players, whatever pads there are. */
  pad_read(pads);
  lineup_begin(&lineup, four_pads);
  for (int p = 0; p < RACE_MAX_KARTS; p++) ready[p] = 0;
  set_layout(lineup.players);
  selecting = 1;
#else
  pad_read(pads);
  begin_select();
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

#ifdef KART_RIVALS_TEST
    if ((test_race == 2 || test_race == RIVALS_TEST_TRACK2) && race.state == RACE_COUNTDOWN && race.tick > 0) {
      const int two[LINEUP_PADS] = {1, 1, 0, 0};
      join_race(two);
    }
    for (int s = 0; s < KART_REPLAY_TICKS_PER_FRAME && race.state != RACE_OVER; s++) {
      struct kart_input inputs[RACE_MAX_KARTS];
      bots_drive(&test_players, &race, 0, inputs);
      tick(inputs);
    }
    const int alpha = 0;
    sim_pump(frames);
#elif defined(KART_REPLAY)
    for (int s = 0; s < KART_REPLAY_TICKS_PER_FRAME && race.state != RACE_OVER; s++)
      tick(replay_inputs(&replay, race.tick));
    const int alpha = 0;
    sim_pump(frames);
#elif defined(KART_PACKS_TEST)
    /* Everyone confirms the first driver after a few frames of the select; the race is drawn but never run. */
    if (selecting && frames == PACKS_TEST_SELECT_FRAMES) {
      for (int p = 0; p < lineup.players; p++) {
        lineup.choice[p] = 0;
        ready[p] = 1;
      }
      selecting = 0;
      start_race(0);
    }
    if (frames == PACKS_TEST_SELECT_FRAMES + PACKS_TEST_RACE_FRAMES) break;
    if (!selecting) {
      const struct kart_input none[RACE_MAX_KARTS] = {{0, 0, 0}, {0, 0, 0}, {0, 0, 0}, {0, 0, 0}};
      tick(none); /* one countdown tick a frame: no GO, no TTY line */
    }
    const int alpha = 0;
#else
    const int steps = fixedstep_advance(&step, now_us(freq));
    if (selecting) {
      /* The select: logic ticks are not run (the steps are dropped), so the race starts with no backlog. */
      if (select_step()) {
        selecting = 0;
        start_race(frames);
      }
    } else {
      int start_pressed = 0;
      for (int p = 0; p < INPUT_PLAYERS; p++)
        if ((pads[p].pressed & INPUT_START) && !(pads[p].held & INPUT_SELECT)) start_pressed = 1;
      if (start_pressed) {
        if (race.state == RACE_OVER || lineup_all_finished(&race, lineup.players)) begin_select();
        else {
          paused = !paused;
          ticker_lock();
          kart_sound_pause(&sound, paused);
          ticker_unlock();
        }
      }
    }
    /* A pad that drops during the countdown changes nothing until the next race; pads that connect after GO wait for
     * the next race. */
    if (!selecting && race.state == RACE_COUNTDOWN && !paused) {
      int connected[LINEUP_PADS];
      connected_pads(connected);
      join_race(connected);
    }
    if (!paused && !selecting) {
      for (int s = 0; s < steps; s++) {
        struct kart_input inputs[RACE_MAX_KARTS];
        for (int p = 0; p < RACE_MAX_KARTS; p++) {
          const struct kart_input none = {0, 0, 0};
          inputs[p] = p < lineup.players ? pad_input(&pads[lineup.pad[p]]) : none;
        }
        tick(inputs);
      }
    }
    const int alpha = paused || race.state == RACE_OVER ? 1000 : fixedstep_alpha(&step);
    if (!threaded) audio_pump();
#endif

    counter_text(counter, sizeof counter, recent_sum, freq, recent_count);
#ifndef KART_REPLAY
    if (selecting) draw_select(counter, (int)(frames % TEXT_BUFFERS));
    else
#endif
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
#if !defined(KART_REPLAY) && !defined(KART_PACKS_TEST)
      printf("kart: frame time avg %llu us over %u frames, dropped %llu\n",
             (unsigned long long)(window_ticks * 1000000ull / (freq * window)), (unsigned)window,
             (unsigned long long)step.dropped);
      fflush(stdout);
#endif
      window_ticks = 0;
      window = 0;
    }
#ifdef KART_RIVALS_TEST
    if (race.state == RACE_OVER) {
      printf("kart: hash %016" PRIx64 "\n", race_hash(&race));
      fflush(stdout);
      if (test_race == RIVALS_TEST_RACES) {
        printf("kart: sounds finished %u\n", (unsigned)mixer.finished);
        break;
      }
      rivals_test_start(++test_race, &test_players);
    }
#elif defined(KART_REPLAY)
    if (race.state == RACE_OVER) {
      printf("kart: hash %016" PRIx64 "\n", race_hash(&race));
      printf("kart: %s after %d ticks\n", race.tick == KART_REPLAY1_TICKS ? "replay ended" : "replay ended early",
             (int)race.tick);
      printf("kart: sounds finished %u\n", (unsigned)mixer.finished);
      printf("kart: sound hash %016" PRIx64 "\n", sound_hash);
      break;
    }
#endif
  }

#if !defined(KART_REPLAY) && !defined(KART_PACKS_TEST)
  printf("kart: dropped %llu\n", (unsigned long long)step.dropped);
#endif
  printf("kart: done after %u frames\n", (unsigned)frames);
  video_finish();
#if !defined(KART_REPLAY) && !defined(KART_PACKS_TEST)
  ticker_stop();
  audio_close();
#endif
  sysUtilUnregisterCallback(0);
  pad_end();
  fflush(stdout);
  sysProcessExit(0);
  return 0;
}
