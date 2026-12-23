/* sdl.c: SDL2 by symbol: video, render, surfaces, events, controllers, timers and audio (tickets 034 to 038;
 * docs/translator.md, "SDL2 video and render (034)", "SDL2 render part 2 (035)", "SDL2 surfaces (036)", "SDL2
 * events, controllers and timers (037)" and "SDL2 audio (038)").
 * Included at the end of runtime.c, after nx.c, so it shares their includes and static helpers (c_alloc, c_ptr,
 * c_release, rt_fatal) and the framebuffer hook; it has no includes of its own.
 *
 * SDL2's own code is never translated. A libnx program translated with --nx-map that calls a function on the SDL
 * list (recomp.py --sdl-list) calls rt_sdl_<name> here, with its arguments and result as AAPCS64 passes them. The
 * wrappers draw with a small software renderer of this project's own (decision D24) into one 1280x720 RGBA buffer
 * in host memory (or, 035, into a target texture). SDL_RenderPresent hands that buffer to 026's framebuffer hook,
 * rt_nx_host_framebuffer, in the same byte order as framebufferEnd (R, G, B, A for each pixel). The rules are written
 * in docs/translator.md; the pixels are the same on every host. Pads, time and sound use three more groups of host
 * hooks (guest.h): rt_sdl_host_pad, rt_sdl_host_ns with rt_sdl_host_delay (037), and the four rt_sdl_host_audio_*
 * (038). Unless RT_SDL_HOST_PAD, RT_SDL_HOST_CLOCK and RT_SDL_HOST_AUDIO are defined they are defined here: no pads, a
 * virtual clock and a simulated sound device, so every lane sees the same times and makes the same samples.
 *
 * The audio callback runs on the program's own thread, inside some SDL calls (decision D25; sdl_serve).
 *
 * Arguments: the caller leaves the bits above a parameter's C type undefined, so each one is masked to its type:
 * Uint8 is (uint8_t)x[n], int and enums (int32_t)(uint32_t)x[n], Uint32 (uint32_t)x[n]; pointers are the whole
 * register. A double is all of v[n][0], a float its low 32 bits. Guest structs (SDL_Rect: 4 ints, SDL_Point: 2) are
 * read field by field with g_ld32, little-endian, as int32_t. SDL_Surface and SDL_PixelFormat (036) are guest structs
 * too, which the program reads directly, and so is SDL_Event (037), written as 56 little-endian bytes.
 *
 * Handles: SDL_Window, SDL_Renderer, SDL_Texture, SDL_Joystick and SDL_GameController pointers are guest addresses of
 * small zeroed guest heap blocks (the guest never reads them: the types are opaque). The host state for each sits in a
 * table keyed by that address.
 * A destroyed handle stays in the table, marked destroyed, until SDL_REUSE_AFTER more of its kind were destroyed; then
 * its entry, block and address serve a new object (036), so making and destroying objects forever uses bounded memory.
 * The guest's free or realloc of any block made here stops (libc.c, c_own). A wrong or destroyed handle, and any
 * unsupported argument, stops the program (exit 3) with "recomp: SDL_<name>: ...": never a silent wrong picture. Real
 * SDL returns an error code there instead; this is a documented deviation. The audio calls (038) do return SDL's error
 * where docs/translator.md says so: programs go on without sound. */

#define SDL_W 1280
#define SDL_H 720
#define SDL_STRIDE (SDL_W * 4)
#define SDL_INIT_TIMER_ 0x00000001u
#define SDL_INIT_VIDEO_ 0x00000020u
#define SDL_INIT_JOYSTICK_ 0x00000200u
#define SDL_INIT_GAMECONTROLLER_ 0x00002000u
#define SDL_INIT_EVENTS_ 0x00004000u
#define SDL_INIT_NOPARACHUTE_ 0x00100000u /* accepted and ignored */
#define SDL_INIT_AUDIO_ 0x00000010u
#define SDL_INIT_HAPTIC_ 0x00001000u /* these two run with nothing behind them, as on a Switch */
#define SDL_INIT_SENSOR_ 0x00008000u
#define SDL_INIT_ALL_                                                                                                 \
  (SDL_INIT_TIMER_ | SDL_INIT_VIDEO_ | SDL_INIT_AUDIO_ | SDL_INIT_JOYSTICK_ | SDL_INIT_GAMECONTROLLER_ |              \
   SDL_INIT_HAPTIC_ | SDL_INIT_SENSOR_ | SDL_INIT_EVENTS_)
#define SDL_RENDERER_FLAGS_ 0xfu /* SOFTWARE | ACCELERATED | PRESENTVSYNC | TARGETTEXTURE */
#define SDL_FORMAT_ARGB8888 0x16362004u
#define SDL_FORMAT_ABGR8888 0x16762004u
#define SDL_FORMAT_XRGB8888 0x16161804u
#define SDL_FORMAT_XBGR8888 0x16561804u
#define SDL_ACCESS_STATIC 0
#define SDL_ACCESS_STREAMING 1
#define SDL_ACCESS_TARGET 2
#define SDL_BLEND_NONE 0
#define SDL_BLEND_BLEND 1
#define SDL_TEXTURE_MAX 4096 /* the largest texture side accepted */
#define SDL_HANDLE_SIZE 16   /* the guest block behind a handle */
#define SDL_REUSE_AFTER 1024 /* a destroyed handle rests until this many more of its kind were destroyed */
#define SDL_SURFACE_SIZE 96  /* sizeof(SDL_Surface), the guest block behind a surface */
#define SDL_FORMAT_SIZE 56   /* sizeof(SDL_PixelFormat) */
#define SDL_SURFACE_MAX 16384 /* the largest surface side accepted */
#define SDL_SIMD_ALIGNED_ 8u /* the one surface flag set, as on a Switch */
#define SDL_EDGE_MAX (INT64_C(1) << 30) /* the furthest pixel edge accepted */
#define SDL_LINE_MAX 16384   /* the furthest line coordinate accepted */
#define SDL_ANGLE_MAX 1e12   /* the largest angle accepted, in degrees */
#define SDL_EVENT_SIZE 56    /* sizeof(SDL_Event) */
#define SDL_EVENTS_MAX 65535 /* the most events queued */
#define SDL_JOYSTICKS 8      /* always, plugged in or not */
#define SDL_AXES 4           /* a joystick's */
#define SDL_BUTTONS 28
#define SDL_STICK_PUSHED 16384 /* how far a stick goes before it presses its direction's button */
#define SDL_AXIS_NEAR 8190   /* 32767 / 4 - 1: how near the centre an axis's second change may start it again */
#define SDL_AXIS_JITTER 409  /* 32767 / 80: the change an axis ignores until its first event */
#define SDL_READ_NS 1000     /* what a read of the virtual clock adds to it */
#define SDL_FRAME_NS 16666667 /* and an SDL_RenderPresent */
/* The event types the runtime makes or treats apart. */
#define SDL_QUIT_ 0x100u
#define SDL_SYSWMEVENT_ 0x201u
#define SDL_TEXTEDITING_ 0x302u
#define SDL_TEXTINPUT_ 0x303u
#define SDL_JOYAXISMOTION_ 0x600u
#define SDL_JOYBUTTONDOWN_ 0x603u
#define SDL_JOYBUTTONUP_ 0x604u
#define SDL_JOYBATTERYUPDATED_ 0x607u
#define SDL_CONTROLLERAXISMOTION_ 0x650u
#define SDL_CONTROLLERBUTTONDOWN_ 0x651u
#define SDL_CONTROLLERBUTTONUP_ 0x652u
#define SDL_CONTROLLERDEVICEADDED_ 0x653u
#define SDL_AUDIODEVICEADDED_ 0x1100u
#define SDL_POLLSENTINEL_ 0x7f00u
/* Audio (038). A format: the low byte is a sample's bits, and three flags. */
#define SDL_AUDIO_FLOAT 0x0100u
#define SDL_AUDIO_BIG 0x1000u
#define SDL_AUDIO_SIGNED 0x8000u
#define SDL_AUDIO_S16LSB 0x8010u
#define SDL_AUDIO_RATE 48000      /* the host's frames a second */
#define SDL_AUDIO_CHUNK 256       /* the most frames in one write */
#define SDL_AUDIO_SAMPLES_MAX 32768
#define SDL_AUDIO_FREQ_MIN 4000
#define SDL_AUDIO_FREQ_MAX 192000
#define SDL_AUDIO_ALLOW_FORMAT 2 /* SDL_AUDIO_ALLOW_FORMAT_CHANGE */
#define SDL_AUDIO_ALLOW_SAMPLES 8 /* SDL_AUDIO_ALLOW_SAMPLES_CHANGE */
#define SDL_AUDIO_SPEC_SIZE 32    /* sizeof(SDL_AudioSpec) */
#define SDL_AUDIO_DELAY 10        /* ms: the longest piece of an SDL_Delay with a device open */
#define SDL_AUDIO_DRAIN 8         /* the pieces a close waits for once the sound has ended */
#define SDL_AUDIO_DEAD 100        /* the asks in a row for no frames after which a close gives up on the host's device */

enum { SDL_K_WINDOW = 1, SDL_K_RENDERER, SDL_K_TEXTURE, SDL_K_SURFACE, SDL_K_JOYSTICK, SDL_K_CONTROLLER, SDL_KINDS };
static const char *const sdl_kind_names[] = {"",        "window",   "renderer",  "texture",
                                             "surface", "joystick", "controller"};

/* The subsystems, in the order SDL starts them, and the order it ends them in. */
enum {
  SDL_SUB_EVENTS, SDL_SUB_TIMER, SDL_SUB_VIDEO, SDL_SUB_AUDIO, SDL_SUB_JOYSTICK, SDL_SUB_GAMECONTROLLER,
  SDL_SUB_HAPTIC, SDL_SUB_SENSOR, SDL_SUBS
};
static const uint32_t sdl_sub_flags[SDL_SUBS] = {SDL_INIT_EVENTS_, SDL_INIT_TIMER_,    SDL_INIT_VIDEO_,
                                                 SDL_INIT_AUDIO_,  SDL_INIT_JOYSTICK_, SDL_INIT_GAMECONTROLLER_,
                                                 SDL_INIT_HAPTIC_, SDL_INIT_SENSOR_};
static const uint8_t sdl_sub_ends[SDL_SUBS] = {SDL_SUB_SENSOR, SDL_SUB_GAMECONTROLLER, SDL_SUB_JOYSTICK, SDL_SUB_HAPTIC,
                                               SDL_SUB_AUDIO,  SDL_SUB_VIDEO,          SDL_SUB_TIMER,    SDL_SUB_EVENTS};

typedef struct {
  uint64_t addr; /* the guest handle */
  int kind;
  int dead;      /* destroyed, and not reused yet */
  void *obj;     /* the host state; NULL once destroyed */
  uint32_t next; /* while dead: the one of its kind destroyed next, as an index + 1, or 0 */
} sdl_handle;

/* The destroyed handles of a kind, oldest first, linked through next. Indexes + 1 into sdl_handles (0: none), never
 * pointers: the table moves when it grows. */
typedef struct {
  uint32_t head, tail;
  size_t count;
} sdl_queue;

typedef struct {
  uint64_t renderer; /* its live renderer's handle, or 0 */
} sdl_window;

/* The half-open pixel box [x0, x1) x [y0, y1), in 64 bits so that no subtraction overflows. */
typedef struct {
  int64_t x0, y0, x1, y1;
} sdl_box;

/* How the program's coordinates become target pixels (docs/translator.md, "SDL2 render part 2 (035)"). */
typedef struct {
  int64_t vx, vy, vw, vh; /* the viewport, in target pixels; a vw or vh of 0 or less leaves nothing to draw on */
  float sx, sy;           /* the scale */
  int clipped;            /* whether the clip box applies */
  sdl_box clip;           /* in pixels, relative to the viewport */
} sdl_view;

typedef struct {
  uint64_t window;
  uint8_t color[4]; /* the draw colour, R, G, B, A */
  int blend;        /* the draw blend mode */
  uint8_t *fb;      /* the screen: SDL_W x SDL_H, R, G, B, A in memory order */
  uint8_t *px;      /* the current target's pixels, tw x th in the same layout: fb, or a target texture's */
  int32_t tw, th;
  sdl_view view;    /* the current target's view */
  uint64_t target;  /* the target texture's handle, or 0 for the screen */
  sdl_view screen;  /* the screen's view, kept while a texture is the target */
} sdl_renderer;

typedef struct {
  uint64_t renderer;
  uint32_t format;
  int access, w, h;
  int blend;
  uint8_t mod;              /* the alpha mod */
  uint8_t cmod[3];          /* the colour mods, R, G, B */
  uint8_t opaque;           /* 255 for the X formats, whose alpha is 255 whatever rgba holds; else 0 */
  uint8_t *rgba;            /* host copy: w x h, R, G, B, A */
  uint64_t buf;             /* streaming: the guest buffer LockTexture hands out (w * h * 4 bytes), else 0 */
  int locked, lx, ly, lw, lh; /* the locked rect */
} sdl_texture;

/* A pixel format, 4 bytes a pixel in guest memory: R, G and B at these offsets, A (or the unused X) at 3. */
typedef struct {
  uint32_t format;
  uint8_t r, g, b;
  uint8_t alpha;   /* whether byte 3 is alpha */
  uint64_t addr;   /* its guest SDL_PixelFormat, made on first use and never freed; or 0 */
  uint32_t live;   /* the live surfaces with this format */
} sdl_format;

static sdl_format sdl_formats[] = {{SDL_FORMAT_ARGB8888, 2, 1, 0, 1, 0, 0},
                                   {SDL_FORMAT_ABGR8888, 0, 1, 2, 1, 0, 0},
                                   {SDL_FORMAT_XRGB8888, 2, 1, 0, 0, 0, 0},
                                   {SDL_FORMAT_XBGR8888, 0, 1, 2, 0, 0, 0}};
#define SDL_NFORMATS (sizeof sdl_formats / sizeof sdl_formats[0])

/* What the runtime keeps about a surface; the guest's SDL_Surface must agree with the first four (sdl_get_surface). The
 * pixels exist only in guest memory. */
typedef struct {
  sdl_format *f;
  int32_t w, h;
  uint64_t pixels; /* w * h * 4 bytes of guest heap, or 0 when a side is 0 */
  int blend;
  uint8_t mod;     /* the alpha mod */
  uint8_t cmod[3]; /* the colour mods, R, G, B */
  int keyed;       /* whether the colour key applies */
  uint32_t key;
} sdl_surface;

static sdl_handle *sdl_handles;
static size_t sdl_nhandles, sdl_caphandles;
static uint32_t *sdl_hash;   /* address to entry index + 1, 0 for empty: open addressing, 2^sdl_hash_bits slots */
static unsigned sdl_hash_bits;
static sdl_queue sdl_dead[SDL_KINDS];
static uint64_t sdl_error_str; /* the guest's empty error string, made once */

_Noreturn static void sdl_unsupported(const char *name, const char *what, uint64_t at)
{
  fprintf(stderr, "recomp: %s: %s is not supported (call at 0x%llx)\n", name, what, (unsigned long long)at);
  rt_fatal();
}

static void *sdl_host_alloc(size_t n, const char *name, uint64_t at)
{
  void *p = calloc(1, n);
  if (!p) {
    fprintf(stderr, "recomp: %s: out of host memory (call at 0x%llx)\n", name, (unsigned long long)at);
    rt_fatal();
  }
  return p;
}

/* A zeroed guest heap block of n bytes, marked as the runtime's: the guest cannot free it. */
static uint64_t sdl_guest_alloc(uint64_t n, const char *name, uint64_t at)
{
  uint64_t a = c_alloc(n, at);
  if (!a) {
    fprintf(stderr, "recomp: %s: out of guest heap for %llu bytes (call at 0x%llx)\n", name, (unsigned long long)n,
            (unsigned long long)at);
    rt_fatal();
  }
  c_own(a);
  memset(c_ptr(a, n, at), 0, (size_t)n);
  return a;
}

/* The slot of an address in sdl_hash: its entry's, or the empty one where it would go. Addresses are 16-byte aligned
 * and never leave the table, so there is no removal. */
static size_t sdl_slot(uint64_t addr)
{
  const size_t mask = ((size_t)1 << sdl_hash_bits) - 1;
  size_t i = (size_t)(((addr >> 4) * UINT64_C(0x9e3779b97f4a7c15)) >> (64 - sdl_hash_bits));
  while (sdl_hash[i] && sdl_handles[sdl_hash[i] - 1].addr != addr)
    i = (i + 1) & mask;
  return i;
}

/* Room for one more entry: the table doubles when full, and the hash table with it, so it is at most half full. */
static void sdl_grow(const char *name, uint64_t at)
{
  if (sdl_nhandles < sdl_caphandles)
    return;
  const unsigned bits = sdl_caphandles ? sdl_hash_bits + 1 : 5;
  const size_t cap = (size_t)1 << (bits - 1);
  sdl_handle *h = realloc(sdl_handles, cap * sizeof *h);
  if (!h) {
    fprintf(stderr, "recomp: %s: out of host memory (call at 0x%llx)\n", name, (unsigned long long)at);
    rt_fatal();
  }
  sdl_handles = h;
  sdl_caphandles = cap;
  free(sdl_hash);
  sdl_hash = sdl_host_alloc(((size_t)1 << bits) * sizeof *sdl_hash, name, at);
  sdl_hash_bits = bits;
  for (size_t i = 0; i < sdl_nhandles; i++)
    sdl_hash[sdl_slot(sdl_handles[i].addr)] = (uint32_t)(i + 1);
}

/* A new handle of a kind for obj: the oldest destroyed one of that kind once it has rested, its block zeroed, else a
 * new entry with a new block. */
static uint64_t sdl_new_handle(int kind, void *obj, const char *name, uint64_t at)
{
  const uint64_t size = kind == SDL_K_SURFACE ? SDL_SURFACE_SIZE : SDL_HANDLE_SIZE;
  sdl_queue *q = &sdl_dead[kind];
  sdl_handle *h;
  if (q->count > SDL_REUSE_AFTER) {
    h = &sdl_handles[q->head - 1];
    q->head = h->next;
    q->count--;
    memset(c_ptr(h->addr, size, at), 0, (size_t)size);
  } else {
    sdl_grow(name, at);
    const uint64_t addr = sdl_guest_alloc(size, name, at);
    const size_t slot = sdl_slot(addr);
    h = &sdl_handles[sdl_nhandles++];
    h->addr = addr;
    sdl_hash[slot] = (uint32_t)sdl_nhandles;
  }
  h->kind = kind;
  h->dead = 0;
  h->obj = obj;
  h->next = 0;
  return h->addr;
}

/* Marks a handle destroyed, its host state already freed, and queues it for reuse. */
static void sdl_retire(sdl_handle *h)
{
  sdl_queue *q = &sdl_dead[h->kind];
  const uint32_t id = (uint32_t)(h - sdl_handles) + 1;
  h->obj = NULL;
  h->dead = 1;
  h->next = 0;
  if (q->count++)
    sdl_handles[q->tail - 1].next = id;
  else
    q->head = id;
  q->tail = id;
}

/* The entry of an address, live or destroyed, or NULL. The pointer is good until the next new handle. */
static sdl_handle *sdl_find(uint64_t addr)
{
  if (!sdl_nhandles)
    return NULL;
  const uint32_t id = sdl_hash[sdl_slot(addr)];
  return id ? &sdl_handles[id - 1] : NULL;
}

/* The live object of a kind behind a handle; anything else stops. */
static void *sdl_get(uint64_t addr, int kind, const char *name, uint64_t at)
{
  sdl_handle *h = sdl_find(addr);
  if (!h || h->kind != kind) {
    fprintf(stderr, "recomp: %s: 0x%llx is not a %s (call at 0x%llx)\n", name, (unsigned long long)addr,
            sdl_kind_names[kind], (unsigned long long)at);
    rt_fatal();
  }
  if (h->dead) {
    fprintf(stderr, "recomp: %s: the %s 0x%llx was destroyed (call at 0x%llx)\n", name, sdl_kind_names[kind],
            (unsigned long long)addr, (unsigned long long)at);
    rt_fatal();
  }
  return h->obj;
}

/* ---- Destruction: the handle stays, marked destroyed (sdl_retire) */

/* Draws on the screen again, with the view it had. */
static void sdl_target_screen(sdl_renderer *r)
{
  if (!r->target)
    return;
  r->target = 0;
  r->px = r->fb;
  r->tw = SDL_W;
  r->th = SDL_H;
  r->view = r->screen;
}

static void sdl_kill_texture(sdl_handle *h, uint64_t at)
{
  sdl_texture *t = h->obj;
  sdl_handle *rh = sdl_find(t->renderer);
  if (rh && !rh->dead && ((sdl_renderer *)rh->obj)->target == h->addr) /* the current target: back to the screen */
    sdl_target_screen(rh->obj);
  free(t->rgba);
  if (t->buf)
    c_release_owned(t->buf, at);
  free(t);
  sdl_retire(h);
}

static void sdl_kill_renderer(sdl_handle *h, uint64_t at)
{
  sdl_renderer *r = h->obj;
  for (size_t i = 0; i < sdl_nhandles; i++) /* SDL destroys a renderer's textures with it */
    if (!sdl_handles[i].dead && sdl_handles[i].kind == SDL_K_TEXTURE &&
        ((sdl_texture *)sdl_handles[i].obj)->renderer == h->addr)
      sdl_kill_texture(&sdl_handles[i], at);
  sdl_handle *w = sdl_find(r->window);
  if (w && !w->dead)
    ((sdl_window *)w->obj)->renderer = 0;
  free(r->fb);
  free(r);
  sdl_retire(h);
}

static void sdl_kill_window(sdl_handle *h, uint64_t at)
{
  sdl_window *w = h->obj;
  if (w->renderer) { /* SDL destroys a window's renderer with it */
    sdl_handle *r = sdl_find(w->renderer);
    if (r && !r->dead)
      sdl_kill_renderer(r, at);
  }
  free(w);
  sdl_retire(h);
}

/* ---- Guest structs and the renderer's helpers */

typedef struct {
  int32_t x, y, w, h;
} sdl_rect;

/* An SDL_Rect in guest memory: 4 little-endian ints. */
static sdl_rect sdl_read_rect(uint64_t addr, uint64_t at)
{
  sdl_rect r;
  c_ptr(addr, 16, at);
  r.x = (int32_t)(uint32_t)g_ld32(addr, at);
  r.y = (int32_t)(uint32_t)g_ld32(addr + 4, at);
  r.w = (int32_t)(uint32_t)g_ld32(addr + 8, at);
  r.h = (int32_t)(uint32_t)g_ld32(addr + 12, at);
  return r;
}

/* a = a intersected with [0, w) x [0, h), in 64 bits (no overflow); whether anything is left. */
static int sdl_clip(sdl_rect *a, int32_t w, int32_t h)
{
  int64_t x0 = a->x, y0 = a->y, x1 = (int64_t)a->x + a->w, y1 = (int64_t)a->y + a->h;
  if (a->w <= 0 || a->h <= 0)
    return 0;
  if (x0 < 0)
    x0 = 0;
  if (y0 < 0)
    y0 = 0;
  if (x1 > w)
    x1 = w;
  if (y1 > h)
    y1 = h;
  if (x0 >= x1 || y0 >= y1)
    return 0;
  a->x = (int32_t)x0;
  a->y = (int32_t)y0;
  a->w = (int32_t)(x1 - x0);
  a->h = (int32_t)(y1 - y0);
  return 1;
}

/* Writes one pixel: NONE replaces R, G, B, A; BLEND is dst = (src * a + dst * (255 - a) + 127) / 255 for R, G, B
 * and dstA = a + dstA * (255 - a) / 255. */
static void sdl_put(uint8_t *d, unsigned r, unsigned g, unsigned b, unsigned a, int blend)
{
  if (blend == SDL_BLEND_NONE) {
    d[0] = (uint8_t)r;
    d[1] = (uint8_t)g;
    d[2] = (uint8_t)b;
    d[3] = (uint8_t)a;
    return;
  }
  const unsigned na = 255u - a;
  d[0] = (uint8_t)((r * a + d[0] * na + 127u) / 255u);
  d[1] = (uint8_t)((g * a + d[1] * na + 127u) / 255u);
  d[2] = (uint8_t)((b * a + d[2] * na + 127u) / 255u);
  d[3] = (uint8_t)(a + d[3] * na / 255u);
}

/* ---- The view: from the program's coordinates to target pixels */

/* The view a target of w x h starts with: the whole target, scale 1, no clip. */
static sdl_view sdl_whole_view(int32_t w, int32_t h)
{
  const sdl_view v = {0, 0, w, h, 1.0f, 1.0f, 0, {0, 0, 0, 0}};
  return v;
}

/* The largest whole number not above v, as a double (no libm: the PS3 and the hosts must agree). From 2^52 up every
 * double is whole already. */
static double sdl_whole(double v)
{
  if (!(v > -4503599627370496.0 && v < 4503599627370496.0))
    return v;
  const double t = (double)(int64_t)v;
  return t > v ? t - 1.0 : t;
}

/* sdl_whole as an integer; a value beyond +/-SDL_EDGE_MAX stops. */
static int64_t sdl_pixel(double v, const char *name, uint64_t at)
{
  const double f = sdl_whole(v);
  if (!(f >= -(double)SDL_EDGE_MAX && f <= (double)SDL_EDGE_MAX))
    sdl_unsupported(name, "a coordinate beyond 2^30 pixels", at);
  return (int64_t)f;
}

/* The target pixel of an edge in the program's coordinates: origin + floor(edge * scale + 0.5). */
static int64_t sdl_edge(int64_t edge, float scale, int64_t origin, const char *name, uint64_t at)
{
  const int64_t e = origin + sdl_pixel((double)edge * (double)scale + 0.5, name, at);
  if (e < -SDL_EDGE_MAX || e > SDL_EDGE_MAX)
    sdl_unsupported(name, "a coordinate beyond 2^30 pixels", at);
  return e;
}

/* The pixel box of a rect in the program's coordinates; whether it has any pixel. A width or height of 0 or less has
 * none (this project's rule). */
static int sdl_to_box(const sdl_renderer *r, int64_t x, int64_t y, int64_t w, int64_t h, sdl_box *b,
                      const char *name, uint64_t at)
{
  const sdl_view *v = &r->view;
  if (w <= 0 || h <= 0)
    return 0;
  b->x0 = sdl_edge(x, v->sx, v->vx, name, at);
  b->y0 = sdl_edge(y, v->sy, v->vy, name, at);
  b->x1 = sdl_edge(x + w, v->sx, v->vx, name, at);
  b->y1 = sdl_edge(y + h, v->sy, v->vy, name, at);
  return b->x0 < b->x1 && b->y0 < b->y1;
}

/* The pixel box of the guest SDL_Rect at addr, or of the whole viewport for NULL; whether it has any pixel. */
static int sdl_rect_box(const sdl_renderer *r, uint64_t addr, sdl_box *b, const char *name, uint64_t at)
{
  if (addr) {
    const sdl_rect g = sdl_read_rect(addr, at);
    return sdl_to_box(r, g.x, g.y, g.w, g.h, b, name, at);
  }
  b->x0 = r->view.vx;
  b->y0 = r->view.vy;
  b->x1 = r->view.vx + r->view.vw;
  b->y1 = r->view.vy + r->view.vh;
  return b->x0 < b->x1 && b->y0 < b->y1;
}

static void sdl_intersect(sdl_box *a, const sdl_box *b)
{
  if (a->x0 < b->x0)
    a->x0 = b->x0;
  if (a->y0 < b->y0)
    a->y0 = b->y0;
  if (a->x1 > b->x1)
    a->x1 = b->x1;
  if (a->y1 > b->y1)
    a->y1 = b->y1;
}

/* a = a clipped to the target, the viewport and the clip box; whether anything is left. */
static int sdl_view_clip(const sdl_renderer *r, sdl_box *a)
{
  const sdl_view *v = &r->view;
  const sdl_box target = {0, 0, r->tw, r->th};
  const sdl_box port = {v->vx, v->vy, v->vx + v->vw, v->vy + v->vh};
  sdl_intersect(a, &target);
  sdl_intersect(a, &port);
  if (v->clipped) {
    const sdl_box clip = {v->vx + v->clip.x0, v->vy + v->clip.y0, v->vx + v->clip.x1, v->vy + v->clip.y1};
    sdl_intersect(a, &clip);
  }
  return a->x0 < a->x1 && a->y0 < a->y1;
}

/* The address of target pixel (x, y). */
static uint8_t *sdl_at(const sdl_renderer *r, int64_t x, int64_t y)
{
  return r->px + ((size_t)y * (size_t)r->tw + (size_t)x) * 4;
}

/* Fills a pixel box inside the target with the draw colour and a blend mode. */
static void sdl_fill(sdl_renderer *r, const sdl_box *c, int blend)
{
  for (int64_t y = c->y0; y < c->y1; y++) {
    uint8_t *d = sdl_at(r, c->x0, y);
    for (int64_t x = c->x0; x < c->x1; x++, d += 4)
      sdl_put(d, r->color[0], r->color[1], r->color[2], r->color[3], blend);
  }
}

/* Fills a rect in the program's coordinates, clipped to the view, with the draw colour and blend mode. */
static void sdl_fill_rect(sdl_renderer *r, int64_t x, int64_t y, int64_t w, int64_t h, const char *name, uint64_t at)
{
  sdl_box b;
  if (sdl_to_box(r, x, y, w, h, &b, name, at) && sdl_view_clip(r, &b))
    sdl_fill(r, &b, r->blend);
}

/* The entry of a pixel format, or NULL when it is not one of the four. */
static sdl_format *sdl_format_of(uint32_t format)
{
  for (size_t i = 0; i < SDL_NFORMATS; i++)
    if (sdl_formats[i].format == format)
      return &sdl_formats[i];
  return NULL;
}

_Noreturn static void sdl_bad_format(const char *name, uint32_t format, uint64_t at)
{
  char what[40];
  snprintf(what, sizeof what, "pixel format 0x%08x", (unsigned)format);
  sdl_unsupported(name, what, at);
}

/* Converts rows of guest pixels (pitch bytes apart, from src) into the texture's host copy at (x0, y0): ABGR8888 and
 * XBGR8888 are R, G, B, A (or X) in memory on the little-endian guest; ARGB8888 and XRGB8888 are B, G, R, A (or X). */
static void sdl_convert(sdl_texture *t, sdl_rect c, uint64_t src, uint64_t pitch, uint64_t at)
{
  for (int32_t row = 0; row < c.h; row++) {
    const unsigned char *p = c_ptr(src + (uint64_t)row * pitch, (uint64_t)c.w * 4, at);
    uint8_t *d = t->rgba + ((size_t)(c.y + row) * (size_t)t->w + (size_t)c.x) * 4;
    if (t->format == SDL_FORMAT_ABGR8888 || t->format == SDL_FORMAT_XBGR8888) {
      memcpy(d, p, (size_t)c.w * 4);
    } else {
      for (int32_t x = 0; x < c.w; x++, p += 4, d += 4) {
        d[0] = p[2];
        d[1] = p[1];
        d[2] = p[0];
        d[3] = p[3];
      }
    }
  }
}

static int sdl_blend_mode(uint64_t x, const char *name, uint64_t at)
{
  const int32_t mode = (int32_t)(uint32_t)x;
  if (mode != SDL_BLEND_NONE && mode != SDL_BLEND_BLEND) {
    char what[64];
    snprintf(what, sizeof what, "blend mode 0x%x", (unsigned)mode);
    sdl_unsupported(name, what, at);
  }
  return mode;
}

/* ---- Time (037). The clock is a host hook in nanoseconds. */

#ifndef RT_SDL_HOST_CLOCK
/* The lanes' virtual clock, which only the program moves: each read, each SDL_Delay and each SDL_RenderPresent. */
static uint64_t sdl_clock;

uint64_t rt_sdl_host_ns(void)
{
  const uint64_t now = sdl_clock;
  sdl_clock += SDL_READ_NS;
  return now;
}

void rt_sdl_host_delay(uint32_t ms)
{
  sdl_clock += (uint64_t)ms * 1000000;
}
#endif

/* ---- Sound (038): the open device, its blocks and the converter. The host's device is a hook. */

#ifndef RT_SDL_HOST_AUDIO
/* The lanes' simulated device: it takes the samples at the clock's speed and throws them away. */
static rt_sdl_sim_audio sdl_sim_audio;

int rt_sdl_host_audio_open(void)
{
  rt_sdl_sim_audio_open(&sdl_sim_audio, rt_sdl_host_ns());
  return 1;
}

uint32_t rt_sdl_host_audio_wanted(void)
{
  return rt_sdl_sim_audio_wanted(&sdl_sim_audio, rt_sdl_host_ns());
}

void rt_sdl_host_audio_write(const int16_t *lr, uint32_t frames)
{
  (void)lr;
  sdl_sim_audio.held += frames;
}

void rt_sdl_host_audio_close(void)
{
}
#endif

/* An SDL_AudioSpec. */
typedef struct {
  int32_t freq;
  uint16_t format;
  uint8_t channels, silence;
  uint32_t samples; /* 16 bits in the guest's */
  uint32_t size;
  uint64_t callback, userdata;
} sdl_audio_spec;

/* The open device, all 0 when there is none. */
static struct {
  uint32_t id;         /* 1 (SDL_OpenAudio), 2 (SDL_OpenAudioDevice), or 0 */
  sdl_audio_spec spec; /* the callback's */
  int paused;
  int calling;         /* a callback is running */
  uint32_t locks;
  uint64_t buf;        /* the callback's buffer: spec.size bytes of guest heap */
  int16_t *block;      /* the last block, converted: spec.samples frames, left and right */
  uint32_t pos;        /* its next frame; spec.samples when it is used up */
  int32_t a[2], b[2];  /* the rate converter's two input frames, and its place between them */
  uint32_t r;
  int started, ended;  /* b holds a frame; there is no next one (a close) */
  uint8_t *queue;      /* SDL_QueueAudio's bytes: queued of them from first on */
  size_t first, queued, cap;
} sdl_audio;

/* The n bytes at p, a sample's, as a number: big says whether the first is the highest. */
static uint32_t sdl_sample_bits(const uint8_t *p, unsigned n, int big)
{
  uint32_t v = 0;
  for (unsigned i = 0; i < n; i++)
    v |= (uint32_t)p[i] << 8 * (big ? n - 1 - i : i);
  return v;
}

/* A float sample as SDL makes it 16 bits: limited to -1..1, times 32767, cut toward 0. A NaN gives 0. */
static int16_t sdl_float_sample(float x)
{
  if (x != x)
    return 0;
  if (x > 1.0f)
    x = 1.0f;
  if (x < -1.0f)
    x = -1.0f;
  return (int16_t)(x * 32767.0f);
}

/* The sample at p in a format (one of SDL's ten) as 16 bits. */
static int16_t sdl_sample(const uint8_t *p, uint32_t format)
{
  const uint32_t bits = sdl_sample_bits(p, (format & 0xff) / 8, (format & SDL_AUDIO_BIG) != 0);
  switch (format & ~SDL_AUDIO_BIG) {
  case 0x0008:
    return (int16_t)(((int32_t)bits - 128) * 32767 / 128);
  case 0x8008:
    return (int16_t)((int8_t)(uint8_t)bits * 32767 / 128);
  case 0x0010:
    return (int16_t)(((int32_t)bits - 32768) * 32767 / 32768);
  case 0x8010:
    return (int16_t)(uint16_t)bits;
  case 0x8020: {
    const int32_t high = (int32_t)(bits >> 8 ^ 0x800000u) - 0x800000; /* the sample >> 8, rounded down */
    return sdl_float_sample((float)high * (1.0f / 8388607.0f));
  }
  default: { /* F32 */
    float x;
    memcpy(&x, &bits, 4);
    return sdl_float_sample(x);
  }
  }
}

/* Takes up to n bytes out of the queue; returns how many. */
static uint32_t sdl_queue_take(uint8_t *to, uint32_t n)
{
  if (n > sdl_audio.queued)
    n = (uint32_t)sdl_audio.queued;
  if (n)
    memcpy(to, sdl_audio.queue + sdl_audio.first, n);
  sdl_audio.first += n;
  sdl_audio.queued -= n;
  return n;
}

/* Makes the next block: silence while paused, else the queue's bytes, or what the program's callback writes. The
 * callback is a nested run of the dispatch loop, like qsort's comparator, on the caller's stack; every guest register is
 * as it was afterwards. */
static void sdl_audio_block(guest_cpu *cpu, uint64_t at)
{
  const sdl_audio_spec *spec = &sdl_audio.spec;
  uint8_t *buf = c_ptr(sdl_audio.buf, spec->size, at);
  uint32_t got = 0;
  if (!sdl_audio.paused && !spec->callback)
    got = sdl_queue_take(buf, spec->size);
  memset(buf + got, spec->silence, spec->size - got);
  if (!sdl_audio.paused && spec->callback) {
    const guest_cpu saved = *cpu;
    cpu->x[0] = spec->userdata;
    cpu->x[1] = sdl_audio.buf;
    cpu->x[2] = spec->size;
    cpu->x[30] = RT_RET_NESTED;
    cpu->pc = spec->callback;
    sdl_audio.calling = 1;
    c_loop(cpu, RT_RET_NESTED);
    sdl_audio.calling = 0;
    *cpu = saved;
  }
  const uint32_t width = (spec->format & 0xffu) / 8;
  for (uint32_t i = 0; i < spec->samples; i++) {
    const uint8_t *p = buf + (size_t)i * spec->channels * width;
    sdl_audio.block[2 * i] = sdl_sample(p, spec->format);
    sdl_audio.block[2 * i + 1] = spec->channels == 1 ? sdl_audio.block[2 * i] : sdl_sample(p + width, spec->format);
  }
  sdl_audio.pos = 0;
}

/* Puts the next input frame in b, from a new block when the last is used up. Without a cpu (a close) no block is made:
 * then it returns 0 at the end of the last one. */
static int sdl_audio_next(guest_cpu *cpu, uint64_t at)
{
  if (sdl_audio.pos == sdl_audio.spec.samples) {
    if (!cpu)
      return 0;
    sdl_audio_block(cpu, at);
  }
  sdl_audio.b[0] = sdl_audio.block[2 * sdl_audio.pos];
  sdl_audio.b[1] = sdl_audio.block[2 * sdl_audio.pos + 1];
  sdl_audio.pos++;
  return 1;
}

/* Makes one frame at the host's rate, by linear interpolation in integers. In a close (no cpu) it returns 0, and no
 * frame, once the input has ended. */
static int sdl_audio_frame(guest_cpu *cpu, int16_t *lr, uint64_t at)
{
  if (!sdl_audio.started) {
    if (!sdl_audio_next(cpu, at))
      return 0;
    sdl_audio.started = 1;
  }
  if (sdl_audio.ended)
    return 0;
  for (int i = 0; i < 2; i++) {
    const int64_t d = sdl_audio.b[i] - sdl_audio.a[i];
    lr[i] = (int16_t)(sdl_audio.a[i] + d * (int64_t)sdl_audio.r / SDL_AUDIO_RATE);
  }
  for (sdl_audio.r += (uint32_t)sdl_audio.spec.freq; sdl_audio.r >= SDL_AUDIO_RATE && !sdl_audio.ended;
       sdl_audio.r -= SDL_AUDIO_RATE) {
    sdl_audio.a[0] = sdl_audio.b[0];
    sdl_audio.a[1] = sdl_audio.b[1];
    sdl_audio.ended = !sdl_audio_next(cpu, at);
  }
  return 1;
}

/* Asks the host how many frames it wants and writes them all; in a close (no cpu) zeros once the input has ended.
 * Returns 1 if it wrote such a zero, -1 if the host wanted nothing, else 0. */
static int sdl_audio_feed(guest_cpu *cpu, uint64_t at)
{
  int16_t lr[2 * SDL_AUDIO_CHUNK];
  int zeros = 0;
  uint32_t n = rt_sdl_host_audio_wanted();
  if (!n)
    return -1;
  while (n) {
    const uint32_t k = n < SDL_AUDIO_CHUNK ? n : SDL_AUDIO_CHUNK;
    for (uint32_t i = 0; i < k; i++)
      if (!sdl_audio_frame(cpu, lr + 2 * i, at)) {
        lr[2 * i] = lr[2 * i + 1] = 0;
        zeros = 1;
      }
    rt_sdl_host_audio_write(lr, k);
    n -= k;
  }
  return zeros;
}

/* A service point: SDL's audio thread, on the program's own (D25). Nothing, not even a look at the clock, without an
 * open device, while it is locked, or inside its callback. The guest's registers are untouched. */
static void sdl_serve(guest_cpu *cpu, uint64_t at)
{
  if (sdl_audio.id && !sdl_audio.locks && !sdl_audio.calling)
    sdl_audio_feed(cpu, at);
}

/* Closes the open device: it plays what is left of its last block, then silence for 80 ms, so that the host has played
 * all it holds. A host's device that has stopped wants nothing any more: then it closes after 1 s of that. SDL would wait
 * forever for a callback that closes its own device. */
static void sdl_audio_close(const char *name, uint64_t at)
{
  if (sdl_audio.calling)
    sdl_unsupported(name, "closing the audio device inside its callback", at);
  for (int left = 0, idle = 0; left != 1 && idle < SDL_AUDIO_DEAD;) {
    const int zeros = sdl_audio_feed(NULL, at);
    idle = zeros < 0 ? idle + 1 : 0;
    if (left)
      left--;
    else if (zeros > 0)
      left = SDL_AUDIO_DRAIN;
    rt_sdl_host_delay(SDL_AUDIO_DELAY);
  }
  rt_sdl_host_audio_close();
  c_release_owned(sdl_audio.buf, at);
  free(sdl_audio.block);
  free(sdl_audio.queue);
  memset(&sdl_audio, 0, sizeof sdl_audio);
}

/* ---- Ticks and delays (037) */

static int sdl_ticking;        /* whether the ticks have started */
static uint64_t sdl_tick_zero; /* the clock when they did */

static void sdl_ticks_start(void)
{
  if (!sdl_ticking)
    sdl_tick_zero = rt_sdl_host_ns();
  sdl_ticking = 1;
}

/* Whole milliseconds since the ticks started; the first call starts them. */
static uint64_t sdl_ticks(void)
{
  sdl_ticks_start();
  return (rt_sdl_host_ns() - sdl_tick_zero) / 1000000;
}

/* Uint32 SDL_GetTicks(void): the low 32 bits of SDL_GetTicks64. */
void rt_sdl_SDL_GetTicks(guest_cpu *cpu, uint64_t at)
{
  sdl_serve(cpu, at);
  cpu->x[0] = (uint32_t)sdl_ticks();
}

/* Uint64 SDL_GetTicks64(void) */
void rt_sdl_SDL_GetTicks64(guest_cpu *cpu, uint64_t at)
{
  sdl_serve(cpu, at);
  cpu->x[0] = sdl_ticks();
}

/* Uint64 SDL_GetPerformanceCounter(void): the clock at 19.2 MHz, ns * 12 / 625 in parts that cannot overflow. */
void rt_sdl_SDL_GetPerformanceCounter(guest_cpu *cpu, uint64_t at)
{
  sdl_serve(cpu, at);
  const uint64_t ns = rt_sdl_host_ns();
  cpu->x[0] = ns / 625 * 12 + ns % 625 * 12 / 625;
}

/* Uint64 SDL_GetPerformanceFrequency(void): the Switch's system counter, 19.2 MHz. */
void rt_sdl_SDL_GetPerformanceFrequency(guest_cpu *cpu, uint64_t at)
{
  (void)at;
  cpu->x[0] = 19200000;
}

/* void SDL_Delay(Uint32 ms): with a device open (038), in pieces of at most 10 ms, each with a service after it; 0 is
 * one piece, so that a program can wait for its callback with SDL_Delay(0). */
void rt_sdl_SDL_Delay(guest_cpu *cpu, uint64_t at)
{
  uint32_t ms = (uint32_t)cpu->x[0];
  if (!sdl_audio.id) {
    rt_sdl_host_delay(ms);
    return;
  }
  do {
    const uint32_t piece = ms < SDL_AUDIO_DELAY ? ms : SDL_AUDIO_DELAY;
    rt_sdl_host_delay(piece);
    sdl_serve(cpu, at);
    ms -= piece;
  } while (ms);
}

/* ---- Subsystem counts (037); they start and end further down */

static uint32_t sdl_counts[SDL_SUBS];

/* Stops unless a subsystem runs. */
static void sdl_need(int sub, const char *name, uint64_t at)
{
  static const char *const what[SDL_SUBS] = {
      [SDL_SUB_EVENTS] = "a call without SDL_INIT_EVENTS",
      [SDL_SUB_JOYSTICK] = "a call without SDL_INIT_JOYSTICK",
      [SDL_SUB_GAMECONTROLLER] = "a call without SDL_INIT_GAMECONTROLLER"};
  if (!sdl_counts[sub])
    sdl_unsupported(name, what[sub], at);
}

/* ---- The event queue (037). An event is kept as the guest's 56 little-endian bytes. */

typedef struct {
  uint8_t b[SDL_EVENT_SIZE];
} sdl_event;

enum { /* SDL_Event's offsets: the fields of every event, then of the joystick's and controller's */
  SDL_E_TYPE = 0, SDL_E_TIMESTAMP = 4, SDL_E_WHICH = 8, SDL_E_BUTTON = 12, SDL_E_AXIS = 12, SDL_E_STATE = 13,
  SDL_E_VALUE = 16
};

static sdl_event *sdl_events; /* sdl_nevents events from sdl_first on, oldest first */
static size_t sdl_first, sdl_nevents, sdl_capevents;
static size_t sdl_sentinels;  /* the sentinels among them */
static uint8_t sdl_disabled[0x10000 / 8]; /* a bit for each event type SDL_EventState disabled */

static void sdl_put32(sdl_event *e, int offset, uint32_t v)
{
  for (int i = 0; i < 4; i++)
    e->b[offset + i] = (uint8_t)(v >> (8 * i));
}

static uint32_t sdl_event_type(const sdl_event *e)
{
  return (uint32_t)e->b[0] | (uint32_t)e->b[1] << 8 | (uint32_t)e->b[2] << 16 | (uint32_t)e->b[3] << 24;
}

/* An event of a type with its which field, every other byte 0. */
static sdl_event sdl_new_event(uint32_t type, int which)
{
  sdl_event e;
  memset(&e, 0, sizeof e);
  sdl_put32(&e, SDL_E_TYPE, type);
  sdl_put32(&e, SDL_E_WHICH, (uint32_t)which);
  return e;
}

/* Whether SDL_EventState has a type enabled. As in SDL, only the type's low 16 bits count. */
static int sdl_enabled(uint32_t type)
{
  return !(sdl_disabled[(type & 0xffff) / 8] >> (type & 7) & 1);
}

static void sdl_set_enabled(uint32_t type, int enabled)
{
  uint8_t *b = &sdl_disabled[(type & 0xffff) / 8];
  const uint8_t bit = (uint8_t)(1u << (type & 7));
  *b = (uint8_t)(enabled ? *b & ~bit : *b | bit);
}

/* Empties the queue and forgets SDL_EventState's changes. */
static void sdl_events_reset(void)
{
  sdl_first = sdl_nevents = sdl_sentinels = 0;
  memset(sdl_disabled, 0, sizeof sdl_disabled);
  sdl_set_enabled(SDL_TEXTEDITING_, 0);
  sdl_set_enabled(SDL_TEXTINPUT_, 0);
  sdl_set_enabled(SDL_SYSWMEVENT_, 0);
}

/* Adds an event at the end; returns 0, with the event dropped, when the queue is full or EVENTS does not run. */
static int sdl_append(const sdl_event *e, const char *name, uint64_t at)
{
  if (!sdl_counts[SDL_SUB_EVENTS] || sdl_nevents >= SDL_EVENTS_MAX)
    return 0;
  if (sdl_first + sdl_nevents == sdl_capevents) {
    if (sdl_first > sdl_capevents / 2) {
      memmove(sdl_events, sdl_events + sdl_first, sdl_nevents * sizeof *sdl_events);
    } else {
      const size_t cap = sdl_capevents ? sdl_capevents * 2 : 64;
      sdl_event *q = sdl_host_alloc(cap * sizeof *q, name, at);
      if (sdl_nevents)
        memcpy(q, sdl_events + sdl_first, sdl_nevents * sizeof *q);
      free(sdl_events);
      sdl_events = q;
      sdl_capevents = cap;
    }
    sdl_first = 0;
  }
  sdl_events[sdl_first + sdl_nevents++] = *e;
  sdl_sentinels += sdl_event_type(e) == SDL_POLLSENTINEL_;
  return 1;
}

/* Takes the first event out. */
static sdl_event sdl_pop(void)
{
  const sdl_event e = sdl_events[sdl_first++];
  sdl_nevents--;
  sdl_sentinels -= sdl_event_type(&e) == SDL_POLLSENTINEL_;
  return e;
}

/* Removes every queued event of a type. */
static void sdl_flush(uint32_t type)
{
  size_t kept = 0;
  if (type == SDL_POLLSENTINEL_ && !sdl_sentinels)
    return;
  for (size_t i = 0; i < sdl_nevents; i++) {
    const sdl_event *e = &sdl_events[sdl_first + i];
    if (sdl_event_type(e) == type)
      continue;
    if (kept != i)
      sdl_events[sdl_first + kept] = *e;
    kept++;
  }
  sdl_nevents = kept;
  if (type == SDL_POLLSENTINEL_)
    sdl_sentinels = 0;
}

/* Stamps an event with SDL_GetTicks. */
static sdl_event sdl_stamped(sdl_event e)
{
  sdl_put32(&e, SDL_E_TIMESTAMP, (uint32_t)sdl_ticks());
  return e;
}

/* Queues an event of the runtime's own. */
static void sdl_queue_event(sdl_event e, const char *name, uint64_t at)
{
  e = sdl_stamped(e);
  sdl_append(&e, name, at);
}

/* ---- Joysticks and controllers (037): SDL's Switch joystick driver has 8, each with 4 axes and 28 buttons */

#ifndef RT_SDL_HOST_PAD
/* No pads. */
int rt_sdl_host_pad(int index, rt_sdl_pad *pad)
{
  (void)index;
  (void)pad;
  return 0;
}
#endif

/* An axis of an open joystick, with what SDL's start-up rule remembers. */
typedef struct {
  int16_t initial, value;
  uint8_t has_initial, has_second; /* whether a first and a second change came */
  uint8_t sent;                    /* whether an event was sent */
} sdl_axis;

typedef struct {
  uint64_t addr; /* its handle */
  int index;     /* also its instance id */
  uint32_t count;
  uint32_t buttons; /* the joystick's own button states, a bit each */
  sdl_axis axis[SDL_AXES];
} sdl_joystick;

typedef struct {
  uint64_t addr;
  uint32_t count;
  sdl_joystick *joystick;
} sdl_controller;

static rt_sdl_pad sdl_pads[SDL_JOYSTICKS];             /* each pad's last values: 28 buttons and the axes */
static sdl_joystick *sdl_joysticks[SDL_JOYSTICKS];     /* the open ones, oldest first */
static int sdl_njoysticks;
static sdl_controller *sdl_controllers[SDL_JOYSTICKS]; /* the open one of each index, or NULL */
static uint64_t sdl_pad_name;                          /* the guest's "Switch Controller", made once */

/* The controller button of joystick buttons 0 to 15; 8 and 9 (ZL, ZR) are the triggers, axes 4 and 5. */
static const int8_t sdl_button_map[16] = {1, 0, 3, 2, 7, 8, 9, 10, -1, -1, 6, 4, 13, 11, 14, 12};

/* A pad's values now, from the host hook: buttons 16 to 23 come from the sticks. An unplugged pad has none. */
static rt_sdl_pad sdl_read_pad(int index)
{
  static const rt_sdl_pad none;
  rt_sdl_pad p = none;
  if (!rt_sdl_host_pad(index, &p))
    return none;
  p.buttons &= 0xffff;
  for (int a = 0; a < SDL_AXES; a++) { /* x (a even): left and right; y: up and down */
    const int low = 16 + a / 2 * 4 + a % 2;
    if (p.axis[a] < -32767)
      p.axis[a] = -32767;
    if (p.axis[a] <= -SDL_STICK_PUSHED)
      p.buttons |= 1u << low;
    if (p.axis[a] >= SDL_STICK_PUSHED)
      p.buttons |= 1u << (low + 2);
  }
  return p;
}

static sdl_event sdl_axis_event(uint32_t type, int which, int axis, int value)
{
  sdl_event e = sdl_new_event(type, which);
  e.b[SDL_E_AXIS] = (uint8_t)axis;
  e.b[SDL_E_VALUE] = (uint8_t)((uint32_t)value & 0xff);
  e.b[SDL_E_VALUE + 1] = (uint8_t)((uint32_t)value >> 8 & 0xff);
  return e;
}

static sdl_event sdl_button_event(uint32_t type, int which, int button, int down)
{
  sdl_event e = sdl_new_event(type, which);
  e.b[SDL_E_BUTTON] = (uint8_t)button;
  e.b[SDL_E_STATE] = (uint8_t)down;
  return e;
}

/* A joystick axis event, when its type is enabled. An open controller's event comes before it in the queue, but is
 * stamped after it, as in SDL. */
static void sdl_send_axis(const sdl_joystick *j, int axis, int value, const char *name, uint64_t at)
{
  if (!sdl_enabled(SDL_JOYAXISMOTION_))
    return;
  const sdl_event e = sdl_stamped(sdl_axis_event(SDL_JOYAXISMOTION_, j->index, axis, value));
  if (sdl_controllers[j->index] && sdl_enabled(SDL_CONTROLLERAXISMOTION_))
    sdl_queue_event(sdl_axis_event(SDL_CONTROLLERAXISMOTION_, j->index, axis, value), name, at);
  sdl_append(&e, name, at);
}

/* A joystick button event, as sdl_send_axis. */
static void sdl_send_button(const sdl_joystick *j, int button, int down, const char *name, uint64_t at)
{
  const uint32_t type = down ? SDL_JOYBUTTONDOWN_ : SDL_JOYBUTTONUP_;
  const uint32_t mapped_type = down ? SDL_CONTROLLERBUTTONDOWN_ : SDL_CONTROLLERBUTTONUP_;
  if (!sdl_enabled(type))
    return;
  const sdl_event e = sdl_stamped(sdl_button_event(type, j->index, button, down));
  if (sdl_controllers[j->index] && button < 16) {
    const int mapped = sdl_button_map[button];
    if (mapped >= 0 && sdl_enabled(mapped_type))
      sdl_queue_event(sdl_button_event(mapped_type, j->index, mapped, down), name, at);
    if (mapped < 0 && sdl_enabled(SDL_CONTROLLERAXISMOTION_))
      sdl_queue_event(sdl_axis_event(SDL_CONTROLLERAXISMOTION_, j->index, button - 4, down ? 32767 : 0), name, at);
  }
  sdl_append(&e, name, at);
}

/* An axis of the pad changed to v: SDL's start-up rule (docs/translator.md, "SDL2 events, controllers and timers
 * (037)", "Joysticks"). */
static void sdl_axis_changed(sdl_joystick *j, int axis, int16_t v, const char *name, uint64_t at)
{
  sdl_axis *a = &j->axis[axis];
  const int extreme = a->initial <= -32767 || a->initial == 32767;
  if (!a->has_initial || (!a->has_second && extreme && v >= -SDL_AXIS_NEAR && v <= SDL_AXIS_NEAR)) {
    a->initial = a->value = v;
    a->has_initial = 1;
    return;
  }
  if (v == a->value)
    return;
  a->has_second = 1;
  if (!a->sent) {
    const int32_t moved = (int32_t)v - a->value;
    if (moved >= -SDL_AXIS_JITTER && moved <= SDL_AXIS_JITTER)
      return;
    a->sent = 1;
    a->value = a->initial;
    sdl_send_axis(j, axis, a->initial, name, at);
  }
  a->value = v;
  sdl_send_axis(j, axis, v, name, at);
}

/* Reads a joystick's pad and handles what differs from the pad's last values: the axes, then the buttons. */
static void sdl_update_joystick(sdl_joystick *j, const char *name, uint64_t at)
{
  rt_sdl_pad *last = &sdl_pads[j->index];
  const rt_sdl_pad p = sdl_read_pad(j->index);
  for (int a = 0; a < SDL_AXES; a++)
    if (p.axis[a] != last->axis[a])
      sdl_axis_changed(j, a, p.axis[a], name, at);
  for (int b = 0; b < SDL_BUTTONS; b++) {
    const uint32_t bit = 1u << b;
    if (!((p.buttons ^ last->buttons) & bit) || !((p.buttons ^ j->buttons) & bit))
      continue;
    j->buttons ^= bit;
    sdl_send_button(j, b, (p.buttons & bit) != 0, name, at);
  }
  *last = p;
}

/* Every open joystick, the newest first. */
static void sdl_update_joysticks(const char *name, uint64_t at)
{
  for (int i = sdl_njoysticks; i-- > 0;)
    sdl_update_joystick(sdl_joysticks[i], name, at);
}

static sdl_joystick *sdl_open_joystick(int32_t index, const char *name, uint64_t at)
{
  if (index < 0 || index >= SDL_JOYSTICKS) {
    char what[40];
    snprintf(what, sizeof what, "joystick index %ld", (long)index);
    sdl_unsupported(name, what, at);
  }
  for (int i = 0; i < sdl_njoysticks; i++)
    if (sdl_joysticks[i]->index == index) {
      sdl_joysticks[i]->count++;
      return sdl_joysticks[i];
    }
  sdl_joystick *j = sdl_host_alloc(sizeof *j, name, at);
  j->addr = sdl_new_handle(SDL_K_JOYSTICK, j, name, at);
  j->index = index;
  j->count = 1;
  sdl_joysticks[sdl_njoysticks++] = j;
  sdl_update_joystick(j, name, at);
  return j;
}

/* Closes a joystick, whatever its count. */
static void sdl_kill_joystick(sdl_joystick *j)
{
  int i = 0;
  while (sdl_joysticks[i] != j)
    i++;
  for (sdl_njoysticks--; i < sdl_njoysticks; i++)
    sdl_joysticks[i] = sdl_joysticks[i + 1];
  sdl_retire(sdl_find(j->addr));
  free(j);
}

/* Closes a controller, whatever its count, and its joystick once. */
static void sdl_kill_controller(sdl_controller *c)
{
  sdl_joystick *j = c->joystick;
  sdl_controllers[j->index] = NULL;
  sdl_retire(sdl_find(c->addr));
  free(c);
  if (!--j->count)
    sdl_kill_joystick(j);
}

static sdl_joystick *sdl_get_joystick(uint64_t addr, const char *name, uint64_t at)
{
  sdl_need(SDL_SUB_JOYSTICK, name, at);
  return sdl_get(addr, SDL_K_JOYSTICK, name, at);
}

static sdl_controller *sdl_get_controller(uint64_t addr, const char *name, uint64_t at)
{
  sdl_need(SDL_SUB_GAMECONTROLLER, name, at);
  return sdl_get(addr, SDL_K_CONTROLLER, name, at);
}

/* The name SDL gives the joystick, and its mapping the controller. */
static uint64_t sdl_controller_name(const char *name, uint64_t at)
{
  static const char text[] = "Switch Controller";
  if (!sdl_pad_name) {
    sdl_pad_name = sdl_guest_alloc(sizeof text, name, at);
    memcpy(c_ptr(sdl_pad_name, sizeof text, at), text, sizeof text);
  }
  return sdl_pad_name;
}

/* An axis's or a button's value on the joystick itself; 0 out of range. */
static int sdl_axis_value(const sdl_joystick *j, int32_t axis)
{
  return axis >= 0 && axis < SDL_AXES ? j->axis[axis].value : 0;
}

static uint32_t sdl_button_value(const sdl_joystick *j, int32_t button)
{
  return button >= 0 && button < SDL_BUTTONS ? j->buttons >> button & 1 : 0;
}

/* int SDL_NumJoysticks(void): 8, plugged in or not; needs no init. */
void rt_sdl_SDL_NumJoysticks(guest_cpu *cpu, uint64_t at)
{
  (void)at;
  cpu->x[0] = SDL_JOYSTICKS;
}

/* SDL_Joystick *SDL_JoystickOpen(int device_index): an open one's own handle again, counted. */
void rt_sdl_SDL_JoystickOpen(guest_cpu *cpu, uint64_t at)
{
  sdl_need(SDL_SUB_JOYSTICK, "SDL_JoystickOpen", at);
  cpu->x[0] = sdl_open_joystick((int32_t)(uint32_t)cpu->x[0], "SDL_JoystickOpen", at)->addr;
}

/* void SDL_JoystickClose(SDL_Joystick *joystick): closed when its count reaches 0, which stops while an open
 * controller holds it. NULL does nothing. */
void rt_sdl_SDL_JoystickClose(guest_cpu *cpu, uint64_t at)
{
  if (!cpu->x[0])
    return;
  sdl_joystick *j = sdl_get_joystick(cpu->x[0], "SDL_JoystickClose", at);
  if (j->count == 1 && sdl_controllers[j->index])
    sdl_unsupported("SDL_JoystickClose", "closing the joystick of an open controller", at);
  if (!--j->count)
    sdl_kill_joystick(j);
}

/* void SDL_JoystickUpdate(void) */
void rt_sdl_SDL_JoystickUpdate(guest_cpu *cpu, uint64_t at)
{
  (void)cpu;
  sdl_need(SDL_SUB_JOYSTICK, "SDL_JoystickUpdate", at);
  sdl_update_joysticks("SDL_JoystickUpdate", at);
}

/* SDL_bool SDL_JoystickGetAttached(SDL_Joystick *joystick): 1 for an open one, 0 for NULL. */
void rt_sdl_SDL_JoystickGetAttached(guest_cpu *cpu, uint64_t at)
{
  if (!cpu->x[0])
    return;
  sdl_get_joystick(cpu->x[0], "SDL_JoystickGetAttached", at);
  cpu->x[0] = 1;
}

/* SDL_JoystickID SDL_JoystickInstanceID(SDL_Joystick *joystick): its index. */
void rt_sdl_SDL_JoystickInstanceID(guest_cpu *cpu, uint64_t at)
{
  cpu->x[0] = (uint32_t)sdl_get_joystick(cpu->x[0], "SDL_JoystickInstanceID", at)->index;
}

/* const char *SDL_JoystickName(SDL_Joystick *joystick) */
void rt_sdl_SDL_JoystickName(guest_cpu *cpu, uint64_t at)
{
  sdl_get_joystick(cpu->x[0], "SDL_JoystickName", at);
  cpu->x[0] = sdl_controller_name("SDL_JoystickName", at);
}

/* Sint16 SDL_JoystickGetAxis(SDL_Joystick *joystick, int axis) */
void rt_sdl_SDL_JoystickGetAxis(guest_cpu *cpu, uint64_t at)
{
  const sdl_joystick *j = sdl_get_joystick(cpu->x[0], "SDL_JoystickGetAxis", at);
  cpu->x[0] = (uint32_t)sdl_axis_value(j, (int32_t)(uint32_t)cpu->x[1]);
}

/* Uint8 SDL_JoystickGetButton(SDL_Joystick *joystick, int button) */
void rt_sdl_SDL_JoystickGetButton(guest_cpu *cpu, uint64_t at)
{
  const sdl_joystick *j = sdl_get_joystick(cpu->x[0], "SDL_JoystickGetButton", at);
  cpu->x[0] = sdl_button_value(j, (int32_t)(uint32_t)cpu->x[1]);
}

/* int SDL_JoystickNumAxes(SDL_Joystick *joystick) */
void rt_sdl_SDL_JoystickNumAxes(guest_cpu *cpu, uint64_t at)
{
  sdl_get_joystick(cpu->x[0], "SDL_JoystickNumAxes", at);
  cpu->x[0] = SDL_AXES;
}

/* int SDL_JoystickNumButtons(SDL_Joystick *joystick) */
void rt_sdl_SDL_JoystickNumButtons(guest_cpu *cpu, uint64_t at)
{
  sdl_get_joystick(cpu->x[0], "SDL_JoystickNumButtons", at);
  cpu->x[0] = SDL_BUTTONS;
}

/* int SDL_JoystickNumHats(SDL_Joystick *joystick): none, the D-pad is buttons. */
void rt_sdl_SDL_JoystickNumHats(guest_cpu *cpu, uint64_t at)
{
  sdl_get_joystick(cpu->x[0], "SDL_JoystickNumHats", at);
  cpu->x[0] = 0;
}

/* SDL_bool SDL_IsGameController(int joystick_index): needs only JOYSTICK, as SDL's mappings do. */
void rt_sdl_SDL_IsGameController(guest_cpu *cpu, uint64_t at)
{
  sdl_need(SDL_SUB_JOYSTICK, "SDL_IsGameController", at);
  cpu->x[0] = (uint32_t)cpu->x[0] < SDL_JOYSTICKS;
}

/* SDL_GameController *SDL_GameControllerOpen(int joystick_index): opens its joystick too, whose update comes before
 * the controller counts as open. An open one's own handle again, counted. */
void rt_sdl_SDL_GameControllerOpen(guest_cpu *cpu, uint64_t at)
{
  static const char name[] = "SDL_GameControllerOpen";
  const int32_t index = (int32_t)(uint32_t)cpu->x[0];
  sdl_need(SDL_SUB_GAMECONTROLLER, name, at);
  if (index >= 0 && index < SDL_JOYSTICKS && sdl_controllers[index]) {
    sdl_controllers[index]->count++;
  } else {
    sdl_joystick *j = sdl_open_joystick(index, name, at);
    sdl_controller *c = sdl_host_alloc(sizeof *c, name, at);
    c->addr = sdl_new_handle(SDL_K_CONTROLLER, c, name, at);
    c->count = 1;
    c->joystick = j;
    sdl_controllers[index] = c;
  }
  cpu->x[0] = sdl_controllers[index]->addr;
}

/* void SDL_GameControllerClose(SDL_GameController *gamecontroller): NULL does nothing. */
void rt_sdl_SDL_GameControllerClose(guest_cpu *cpu, uint64_t at)
{
  if (!cpu->x[0])
    return;
  sdl_controller *c = sdl_get_controller(cpu->x[0], "SDL_GameControllerClose", at);
  if (!--c->count)
    sdl_kill_controller(c);
}

/* SDL_bool SDL_GameControllerGetAttached(SDL_GameController *gamecontroller): 1 for an open one, 0 for NULL. */
void rt_sdl_SDL_GameControllerGetAttached(guest_cpu *cpu, uint64_t at)
{
  if (!cpu->x[0])
    return;
  sdl_get_controller(cpu->x[0], "SDL_GameControllerGetAttached", at);
  cpu->x[0] = 1;
}

/* const char *SDL_GameControllerName(SDL_GameController *gamecontroller) */
void rt_sdl_SDL_GameControllerName(guest_cpu *cpu, uint64_t at)
{
  sdl_get_controller(cpu->x[0], "SDL_GameControllerName", at);
  cpu->x[0] = sdl_controller_name("SDL_GameControllerName", at);
}

/* SDL_Joystick *SDL_GameControllerGetJoystick(SDL_GameController *gamecontroller): not counted. */
void rt_sdl_SDL_GameControllerGetJoystick(guest_cpu *cpu, uint64_t at)
{
  cpu->x[0] = sdl_get_controller(cpu->x[0], "SDL_GameControllerGetJoystick", at)->joystick->addr;
}

/* Sint16 SDL_GameControllerGetAxis(SDL_GameController *gamecontroller, SDL_GameControllerAxis axis): the triggers
 * (4, 5) are ZL and ZR as 0 or 32767. */
void rt_sdl_SDL_GameControllerGetAxis(guest_cpu *cpu, uint64_t at)
{
  const sdl_joystick *j = sdl_get_controller(cpu->x[0], "SDL_GameControllerGetAxis", at)->joystick;
  const int32_t axis = (int32_t)(uint32_t)cpu->x[1];
  if (axis == 4 || axis == 5)
    cpu->x[0] = sdl_button_value(j, axis + 4) ? 32767 : 0;
  else
    cpu->x[0] = (uint32_t)sdl_axis_value(j, axis);
}

/* Uint8 SDL_GameControllerGetButton(SDL_GameController *gamecontroller, SDL_GameControllerButton button) */
void rt_sdl_SDL_GameControllerGetButton(guest_cpu *cpu, uint64_t at)
{
  const sdl_joystick *j = sdl_get_controller(cpu->x[0], "SDL_GameControllerGetButton", at)->joystick;
  const int32_t button = (int32_t)(uint32_t)cpu->x[1];
  cpu->x[0] = 0;
  for (int b = 0; b < 16; b++)
    if (button >= 0 && sdl_button_map[b] == button)
      cpu->x[0] = sdl_button_value(j, b);
}

/* SDL_GameController *SDL_GameControllerFromInstanceID(SDL_JoystickID joyid): the open one, or NULL. Not counted. */
void rt_sdl_SDL_GameControllerFromInstanceID(guest_cpu *cpu, uint64_t at)
{
  const uint32_t id = (uint32_t)cpu->x[0];
  sdl_need(SDL_SUB_GAMECONTROLLER, "SDL_GameControllerFromInstanceID", at);
  cpu->x[0] = id < SDL_JOYSTICKS && sdl_controllers[id] ? sdl_controllers[id]->addr : 0;
}

/* ---- Event calls (037) */

/* Whether any joystick event type, 0x600 to 0x607, is enabled. */
static int sdl_joystick_events(void)
{
  int any = 0;
  for (uint32_t type = SDL_JOYAXISMOTION_; type <= SDL_JOYBATTERYUPDATED_; type++)
    any |= sdl_enabled(type);
  return any;
}

/* SDL's pump: SDL_QUIT while the platform asks the program to quit, whatever SDL_EventState says, then the
 * joysticks. Then the sound is served (038). */
static void sdl_pump(guest_cpu *cpu, const char *name, uint64_t at)
{
  if (sdl_counts[SDL_SUB_VIDEO] && !rt_nx_host_running())
    sdl_queue_event(sdl_new_event(SDL_QUIT_, 0), name, at);
  if (sdl_joystick_events())
    sdl_update_joysticks(name, at);
  sdl_serve(cpu, at);
}

/* A pump, then one sentinel, at the end of the queue. */
static void sdl_pump_sentinel(guest_cpu *cpu, const char *name, uint64_t at)
{
  sdl_pump(cpu, name, at);
  sdl_flush(SDL_POLLSENTINEL_);
  sdl_queue_event(sdl_new_event(SDL_POLLSENTINEL_, 0), name, at);
}

/* Takes the first event into the guest's SDL_Event. */
static uint32_t sdl_take(uint64_t event, uint64_t at)
{
  unsigned char *to = c_ptr(event, SDL_EVENT_SIZE, at);
  const sdl_event e = sdl_pop();
  memcpy(to, e.b, sizeof e.b);
  return sdl_event_type(&e);
}

/* A wait's look: takes events until one is not a sentinel; whether one was. NULL takes nothing. */
static int sdl_look(uint64_t event, uint64_t at)
{
  if (!event)
    return sdl_nevents > sdl_sentinels;
  while (sdl_nevents)
    if (sdl_take(event, at) != SDL_POLLSENTINEL_)
      return 1;
  return 0;
}

/* SDL_PollEvent (ms 0) and both waits (ms negative: forever). */
static int sdl_wait(guest_cpu *cpu, uint64_t event, int32_t ms, const char *name, uint64_t at)
{
  sdl_need(SDL_SUB_EVENTS, name, at);
  if (!sdl_sentinels)
    sdl_pump_sentinel(cpu, name, at);
  if (!ms) {
    if (!sdl_nevents)
      return 0;
    if (event)
      return sdl_take(event, at) != SDL_POLLSENTINEL_;
    if (sdl_event_type(&sdl_events[sdl_first]) != SDL_POLLSENTINEL_)
      return 1;
    sdl_pop();
    return 0;
  }
  if (sdl_look(event, at))
    return 1;
  const uint32_t end = ms > 0 ? (uint32_t)sdl_ticks() + (uint32_t)ms : 0;
  for (;;) {
    sdl_pump_sentinel(cpu, name, at);
    if (sdl_look(event, at))
      return 1;
    if (ms > 0) {
      const uint32_t left = end - (uint32_t)sdl_ticks();
      if (!left || left >> 31)
        return 0;
    }
    rt_sdl_host_delay(1);
  }
}

/* Uint8 SDL_EventState(Uint32 type, int state): the old state. 0 disables the type and flushes it, 1 enables it,
 * anything else only asks. */
static uint32_t sdl_event_state(uint32_t type, int32_t state, const char *name, uint64_t at)
{
  const uint32_t old = (uint32_t)sdl_enabled(type);
  sdl_need(SDL_SUB_EVENTS, name, at);
  if (state == 0 && (type & 0xffff) == SDL_POLLSENTINEL_)
    sdl_unsupported(name, "disabling SDL_POLLSENTINEL", at);
  if (state == 0 && old) {
    sdl_set_enabled(type, 0);
    sdl_flush(type);
  } else if (state == 1) {
    sdl_set_enabled(type, 1);
  }
  return old;
}

/* void SDL_PumpEvents(void): queues no sentinel. */
void rt_sdl_SDL_PumpEvents(guest_cpu *cpu, uint64_t at)
{
  sdl_need(SDL_SUB_EVENTS, "SDL_PumpEvents", at);
  sdl_pump(cpu, "SDL_PumpEvents", at);
}

/* int SDL_PollEvent(SDL_Event *event) */
void rt_sdl_SDL_PollEvent(guest_cpu *cpu, uint64_t at)
{
  cpu->x[0] = (uint32_t)sdl_wait(cpu, cpu->x[0], 0, "SDL_PollEvent", at);
}

/* int SDL_WaitEvent(SDL_Event *event) */
void rt_sdl_SDL_WaitEvent(guest_cpu *cpu, uint64_t at)
{
  cpu->x[0] = (uint32_t)sdl_wait(cpu, cpu->x[0], -1, "SDL_WaitEvent", at);
}

/* int SDL_WaitEventTimeout(SDL_Event *event, int timeout) */
void rt_sdl_SDL_WaitEventTimeout(guest_cpu *cpu, uint64_t at)
{
  cpu->x[0] = (uint32_t)sdl_wait(cpu, cpu->x[0], (int32_t)(uint32_t)cpu->x[1], "SDL_WaitEventTimeout", at);
}

/* int SDL_PushEvent(SDL_Event *event): stamps the program's event and queues a copy; 1, or -1 when the queue is full.
 * The joystick types, which SDL's controllers would also act on, the sentinel and SDL_SYSWMEVENT, which holds a
 * pointer, stop, and so does a type above SDL_LASTEVENT, which SDL never gives back. */
void rt_sdl_SDL_PushEvent(guest_cpu *cpu, uint64_t at)
{
  const uint64_t event = cpu->x[0];
  sdl_need(SDL_SUB_EVENTS, "SDL_PushEvent", at);
  const uint32_t type = (uint32_t)g_ld32(event, at);
  if ((type >= SDL_JOYAXISMOTION_ && type < SDL_JOYBATTERYUPDATED_) || type == SDL_SYSWMEVENT_ ||
      type == SDL_POLLSENTINEL_ || type > 0xffff) {
    char what[40];
    snprintf(what, sizeof what, "event type 0x%x", (unsigned)type);
    sdl_unsupported("SDL_PushEvent", what, at);
  }
  sdl_event e;
  const unsigned char *from = c_ptr(event, sizeof e.b, at);
  g_st32(event + SDL_E_TIMESTAMP, (uint32_t)sdl_ticks(), at);
  memcpy(e.b, from, sizeof e.b);
  cpu->x[0] = sdl_append(&e, "SDL_PushEvent", at) ? 1 : UINT32_MAX;
}

/* void SDL_FlushEvent(Uint32 type) */
void rt_sdl_SDL_FlushEvent(guest_cpu *cpu, uint64_t at)
{
  sdl_need(SDL_SUB_EVENTS, "SDL_FlushEvent", at);
  sdl_flush((uint32_t)cpu->x[0]);
}

void rt_sdl_SDL_EventState(guest_cpu *cpu, uint64_t at)
{
  cpu->x[0] = sdl_event_state((uint32_t)cpu->x[0], (int32_t)(uint32_t)cpu->x[1], "SDL_EventState", at);
}

/* int SDL_JoystickEventState(int state): -1 asks whether any joystick event type is enabled; anything else goes to
 * SDL_EventState for each of them, and is returned. */
void rt_sdl_SDL_JoystickEventState(guest_cpu *cpu, uint64_t at)
{
  const int32_t state = (int32_t)(uint32_t)cpu->x[0];
  sdl_need(SDL_SUB_JOYSTICK, "SDL_JoystickEventState", at);
  if (state == -1) {
    cpu->x[0] = (uint32_t)sdl_joystick_events();
    return;
  }
  for (uint32_t type = SDL_JOYAXISMOTION_; type <= SDL_JOYBATTERYUPDATED_; type++)
    sdl_event_state(type, state, "SDL_JoystickEventState", at);
}

/* ---- Init and quit: a count for each subsystem (037, 038) */

/* The subsystems among flags and those they imply. Unsupported flags stop. */
static uint32_t sdl_implied(uint32_t flags, const char *name, uint64_t at)
{
  if (flags & ~(SDL_INIT_ALL_ | SDL_INIT_NOPARACHUTE_)) {
    char what[64];
    snprintf(what, sizeof what, "subsystem flags 0x%x", (unsigned)flags);
    sdl_unsupported(name, what, at);
  }
  if (flags & SDL_INIT_GAMECONTROLLER_)
    flags |= SDL_INIT_JOYSTICK_;
  if (flags & (SDL_INIT_VIDEO_ | SDL_INIT_AUDIO_ | SDL_INIT_JOYSTICK_))
    flags |= SDL_INIT_EVENTS_;
  return flags;
}

/* Whether a subsystem holds a count of EVENTS of its own while it runs. SENSOR does without implying EVENTS. */
static int sdl_holds_events(int sub)
{
  return sub == SDL_SUB_VIDEO || sub == SDL_SUB_JOYSTICK || sub == SDL_SUB_SENSOR;
}

/* What a subsystem does when its count goes from 0 to 1. */
static void sdl_start(int sub, const char *name, uint64_t at)
{
  if (sub == SDL_SUB_EVENTS)
    sdl_events_reset();
  if (sdl_holds_events(sub)) {
    if (!sdl_counts[SDL_SUB_EVENTS])
      sdl_start(SDL_SUB_EVENTS, name, at);
    sdl_counts[SDL_SUB_EVENTS]++;
  }
  if (sub == SDL_SUB_AUDIO && sdl_enabled(SDL_AUDIODEVICEADDED_)) /* the one output device; iscapture, at 12, is 0 */
    sdl_queue_event(sdl_new_event(SDL_AUDIODEVICEADDED_, 0), name, at);
  if (sub == SDL_SUB_JOYSTICK)
    for (int i = 0; i < SDL_JOYSTICKS; i++) /* not the axes: SDL's driver keeps them apart */
      sdl_pads[i].buttons = sdl_read_pad(i).buttons;
  if (sub == SDL_SUB_GAMECONTROLLER)
    for (int i = 0; i < SDL_JOYSTICKS; i++) /* whatever SDL_EventState says */
      sdl_queue_event(sdl_new_event(SDL_CONTROLLERDEVICEADDED_, i), name, at);
}

/* Destroys every live window (with its renderer and textures), renderer and texture. Surfaces stay, as in SDL. */
static void sdl_end_video(uint64_t at)
{
  static void (*const kill[SDL_KINDS])(sdl_handle *, uint64_t) = {
      [SDL_K_WINDOW] = sdl_kill_window, [SDL_K_RENDERER] = sdl_kill_renderer, [SDL_K_TEXTURE] = sdl_kill_texture};
  for (int kind = SDL_K_WINDOW; kind <= SDL_K_TEXTURE; kind++)
    for (size_t i = 0; i < sdl_nhandles; i++)
      if (!sdl_handles[i].dead && sdl_handles[i].kind == kind)
        kill[kind](&sdl_handles[i], at);
}

/* Takes 1 off a subsystem's count, or all of it, unless it is 0; at 0 the subsystem ends. */
static void sdl_release(int sub, int all, const char *name, uint64_t at)
{
  if (!sdl_counts[sub])
    return;
  if (!all && sdl_counts[sub] > 1) {
    sdl_counts[sub]--;
    return;
  }
  if (sub == SDL_SUB_JOYSTICK)
    for (int i = 0; i < SDL_JOYSTICKS; i++)
      if (sdl_controllers[i]) /* GAMECONTROLLER ends first, so it goes on running here */
        sdl_unsupported(name, "ending SDL_INIT_JOYSTICK while a controller is open", at);
  sdl_counts[sub] = 0;
  if (sub == SDL_SUB_GAMECONTROLLER)
    for (int i = 0; i < SDL_JOYSTICKS; i++)
      if (sdl_controllers[i])
        sdl_kill_controller(sdl_controllers[i]);
  if (sub == SDL_SUB_JOYSTICK)
    while (sdl_njoysticks)
      sdl_kill_joystick(sdl_joysticks[sdl_njoysticks - 1]);
  if (sub == SDL_SUB_AUDIO && sdl_audio.id)
    sdl_audio_close(name, at);
  if (sub == SDL_SUB_VIDEO)
    sdl_end_video(at);
  if (sub == SDL_SUB_EVENTS)
    sdl_events_reset();
  if (sdl_holds_events(sub))
    sdl_release(SDL_SUB_EVENTS, all, name, at);
}

static void sdl_init(uint32_t flags, const char *name, uint64_t at)
{
  flags = sdl_implied(flags, name, at);
  sdl_ticks_start();
  for (int sub = 0; sub < SDL_SUBS; sub++)
    if (flags & sdl_sub_flags[sub]) {
      if (!sdl_counts[sub])
        sdl_start(sub, name, at);
      sdl_counts[sub]++;
    }
}

/* int SDL_Init(Uint32 flags): returns 0. */
void rt_sdl_SDL_Init(guest_cpu *cpu, uint64_t at)
{
  sdl_init((uint32_t)cpu->x[0], "SDL_Init", at);
  cpu->x[0] = 0;
}

/* int SDL_InitSubSystem(Uint32 flags): the same as SDL_Init. */
void rt_sdl_SDL_InitSubSystem(guest_cpu *cpu, uint64_t at)
{
  sdl_init((uint32_t)cpu->x[0], "SDL_InitSubSystem", at);
  cpu->x[0] = 0;
}

/* void SDL_QuitSubSystem(Uint32 flags): takes 1 off each named or implied one that runs. */
void rt_sdl_SDL_QuitSubSystem(guest_cpu *cpu, uint64_t at)
{
  const uint32_t flags = sdl_implied((uint32_t)cpu->x[0], "SDL_QuitSubSystem", at);
  for (int i = 0; i < SDL_SUBS; i++)
    if (flags & sdl_sub_flags[sdl_sub_ends[i]])
      sdl_release(sdl_sub_ends[i], 0, "SDL_QuitSubSystem", at);
}

/* Uint32 SDL_WasInit(Uint32 flags): the running subsystems among flags; 0 asks for all. */
void rt_sdl_SDL_WasInit(guest_cpu *cpu, uint64_t at)
{
  const uint32_t flags = (uint32_t)cpu->x[0];
  uint32_t running = 0;
  (void)at;
  for (int sub = 0; sub < SDL_SUBS; sub++)
    if (sdl_counts[sub])
      running |= sdl_sub_flags[sub];
  cpu->x[0] = flags ? running & flags : running;
}

/* void SDL_Quit(void): ends every subsystem, whatever its count, and the ticks. */
void rt_sdl_SDL_Quit(guest_cpu *cpu, uint64_t at)
{
  (void)cpu;
  for (int i = 0; i < SDL_SUBS; i++)
    sdl_release(sdl_sub_ends[i], 1, "SDL_Quit", at);
  sdl_ticking = 0;
}

/* const char *SDL_GetError(void): an empty guest string (the failures stop, but for the audio calls', which set
 * none). */
void rt_sdl_SDL_GetError(guest_cpu *cpu, uint64_t at)
{
  if (!sdl_error_str)
    sdl_error_str = sdl_guest_alloc(16, "SDL_GetError", at);
  cpu->x[0] = sdl_error_str;
}

/* ---- Audio calls (038). They fail as SDL's do; what the runtime does not support stops. */

static uint64_t sdl_driver_name, sdl_device_name; /* the guest's strings, made once */
static const char sdl_device_text[] = "System audio output device";

/* The guest's copy of a string of n bytes, its 0 included, in *made; made at the first call. */
static uint64_t sdl_text(uint64_t *made, const char *text, size_t n, const char *name, uint64_t at)
{
  if (!*made) {
    *made = sdl_guest_alloc(n, name, at);
    memcpy(c_ptr(*made, n, at), text, n);
  }
  return *made;
}

/* int SDL_GetNumAudioDrivers(void) */
void rt_sdl_SDL_GetNumAudioDrivers(guest_cpu *cpu, uint64_t at)
{
  (void)at;
  cpu->x[0] = 1;
}

/* const char *SDL_GetAudioDriver(int index) */
void rt_sdl_SDL_GetAudioDriver(guest_cpu *cpu, uint64_t at)
{
  cpu->x[0] = (uint32_t)cpu->x[0] ? 0 : sdl_text(&sdl_driver_name, "switch", 7, "SDL_GetAudioDriver", at);
}

/* const char *SDL_GetCurrentAudioDriver(void) */
void rt_sdl_SDL_GetCurrentAudioDriver(guest_cpu *cpu, uint64_t at)
{
  cpu->x[0] =
      sdl_counts[SDL_SUB_AUDIO] ? sdl_text(&sdl_driver_name, "switch", 7, "SDL_GetCurrentAudioDriver", at) : 0;
}

/* int SDL_GetNumAudioDevices(int iscapture) */
void rt_sdl_SDL_GetNumAudioDevices(guest_cpu *cpu, uint64_t at)
{
  (void)at;
  cpu->x[0] = sdl_counts[SDL_SUB_AUDIO] ? !(uint32_t)cpu->x[0] : UINT32_MAX;
}

/* const char *SDL_GetAudioDeviceName(int index, int iscapture) */
void rt_sdl_SDL_GetAudioDeviceName(guest_cpu *cpu, uint64_t at)
{
  if (!sdl_counts[SDL_SUB_AUDIO] || (uint32_t)cpu->x[0] || (uint32_t)cpu->x[1])
    cpu->x[0] = 0;
  else
    cpu->x[0] = sdl_text(&sdl_device_name, sdl_device_text, sizeof sdl_device_text, "SDL_GetAudioDeviceName", at);
}

enum { /* SDL_AudioSpec's offsets */
  SDL_A_FREQ = 0, SDL_A_FORMAT = 4, SDL_A_CHANNELS = 6, SDL_A_SILENCE = 7, SDL_A_SAMPLES = 8, SDL_A_SIZE = 12,
  SDL_A_CALLBACK = 16, SDL_A_USERDATA = 24
};

/* silence and size, from the rest of a spec. */
static void sdl_audio_sizes(sdl_audio_spec *s)
{
  s->silence = (s->format & ~SDL_AUDIO_BIG) == 0x0008 || (s->format & ~SDL_AUDIO_BIG) == 0x0010 ? 0x80 : 0;
  s->size = (s->format & 0xffu) / 8 * s->channels * s->samples;
}

/* Writes what an open can change in a guest spec: with sizes 0, only freq and format. */
static void sdl_audio_out(uint64_t to, const sdl_audio_spec *s, int sizes, uint64_t at)
{
  g_st32(to + SDL_A_FREQ, (uint32_t)s->freq, at);
  g_st16(to + SDL_A_FORMAT, s->format, at);
  if (!sizes)
    return;
  g_st8(to + SDL_A_CHANNELS, s->channels, at);
  g_st8(to + SDL_A_SILENCE, s->silence, at);
  g_st16(to + SDL_A_SAMPLES, s->samples, at);
  g_st32(to + SDL_A_SIZE, s->size, at);
}

/* The power of two at or above n. */
static uint32_t sdl_power2(uint32_t n)
{
  uint32_t p = 1;
  while (p < n)
    p *= 2;
  return p;
}

/* Whether SDL has a sample format. */
static int sdl_audio_format(uint32_t format)
{
  switch (format & ~SDL_AUDIO_BIG) {
  case 0x0008: case 0x8008:
    return !(format & SDL_AUDIO_BIG);
  case 0x0010: case 0x8010: case 0x8020: case 0x8020 | SDL_AUDIO_FLOAT:
    return 1;
  default:
    return 0;
  }
}

/* Opens device id for the guest's spec at desired, with SDL's defaults for its zeros; writes the outcome to obtained
 * unless that is NULL. device names the device (NULL: any). Returns whether it opened; obtained then keeps what was
 * asked, with its defaults. */
static int sdl_audio_open(uint32_t id, uint64_t device, uint64_t desired, uint64_t obtained, int32_t allowed,
                          const char *name, uint64_t at)
{
  char what[64];
  sdl_audio_spec s;
  uint8_t copy[SDL_AUDIO_SPEC_SIZE]; /* desired and obtained may be the same */
  memcpy(copy, c_ptr(desired, sizeof copy, at), sizeof copy);
  s.freq = (int32_t)(uint32_t)g_ld32(desired + SDL_A_FREQ, at);
  s.format = (uint16_t)g_ld16(desired + SDL_A_FORMAT, at);
  s.channels = (uint8_t)g_ld8(desired + SDL_A_CHANNELS, at);
  s.samples = (uint32_t)g_ld16(desired + SDL_A_SAMPLES, at);
  s.callback = g_ld64(desired + SDL_A_CALLBACK, at);
  s.userdata = g_ld64(desired + SDL_A_USERDATA, at);
  if (!s.freq)
    s.freq = 22050;
  if (!s.format)
    s.format = SDL_AUDIO_S16LSB;
  if (!s.channels)
    s.channels = 2;
  if (obtained)
    memcpy(c_ptr(obtained, sizeof copy, at), copy, sizeof copy);
  if (s.channels > 8) {
    if (obtained)
      sdl_audio_out(obtained, &s, 0, at);
    return 0;
  }
  if (s.channels > 2) {
    snprintf(what, sizeof what, "%d channels (1 or 2 only)", s.channels);
    sdl_unsupported(name, what, at);
  }
  if (s.freq < SDL_AUDIO_FREQ_MIN || s.freq > SDL_AUDIO_FREQ_MAX) {
    snprintf(what, sizeof what, "a freq of %ld (4000 to 192000 only)", (long)s.freq);
    sdl_unsupported(name, what, at);
  }
  if (!sdl_audio_format(s.format)) {
    snprintf(what, sizeof what, "audio format 0x%x", (unsigned)s.format);
    sdl_unsupported(name, what, at);
  }
  if (!s.samples)
    s.samples = sdl_power2((uint32_t)s.freq / 1000 * 46);
  if (s.samples > SDL_AUDIO_SAMPLES_MAX) {
    snprintf(what, sizeof what, "%lu samples (32768 at most)", (unsigned long)s.samples);
    sdl_unsupported(name, what, at);
  }
  sdl_audio_sizes(&s);
  if (obtained)
    sdl_audio_out(obtained, &s, 1, at);
  if (device) {
    const uint64_t n = c_strlen(device, at);
    if (n != sizeof sdl_device_text - 1 || memcmp(c_str(device), sdl_device_text, (size_t)n))
      return 0;
  }
  if (sdl_audio.id || !rt_sdl_host_audio_open())
    return 0;
  /* The device itself: S16LSB, its samples a power of two. SDL converts what the program may not see. */
  if (allowed & SDL_AUDIO_ALLOW_FORMAT)
    s.format = SDL_AUDIO_S16LSB;
  if (allowed & SDL_AUDIO_ALLOW_SAMPLES)
    s.samples = sdl_power2(s.samples);
  sdl_audio_sizes(&s);
  if (obtained)
    sdl_audio_out(obtained, &s, 1, at);
  sdl_audio.spec = s;
  sdl_audio.paused = 1;
  sdl_audio.buf = sdl_guest_alloc(s.size, name, at);
  sdl_audio.block = sdl_host_alloc((size_t)s.samples * 2 * sizeof *sdl_audio.block, name, at);
  sdl_audio.pos = s.samples; /* no block yet */
  sdl_audio.id = id;
  return 1;
}

/* int SDL_OpenAudio(SDL_AudioSpec *desired, SDL_AudioSpec *obtained): device 1; starts AUDIO if it does not run. 0, or
 * -1. Without obtained the program gets the spec it asked for, and its silence and size in desired. */
void rt_sdl_SDL_OpenAudio(guest_cpu *cpu, uint64_t at)
{
  const uint64_t desired = cpu->x[0], obtained = cpu->x[1];
  if (!sdl_counts[SDL_SUB_AUDIO])
    sdl_init(SDL_INIT_AUDIO_, "SDL_OpenAudio", at);
  cpu->x[0] = UINT32_MAX;
  if (sdl_audio.id == 1 ||
      !sdl_audio_open(1, 0, desired, obtained, obtained ? SDL_AUDIO_ALLOW_FORMAT | SDL_AUDIO_ALLOW_SAMPLES : 0,
                      "SDL_OpenAudio", at))
    return;
  if (!obtained) {
    g_st8(desired + SDL_A_SILENCE, sdl_audio.spec.silence, at);
    g_st32(desired + SDL_A_SIZE, sdl_audio.spec.size, at);
  }
  cpu->x[0] = 0;
}

/* SDL_AudioDeviceID SDL_OpenAudioDevice(const char *device, int iscapture, const SDL_AudioSpec *desired, SDL_AudioSpec
 * *obtained, int allowed_changes): device 2, or 0. */
void rt_sdl_SDL_OpenAudioDevice(guest_cpu *cpu, uint64_t at)
{
  if (!sdl_counts[SDL_SUB_AUDIO] || (uint32_t)cpu->x[1])
    cpu->x[0] = 0;
  else
    cpu->x[0] = sdl_audio_open(2, cpu->x[0], cpu->x[2], cpu->x[3], (int32_t)(uint32_t)cpu->x[4], "SDL_OpenAudioDevice",
                               at)
                    ? 2
                    : 0;
}

/* Whether id is the open device's. */
static int sdl_audio_is(uint32_t id)
{
  return id && id == sdl_audio.id;
}

/* void SDL_CloseAudio(void) */
void rt_sdl_SDL_CloseAudio(guest_cpu *cpu, uint64_t at)
{
  (void)cpu;
  if (sdl_audio_is(1))
    sdl_audio_close("SDL_CloseAudio", at);
}

/* void SDL_CloseAudioDevice(SDL_AudioDeviceID dev) */
void rt_sdl_SDL_CloseAudioDevice(guest_cpu *cpu, uint64_t at)
{
  if (sdl_audio_is((uint32_t)cpu->x[0]))
    sdl_audio_close("SDL_CloseAudioDevice", at);
}

/* SDL_AudioStatus: 0 stopped, 1 playing, 2 paused. */
static uint32_t sdl_audio_status(uint32_t id)
{
  return !sdl_audio_is(id) ? 0 : sdl_audio.paused ? 2 : 1;
}

/* SDL_AudioStatus SDL_GetAudioStatus(void) */
void rt_sdl_SDL_GetAudioStatus(guest_cpu *cpu, uint64_t at)
{
  sdl_serve(cpu, at);
  cpu->x[0] = sdl_audio_status(1);
}

/* SDL_AudioStatus SDL_GetAudioDeviceStatus(SDL_AudioDeviceID dev) */
void rt_sdl_SDL_GetAudioDeviceStatus(guest_cpu *cpu, uint64_t at)
{
  sdl_serve(cpu, at);
  cpu->x[0] = sdl_audio_status((uint32_t)cpu->x[0]);
}

/* A pause takes effect at the next block. */
static void sdl_audio_pause(uint32_t id, uint64_t on)
{
  if (sdl_audio_is(id))
    sdl_audio.paused = (uint32_t)on != 0;
}

/* void SDL_PauseAudio(int pause_on) */
void rt_sdl_SDL_PauseAudio(guest_cpu *cpu, uint64_t at)
{
  (void)at;
  sdl_audio_pause(1, cpu->x[0]);
}

/* void SDL_PauseAudioDevice(SDL_AudioDeviceID dev, int pause_on) */
void rt_sdl_SDL_PauseAudioDevice(guest_cpu *cpu, uint64_t at)
{
  (void)at;
  sdl_audio_pause((uint32_t)cpu->x[0], cpu->x[1]);
}

/* A lock keeps the callback from running and the queue from draining. The callback runs with the device locked in SDL,
 * so inside it both calls do nothing. */
static void sdl_audio_lock(uint32_t id)
{
  if (sdl_audio_is(id) && !sdl_audio.calling)
    sdl_audio.locks++;
}

static void sdl_audio_unlock(guest_cpu *cpu, uint32_t id, uint64_t at)
{
  if (sdl_audio_is(id) && !sdl_audio.calling && sdl_audio.locks && !--sdl_audio.locks)
    sdl_serve(cpu, at);
}

/* void SDL_LockAudio(void) */
void rt_sdl_SDL_LockAudio(guest_cpu *cpu, uint64_t at)
{
  (void)cpu;
  (void)at;
  sdl_audio_lock(1);
}

/* void SDL_LockAudioDevice(SDL_AudioDeviceID dev) */
void rt_sdl_SDL_LockAudioDevice(guest_cpu *cpu, uint64_t at)
{
  (void)at;
  sdl_audio_lock((uint32_t)cpu->x[0]);
}

/* void SDL_UnlockAudio(void) */
void rt_sdl_SDL_UnlockAudio(guest_cpu *cpu, uint64_t at)
{
  sdl_audio_unlock(cpu, 1, at);
}

/* void SDL_UnlockAudioDevice(SDL_AudioDeviceID dev) */
void rt_sdl_SDL_UnlockAudioDevice(guest_cpu *cpu, uint64_t at)
{
  sdl_audio_unlock(cpu, (uint32_t)cpu->x[0], at);
}

/* int SDL_QueueAudio(SDL_AudioDeviceID dev, const void *data, Uint32 len): 0, or -1 for a device with a callback. The
 * queue is host memory. */
void rt_sdl_SDL_QueueAudio(guest_cpu *cpu, uint64_t at)
{
  const uint64_t data = cpu->x[1];
  const uint32_t len = (uint32_t)cpu->x[2];
  if (!sdl_audio_is((uint32_t)cpu->x[0]) || sdl_audio.spec.callback) {
    cpu->x[0] = UINT32_MAX;
    return;
  }
  cpu->x[0] = 0;
  if (!len)
    return;
  const uint8_t *from = c_ptr(data, len, at);
  if (sdl_audio.cap - sdl_audio.first - sdl_audio.queued < len) {
    const size_t need = sdl_audio.queued + len;
    if (need <= sdl_audio.cap / 2) {
      memmove(sdl_audio.queue, sdl_audio.queue + sdl_audio.first, sdl_audio.queued);
    } else {
      size_t cap = 16384;
      while (cap / 2 < need) /* half free, so that moving the bytes down stays rare */
        cap *= 2;
      uint8_t *q = sdl_host_alloc(cap, "SDL_QueueAudio", at);
      if (sdl_audio.queued)
        memcpy(q, sdl_audio.queue + sdl_audio.first, sdl_audio.queued);
      free(sdl_audio.queue);
      sdl_audio.queue = q;
      sdl_audio.cap = cap;
    }
    sdl_audio.first = 0;
  }
  memcpy(sdl_audio.queue + sdl_audio.first + sdl_audio.queued, from, len);
  sdl_audio.queued += len;
}

/* Uint32 SDL_GetQueuedAudioSize(SDL_AudioDeviceID dev): the bytes not in a block yet. */
void rt_sdl_SDL_GetQueuedAudioSize(guest_cpu *cpu, uint64_t at)
{
  sdl_serve(cpu, at);
  cpu->x[0] = sdl_audio_is((uint32_t)cpu->x[0]) ? (uint32_t)sdl_audio.queued : 0;
}

/* void SDL_ClearQueuedAudio(SDL_AudioDeviceID dev) */
void rt_sdl_SDL_ClearQueuedAudio(guest_cpu *cpu, uint64_t at)
{
  (void)at;
  if (sdl_audio_is((uint32_t)cpu->x[0]))
    sdl_audio.first = sdl_audio.queued = 0;
}

/* src * volume / 128: the product wraps at 32 bits, the division is toward 0. */
static int32_t sdl_volume(int32_t src, int32_t volume)
{
  return (int32_t)((uint32_t)src * (uint32_t)volume) / 128;
}

static int64_t sdl_limit(int64_t v, int64_t lo, int64_t hi)
{
  return v < lo ? lo : v > hi ? hi : v;
}

/* The bits of one mixed sample: src's at a volume, plus dst's. */
static uint32_t sdl_mix(uint32_t dst, uint32_t src, uint32_t format, int32_t volume)
{
  switch (format & ~SDL_AUDIO_BIG) {
  case 0x0008: {
    const uint8_t s = (uint8_t)(sdl_volume((int32_t)src - 128, volume) + 128);
    return (uint32_t)sdl_limit((int64_t)dst + s - 128, 0, 255);
  }
  case 0x8008: {
    const int8_t s = (int8_t)(uint8_t)sdl_volume((int8_t)(uint8_t)src, volume);
    return (uint8_t)sdl_limit((int64_t)(int8_t)(uint8_t)dst + s, -128, 127);
  }
  case 0x0010: {
    const int16_t s = (int16_t)(uint16_t)sdl_volume((int32_t)src - 32768, volume);
    return (uint32_t)(sdl_limit((int64_t)dst - 32768 + s, -32768, 32767) + 32768);
  }
  case 0x8010: {
    const int16_t s = (int16_t)(uint16_t)sdl_volume((int16_t)(uint16_t)src, volume);
    return (uint16_t)sdl_limit((int64_t)(int16_t)(uint16_t)dst + s, -32768, 32767);
  }
  case 0x8020:
    return (uint32_t)sdl_limit((int64_t)(int32_t)src * volume / 128 + (int32_t)dst, INT32_MIN, INT32_MAX);
  default: { /* F32 */
    const float most = 0x1.fffffep+127f; /* FLT_MAX */
    float d, x;
    memcpy(&d, &dst, 4);
    memcpy(&x, &src, 4);
    double sum = (double)d + (double)((x * (float)volume) * 0.0078125f);
    if (sum != sum)
      return 0x7fc00000u; /* its sign would be the host's */
    if (sum > most)
      sum = most;
    if (sum < -most)
      sum = -most;
    d = (float)sum;
    memcpy(&dst, &d, 4);
    return dst;
  }
  }
}

static void sdl_mix_audio(uint64_t dst, uint64_t src, uint32_t format, uint32_t len, int32_t volume, const char *name,
                          uint64_t at)
{
  if (!volume)
    return;
  if (!sdl_audio_format(format)) {
    char what[40];
    snprintf(what, sizeof what, "audio format 0x%x", (unsigned)format);
    sdl_unsupported(name, what, at);
  }
  const uint32_t width = (format & 0xff) / 8, bytes = len / width * width;
  const int big = (format & SDL_AUDIO_BIG) != 0;
  if (!bytes)
    return;
  uint8_t *d = c_ptr(dst, bytes, at);
  const uint8_t *s = c_ptr(src, bytes, at);
  for (uint32_t i = 0; i < bytes; i += width) {
    const uint32_t v =
        sdl_mix(sdl_sample_bits(d + i, width, big), sdl_sample_bits(s + i, width, big), format, volume);
    for (uint32_t k = 0; k < width; k++)
      d[i + k] = (uint8_t)(v >> 8 * (big ? width - 1 - k : k));
  }
}

/* void SDL_MixAudioFormat(Uint8 *dst, const Uint8 *src, SDL_AudioFormat format, Uint32 len, int volume) */
void rt_sdl_SDL_MixAudioFormat(guest_cpu *cpu, uint64_t at)
{
  sdl_mix_audio(cpu->x[0], cpu->x[1], (uint16_t)cpu->x[2], (uint32_t)cpu->x[3], (int32_t)(uint32_t)cpu->x[4],
                "SDL_MixAudioFormat", at);
}

/* void SDL_MixAudio(Uint8 *dst, const Uint8 *src, Uint32 len, int volume): in device 1's format. */
void rt_sdl_SDL_MixAudio(guest_cpu *cpu, uint64_t at)
{
  if (sdl_audio_is(1))
    sdl_mix_audio(cpu->x[0], cpu->x[1], sdl_audio.spec.format, (uint32_t)cpu->x[2], (int32_t)(uint32_t)cpu->x[3],
                  "SDL_MixAudio", at);
}

/* ---- Windows */

/* SDL_Window *SDL_CreateWindow(const char *title, int x, int y, int w, int h, Uint32 flags): one window, 1280x720,
 * after SDL_Init(SDL_INIT_VIDEO). The title, position and flags are ignored. */
void rt_sdl_SDL_CreateWindow(guest_cpu *cpu, uint64_t at)
{
  const int32_t w = (int32_t)(uint32_t)cpu->x[3], h = (int32_t)(uint32_t)cpu->x[4];
  if (!sdl_counts[SDL_SUB_VIDEO])
    sdl_unsupported("SDL_CreateWindow", "a window before SDL_Init(SDL_INIT_VIDEO)", at);
  if (w != SDL_W || h != SDL_H) {
    char what[64];
    snprintf(what, sizeof what, "a window of %ldx%ld (1280x720 only)", (long)w, (long)h);
    sdl_unsupported("SDL_CreateWindow", what, at);
  }
  for (size_t i = 0; i < sdl_nhandles; i++)
    if (!sdl_handles[i].dead && sdl_handles[i].kind == SDL_K_WINDOW)
      sdl_unsupported("SDL_CreateWindow", "a second window", at);
  sdl_window *win = sdl_host_alloc(sizeof *win, "SDL_CreateWindow", at);
  cpu->x[0] = sdl_new_handle(SDL_K_WINDOW, win, "SDL_CreateWindow", at);
}

/* void SDL_DestroyWindow(SDL_Window *window): destroys its renderer too. */
void rt_sdl_SDL_DestroyWindow(guest_cpu *cpu, uint64_t at)
{
  sdl_get(cpu->x[0], SDL_K_WINDOW, "SDL_DestroyWindow", at);
  sdl_kill_window(sdl_find(cpu->x[0]), at);
}

/* ---- Renderers */

/* SDL_Renderer *SDL_CreateRenderer(SDL_Window *window, int index, Uint32 flags): one per window; index -1 or 0;
 * flags from SOFTWARE, ACCELERATED, PRESENTVSYNC and TARGETTEXTURE. The draw colour starts (0, 0, 0, 255), the blend
 * mode NONE, and the screen all zero bytes. */
void rt_sdl_SDL_CreateRenderer(guest_cpu *cpu, uint64_t at)
{
  const uint64_t wh = cpu->x[0];
  sdl_window *win = sdl_get(wh, SDL_K_WINDOW, "SDL_CreateRenderer", at);
  const int32_t index = (int32_t)(uint32_t)cpu->x[1];
  const uint32_t flags = (uint32_t)cpu->x[2];
  if (index != -1 && index != 0) {
    char what[64];
    snprintf(what, sizeof what, "driver index %ld", (long)index);
    sdl_unsupported("SDL_CreateRenderer", what, at);
  }
  if (flags & ~SDL_RENDERER_FLAGS_) {
    char what[64];
    snprintf(what, sizeof what, "renderer flags 0x%x", (unsigned)flags);
    sdl_unsupported("SDL_CreateRenderer", what, at);
  }
  if (win->renderer)
    sdl_unsupported("SDL_CreateRenderer", "a second renderer for a window", at);
  sdl_renderer *r = sdl_host_alloc(sizeof *r, "SDL_CreateRenderer", at);
  r->window = wh;
  r->color[3] = 255;
  r->blend = SDL_BLEND_NONE;
  r->fb = sdl_host_alloc((size_t)SDL_STRIDE * SDL_H, "SDL_CreateRenderer", at);
  r->px = r->fb;
  r->tw = SDL_W;
  r->th = SDL_H;
  r->view = sdl_whole_view(SDL_W, SDL_H);
  win->renderer = sdl_new_handle(SDL_K_RENDERER, r, "SDL_CreateRenderer", at);
  cpu->x[0] = win->renderer;
}

/* void SDL_DestroyRenderer(SDL_Renderer *renderer): destroys its textures too. */
void rt_sdl_SDL_DestroyRenderer(guest_cpu *cpu, uint64_t at)
{
  sdl_get(cpu->x[0], SDL_K_RENDERER, "SDL_DestroyRenderer", at);
  sdl_kill_renderer(sdl_find(cpu->x[0]), at);
}

/* ---- Textures */

/* A new texture's handle: sides 1 to 4096, blend mode NONE, all mods 255 (as libSDL2.a's SDL_CreateTexture leaves
 * them), pixels all zero. A streaming texture also gets its zeroed guest buffer, which SDL_LockTexture hands out
 * (SDL_UpdateTexture does not write it, as the Switch's GLES2 backend does not). */
static uint64_t sdl_new_texture(uint64_t rh, uint32_t format, int access, int32_t w, int32_t h, const char *name,
                                uint64_t at)
{
  if (w < 1 || h < 1 || w > SDL_TEXTURE_MAX || h > SDL_TEXTURE_MAX) {
    char what[64];
    snprintf(what, sizeof what, "a texture of %ldx%ld", (long)w, (long)h);
    sdl_unsupported(name, what, at);
  }
  sdl_texture *t = sdl_host_alloc(sizeof *t, name, at);
  t->renderer = rh;
  t->format = format;
  t->access = access;
  t->w = w;
  t->h = h;
  t->blend = SDL_BLEND_NONE;
  t->mod = 255;
  t->cmod[0] = t->cmod[1] = t->cmod[2] = 255;
  t->opaque = sdl_format_of(format)->alpha ? 0 : 255;
  t->rgba = sdl_host_alloc((size_t)w * (size_t)h * 4, name, at);
  if (access == SDL_ACCESS_STREAMING)
    t->buf = sdl_guest_alloc((uint64_t)w * (uint64_t)h * 4, name, at);
  return sdl_new_handle(SDL_K_TEXTURE, t, name, at);
}

/* SDL_Texture *SDL_CreateTexture(SDL_Renderer *renderer, Uint32 format, int access, int w, int h): one of the four
 * formats (036 added the X ones); STATIC, STREAMING or TARGET. */
void rt_sdl_SDL_CreateTexture(guest_cpu *cpu, uint64_t at)
{
  static const char name[] = "SDL_CreateTexture";
  const uint64_t rh = cpu->x[0];
  sdl_get(rh, SDL_K_RENDERER, name, at);
  const uint32_t format = (uint32_t)cpu->x[1];
  const int32_t access = (int32_t)(uint32_t)cpu->x[2];
  if (!sdl_format_of(format))
    sdl_bad_format(name, format, at);
  if (access != SDL_ACCESS_STATIC && access != SDL_ACCESS_STREAMING && access != SDL_ACCESS_TARGET) {
    char what[64];
    snprintf(what, sizeof what, "texture access %ld", (long)access);
    sdl_unsupported(name, what, at);
  }
  cpu->x[0] = sdl_new_texture(rh, format, access, (int32_t)(uint32_t)cpu->x[3], (int32_t)(uint32_t)cpu->x[4], name, at);
}

/* void SDL_DestroyTexture(SDL_Texture *texture) */
void rt_sdl_SDL_DestroyTexture(guest_cpu *cpu, uint64_t at)
{
  sdl_get(cpu->x[0], SDL_K_TEXTURE, "SDL_DestroyTexture", at);
  sdl_kill_texture(sdl_find(cpu->x[0]), at);
}

/* int SDL_UpdateTexture(SDL_Texture *texture, const SDL_Rect *rect, const void *pixels, int pitch): rect (NULL: the
 * whole texture) is clipped to the texture; its rows of w * 4 bytes are read from pixels, pitch bytes apart, and
 * converted into the texture. Nothing left after clipping returns 0. A null pixels, a pitch of 0 or less, or a
 * locked texture stops. Returns 0. */
void rt_sdl_SDL_UpdateTexture(guest_cpu *cpu, uint64_t at)
{
  sdl_texture *t = sdl_get(cpu->x[0], SDL_K_TEXTURE, "SDL_UpdateTexture", at);
  const uint64_t rect = cpu->x[1], pixels = cpu->x[2];
  const int32_t pitch = (int32_t)(uint32_t)cpu->x[3];
  if (t->locked)
    sdl_unsupported("SDL_UpdateTexture", "updating a locked texture", at);
  if (!pixels)
    sdl_unsupported("SDL_UpdateTexture", "a null pixels pointer", at);
  if (pitch <= 0)
    sdl_unsupported("SDL_UpdateTexture", "a pitch of 0 or less", at);
  sdl_rect c = {0, 0, t->w, t->h};
  if (rect)
    c = sdl_read_rect(rect, at);
  if (sdl_clip(&c, t->w, t->h))
    sdl_convert(t, c, pixels, (uint64_t)pitch, at);
  cpu->x[0] = 0;
}

/* int SDL_LockTexture(SDL_Texture *texture, const SDL_Rect *rect, void **pixels, int *pitch): streaming textures
 * only. rect (NULL: the whole texture) is clipped to the texture; *pixels (a little-endian guest pointer) gets the
 * guest buffer plus rect.y * pitch + rect.x * 4, and *pitch (a little-endian int) the texture's width times 4.
 * Returns 0. Locking twice, or a rect with nothing left, stops. */
void rt_sdl_SDL_LockTexture(guest_cpu *cpu, uint64_t at)
{
  sdl_texture *t = sdl_get(cpu->x[0], SDL_K_TEXTURE, "SDL_LockTexture", at);
  const uint64_t rect = cpu->x[1], pixels_out = cpu->x[2], pitch_out = cpu->x[3];
  if (t->access != SDL_ACCESS_STREAMING)
    sdl_unsupported("SDL_LockTexture", "locking a texture that is not streaming", at);
  if (t->locked)
    sdl_unsupported("SDL_LockTexture", "locking a locked texture", at);
  sdl_rect c = {0, 0, t->w, t->h};
  if (rect)
    c = sdl_read_rect(rect, at);
  if (!sdl_clip(&c, t->w, t->h))
    sdl_unsupported("SDL_LockTexture", "a lock rect outside the texture", at);
  const uint64_t pitch = (uint64_t)t->w * 4;
  g_st64(pixels_out, t->buf + (uint64_t)c.y * pitch + (uint64_t)c.x * 4, at);
  g_st32(pitch_out, pitch, at);
  t->locked = 1;
  t->lx = c.x;
  t->ly = c.y;
  t->lw = c.w;
  t->lh = c.h;
  cpu->x[0] = 0;
}

/* void SDL_UnlockTexture(SDL_Texture *texture): converts only the locked rect from the guest buffer. Nothing for a
 * texture that is not streaming or not locked, as SDL. */
void rt_sdl_SDL_UnlockTexture(guest_cpu *cpu, uint64_t at)
{
  sdl_texture *t = sdl_get(cpu->x[0], SDL_K_TEXTURE, "SDL_UnlockTexture", at);
  if (t->access != SDL_ACCESS_STREAMING || !t->locked)
    return;
  const uint64_t pitch = (uint64_t)t->w * 4;
  const sdl_rect c = {t->lx, t->ly, t->lw, t->lh};
  sdl_convert(t, c, t->buf + (uint64_t)c.y * pitch + (uint64_t)c.x * 4, pitch, at);
  t->locked = 0;
}

/* int SDL_SetTextureBlendMode(SDL_Texture *texture, SDL_BlendMode blendMode): NONE or BLEND; returns 0. */
void rt_sdl_SDL_SetTextureBlendMode(guest_cpu *cpu, uint64_t at)
{
  sdl_texture *t = sdl_get(cpu->x[0], SDL_K_TEXTURE, "SDL_SetTextureBlendMode", at);
  t->blend = sdl_blend_mode(cpu->x[1], "SDL_SetTextureBlendMode", at);
  cpu->x[0] = 0;
}

/* int SDL_SetTextureAlphaMod(SDL_Texture *texture, Uint8 alpha): returns 0. */
void rt_sdl_SDL_SetTextureAlphaMod(guest_cpu *cpu, uint64_t at)
{
  sdl_texture *t = sdl_get(cpu->x[0], SDL_K_TEXTURE, "SDL_SetTextureAlphaMod", at);
  t->mod = (uint8_t)cpu->x[1];
  cpu->x[0] = 0;
}

/* int SDL_SetTextureColorMod(SDL_Texture *texture, Uint8 r, Uint8 g, Uint8 b): returns 0. */
void rt_sdl_SDL_SetTextureColorMod(guest_cpu *cpu, uint64_t at)
{
  sdl_texture *t = sdl_get(cpu->x[0], SDL_K_TEXTURE, "SDL_SetTextureColorMod", at);
  t->cmod[0] = (uint8_t)cpu->x[1];
  t->cmod[1] = (uint8_t)cpu->x[2];
  t->cmod[2] = (uint8_t)cpu->x[3];
  cpu->x[0] = 0;
}

/* Stores a 32-bit little-endian value through a guest out pointer, or nothing for NULL. */
static void sdl_out32(uint64_t addr, uint32_t v, uint64_t at)
{
  if (addr)
    g_st32(addr, v, at);
}

/* int SDL_QueryTexture(SDL_Texture *texture, Uint32 *format, int *access, int *w, int *h): each out pointer may be
 * NULL. Returns 0. */
void rt_sdl_SDL_QueryTexture(guest_cpu *cpu, uint64_t at)
{
  const sdl_texture *t = sdl_get(cpu->x[0], SDL_K_TEXTURE, "SDL_QueryTexture", at);
  sdl_out32(cpu->x[1], t->format, at);
  sdl_out32(cpu->x[2], (uint32_t)t->access, at);
  sdl_out32(cpu->x[3], (uint32_t)t->w, at);
  sdl_out32(cpu->x[4], (uint32_t)t->h, at);
  cpu->x[0] = 0;
}

/* ---- The target and its view */

/* int SDL_SetRenderTarget(SDL_Renderer *renderer, SDL_Texture *texture): a TARGET texture of this renderer, or NULL
 * for the screen. Entering a texture always starts with the whole texture, scale 1 and no clip, as SDL; only the
 * screen's view is kept, and NULL restores it. The target already set changes nothing. Returns 0. */
void rt_sdl_SDL_SetRenderTarget(guest_cpu *cpu, uint64_t at)
{
  sdl_renderer *r = sdl_get(cpu->x[0], SDL_K_RENDERER, "SDL_SetRenderTarget", at);
  const uint64_t th = cpu->x[1];
  if (!th) {
    sdl_target_screen(r);
  } else {
    sdl_texture *t = sdl_get(th, SDL_K_TEXTURE, "SDL_SetRenderTarget", at);
    if (t->renderer != cpu->x[0])
      sdl_unsupported("SDL_SetRenderTarget", "a texture of another renderer", at);
    if (t->access != SDL_ACCESS_TARGET)
      sdl_unsupported("SDL_SetRenderTarget", "a texture without SDL_TEXTUREACCESS_TARGET", at);
    if (r->target != th) {
      if (!r->target)
        r->screen = r->view;
      r->target = th;
      r->px = t->rgba;
      r->tw = t->w;
      r->th = t->h;
      r->view = sdl_whole_view(t->w, t->h);
    }
  }
  cpu->x[0] = 0;
}

/* int SDL_GetRendererOutputSize(SDL_Renderer *renderer, int *w, int *h): the current target's size; each out pointer
 * may be NULL. Returns 0. */
void rt_sdl_SDL_GetRendererOutputSize(guest_cpu *cpu, uint64_t at)
{
  const sdl_renderer *r = sdl_get(cpu->x[0], SDL_K_RENDERER, "SDL_GetRendererOutputSize", at);
  sdl_out32(cpu->x[1], (uint32_t)r->tw, at);
  sdl_out32(cpu->x[2], (uint32_t)r->th, at);
  cpu->x[0] = 0;
}

/* The float in the low 32 bits of a vector register's first half. */
static float sdl_float(uint64_t v)
{
  const uint32_t bits = (uint32_t)v;
  float f;
  memcpy(&f, &bits, 4);
  return f;
}

/* int SDL_RenderSetScale(SDL_Renderer *renderer, float scaleX, float scaleY): s0 and s1; finite and above 0.
 * Returns 0. */
void rt_sdl_SDL_RenderSetScale(guest_cpu *cpu, uint64_t at)
{
  sdl_renderer *r = sdl_get(cpu->x[0], SDL_K_RENDERER, "SDL_RenderSetScale", at);
  const float sx = sdl_float(cpu->v[0][0]), sy = sdl_float(cpu->v[1][0]);
  const double most = 3.4028234663852886e38; /* the largest finite float */
  if (!(sx > 0.0f && sy > 0.0f && (double)sx <= most && (double)sy <= most))
    sdl_unsupported("SDL_RenderSetScale", "a scale that is not a finite number above 0", at);
  r->view.sx = sx;
  r->view.sy = sy;
  cpu->x[0] = 0;
}

/* int SDL_RenderSetViewport(SDL_Renderer *renderer, const SDL_Rect *rect): each field times the scale in force,
 * rounded down; NULL is the whole target. A width or height of 0 or less leaves nothing to draw on. Returns 0. */
void rt_sdl_SDL_RenderSetViewport(guest_cpu *cpu, uint64_t at)
{
  static const char name[] = "SDL_RenderSetViewport";
  sdl_renderer *r = sdl_get(cpu->x[0], SDL_K_RENDERER, name, at);
  sdl_view *v = &r->view;
  if (cpu->x[1]) {
    const sdl_rect g = sdl_read_rect(cpu->x[1], at);
    v->vx = sdl_pixel((double)g.x * (double)v->sx, name, at);
    v->vy = sdl_pixel((double)g.y * (double)v->sy, name, at);
    v->vw = sdl_pixel((double)g.w * (double)v->sx, name, at);
    v->vh = sdl_pixel((double)g.h * (double)v->sy, name, at);
    if (v->vx + v->vw > SDL_EDGE_MAX || v->vy + v->vh > SDL_EDGE_MAX)
      sdl_unsupported(name, "a coordinate beyond 2^30 pixels", at);
  } else {
    v->vx = v->vy = 0;
    v->vw = r->tw;
    v->vh = r->th;
  }
  cpu->x[0] = 0;
}

/* One axis of a clip rect: [pos, pos + size) times the scale, each rounded down. The ends are held within
 * +/-2 * SDL_EDGE_MAX: no target pixel is that far from a viewport's corner, so the picture is the same. */
static void sdl_clip_axis(int32_t pos, int32_t size, float scale, int64_t *lo, int64_t *hi)
{
  const double most = 2.0 * (double)SDL_EDGE_MAX;
  double a = sdl_whole((double)pos * (double)scale);
  double b = a + sdl_whole((double)size * (double)scale);
  a = a < -most ? -most : a > most ? most : a;
  b = b < -most ? -most : b > most ? most : b;
  *lo = (int64_t)a;
  *hi = (int64_t)b;
}

/* int SDL_RenderSetClipRect(SDL_Renderer *renderer, const SDL_Rect *rect): each field times the scale in force,
 * rounded down, relative to the viewport. NULL, or a negative width or height, turns clipping off; a width or height
 * of 0 clips everything away. Returns 0. */
void rt_sdl_SDL_RenderSetClipRect(guest_cpu *cpu, uint64_t at)
{
  sdl_renderer *r = sdl_get(cpu->x[0], SDL_K_RENDERER, "SDL_RenderSetClipRect", at);
  sdl_view *v = &r->view;
  v->clipped = 0;
  if (cpu->x[1]) {
    const sdl_rect g = sdl_read_rect(cpu->x[1], at);
    if (g.w >= 0 && g.h >= 0) {
      v->clipped = 1;
      sdl_clip_axis(g.x, g.w, v->sx, &v->clip.x0, &v->clip.x1);
      sdl_clip_axis(g.y, g.h, v->sy, &v->clip.y0, &v->clip.y1);
    }
  }
  cpu->x[0] = 0;
}

/* int SDL_RenderSetLogicalSize(SDL_Renderer *renderer, int w, int h): the viewport becomes the largest centred box of
 * w:h that fits the target, worked out in integers, and both scales the fitting axis's. The clip rect is not changed
 * and the bars are not drawn. A side of 0 resets the viewport and the scale; otherwise a negative side
 * stops. Returns 0. */
void rt_sdl_SDL_RenderSetLogicalSize(guest_cpu *cpu, uint64_t at)
{
  sdl_renderer *r = sdl_get(cpu->x[0], SDL_K_RENDERER, "SDL_RenderSetLogicalSize", at);
  const int64_t w = (int32_t)(uint32_t)cpu->x[1], h = (int32_t)(uint32_t)cpu->x[2], tw = r->tw, th = r->th;
  sdl_view *v = &r->view;
  if (w != 0 && h != 0 && (w < 0 || h < 0))
    sdl_unsupported("SDL_RenderSetLogicalSize", "a negative size", at);
  v->vw = tw;
  v->vh = th;
  if (w == 0 || h == 0) {
    v->sx = 1.0f;
  } else if (w * th >= h * tw) {
    v->vh = h * tw / w;
    v->sx = (float)tw / (float)w;
  } else {
    v->vw = w * th / h;
    v->sx = (float)th / (float)h;
  }
  v->sy = v->sx;
  v->vx = (tw - v->vw) / 2;
  v->vy = (th - v->vh) / 2;
  cpu->x[0] = 0;
}

/* ---- Drawing */

/* int SDL_SetRenderDrawColor(SDL_Renderer *renderer, Uint8 r, Uint8 g, Uint8 b, Uint8 a): returns 0. */
void rt_sdl_SDL_SetRenderDrawColor(guest_cpu *cpu, uint64_t at)
{
  sdl_renderer *r = sdl_get(cpu->x[0], SDL_K_RENDERER, "SDL_SetRenderDrawColor", at);
  r->color[0] = (uint8_t)cpu->x[1];
  r->color[1] = (uint8_t)cpu->x[2];
  r->color[2] = (uint8_t)cpu->x[3];
  r->color[3] = (uint8_t)cpu->x[4];
  cpu->x[0] = 0;
}

/* int SDL_SetRenderDrawBlendMode(SDL_Renderer *renderer, SDL_BlendMode blendMode): NONE or BLEND; returns 0. */
void rt_sdl_SDL_SetRenderDrawBlendMode(guest_cpu *cpu, uint64_t at)
{
  sdl_renderer *r = sdl_get(cpu->x[0], SDL_K_RENDERER, "SDL_SetRenderDrawBlendMode", at);
  r->blend = sdl_blend_mode(cpu->x[1], "SDL_SetRenderDrawBlendMode", at);
  cpu->x[0] = 0;
}

/* int SDL_RenderClear(SDL_Renderer *renderer): the whole target gets the draw colour, whatever the blend mode, the
 * viewport and the clip rect; returns 0. */
void rt_sdl_SDL_RenderClear(guest_cpu *cpu, uint64_t at)
{
  sdl_renderer *r = sdl_get(cpu->x[0], SDL_K_RENDERER, "SDL_RenderClear", at);
  const sdl_box all = {0, 0, r->tw, r->th};
  sdl_fill(r, &all, SDL_BLEND_NONE);
  cpu->x[0] = 0;
}

/* int SDL_RenderFillRect(SDL_Renderer *renderer, const SDL_Rect *rect): NULL is the whole viewport; with the draw
 * blend mode. Returns 0. */
void rt_sdl_SDL_RenderFillRect(guest_cpu *cpu, uint64_t at)
{
  sdl_renderer *r = sdl_get(cpu->x[0], SDL_K_RENDERER, "SDL_RenderFillRect", at);
  sdl_box b;
  if (sdl_rect_box(r, cpu->x[1], &b, "SDL_RenderFillRect", at) && sdl_view_clip(r, &b))
    sdl_fill(r, &b, r->blend);
  cpu->x[0] = 0;
}

/* int SDL_RenderFillRects(SDL_Renderer *renderer, const SDL_Rect *rects, int count): each rect in order, as
 * SDL_RenderFillRect. A count below 1 draws nothing; a null rects stops. Returns 0. */
void rt_sdl_SDL_RenderFillRects(guest_cpu *cpu, uint64_t at)
{
  sdl_renderer *r = sdl_get(cpu->x[0], SDL_K_RENDERER, "SDL_RenderFillRects", at);
  const uint64_t rects = cpu->x[1];
  const int32_t count = (int32_t)(uint32_t)cpu->x[2];
  if (!rects)
    sdl_unsupported("SDL_RenderFillRects", "a null rects array", at);
  for (int32_t i = 0; i < count; i++) {
    const sdl_rect g = sdl_read_rect(rects + (uint64_t)i * 16, at);
    sdl_fill_rect(r, g.x, g.y, g.w, g.h, "SDL_RenderFillRects", at);
  }
  cpu->x[0] = 0;
}

/* int SDL_RenderDrawPoint(SDL_Renderer *renderer, int x, int y): a 1x1 rect. Returns 0. */
void rt_sdl_SDL_RenderDrawPoint(guest_cpu *cpu, uint64_t at)
{
  sdl_renderer *r = sdl_get(cpu->x[0], SDL_K_RENDERER, "SDL_RenderDrawPoint", at);
  sdl_fill_rect(r, (int32_t)(uint32_t)cpu->x[1], (int32_t)(uint32_t)cpu->x[2], 1, 1, "SDL_RenderDrawPoint", at);
  cpu->x[0] = 0;
}

typedef struct {
  int32_t x, y;
} sdl_point;

/* An SDL_Point in guest memory: 2 little-endian ints. */
static sdl_point sdl_read_point(uint64_t addr, uint64_t at)
{
  sdl_point p;
  c_ptr(addr, 8, at);
  p.x = (int32_t)(uint32_t)g_ld32(addr, at);
  p.y = (int32_t)(uint32_t)g_ld32(addr + 4, at);
  return p;
}

/* int SDL_RenderDrawPoints(SDL_Renderer *renderer, const SDL_Point *points, int count): each point in order. A count
 * below 1 draws nothing; a null points stops. Returns 0. */
void rt_sdl_SDL_RenderDrawPoints(guest_cpu *cpu, uint64_t at)
{
  sdl_renderer *r = sdl_get(cpu->x[0], SDL_K_RENDERER, "SDL_RenderDrawPoints", at);
  const uint64_t points = cpu->x[1];
  const int32_t count = (int32_t)(uint32_t)cpu->x[2];
  if (!points)
    sdl_unsupported("SDL_RenderDrawPoints", "a null points array", at);
  for (int32_t i = 0; i < count; i++) {
    const sdl_point p = sdl_read_point(points + (uint64_t)i * 8, at);
    sdl_fill_rect(r, p.x, p.y, 1, 1, "SDL_RenderDrawPoints", at);
  }
  cpu->x[0] = 0;
}

/* The points of the line from a to b, always stepped from a to b; first and last say whether a and b themselves are
 * drawn (for a one-point line, both must be). x is the major axis when |dx| >= |dy|. */
static void sdl_line(sdl_renderer *r, sdl_point a, sdl_point b, int first, int last, const char *name, uint64_t at)
{
  if (a.x < -SDL_LINE_MAX || a.x > SDL_LINE_MAX || a.y < -SDL_LINE_MAX || a.y > SDL_LINE_MAX || b.x < -SDL_LINE_MAX ||
      b.x > SDL_LINE_MAX || b.y < -SDL_LINE_MAX || b.y > SDL_LINE_MAX)
    sdl_unsupported(name, "a line coordinate beyond 16384", at);
  const int32_t dx = b.x < a.x ? a.x - b.x : b.x - a.x, dy = b.y < a.y ? a.y - b.y : b.y - a.y;
  const int32_t stepx = b.x < a.x ? -1 : 1, stepy = b.y < a.y ? -1 : 1;
  const int xmajor = dx >= dy;
  const int32_t major = xmajor ? dx : dy, minor = xmajor ? dy : dx;
  int32_t d = 2 * minor - major, x = a.x, y = a.y;
  for (int32_t i = 0; i <= major; i++) {
    if ((i > 0 || first) && (i < major || last))
      sdl_fill_rect(r, x, y, 1, 1, name, at);
    const int both = d >= 0;
    if (xmajor || both)
      x += stepx;
    if (!xmajor || both)
      y += stepy;
    d += both ? 2 * (minor - major) : 2 * minor;
  }
}

/* int SDL_RenderDrawLine(SDL_Renderer *renderer, int x1, int y1, int x2, int y2): both ends included. Returns 0. */
void rt_sdl_SDL_RenderDrawLine(guest_cpu *cpu, uint64_t at)
{
  sdl_renderer *r = sdl_get(cpu->x[0], SDL_K_RENDERER, "SDL_RenderDrawLine", at);
  const sdl_point a = {(int32_t)(uint32_t)cpu->x[1], (int32_t)(uint32_t)cpu->x[2]};
  const sdl_point b = {(int32_t)(uint32_t)cpu->x[3], (int32_t)(uint32_t)cpu->x[4]};
  sdl_line(r, a, b, 1, 1, "SDL_RenderDrawLine", at);
  cpu->x[0] = 0;
}

/* int SDL_RenderDrawLines(SDL_Renderer *renderer, const SDL_Point *points, int count): the first point, then each
 * segment without its start, so a joint is drawn once; with 3 points or more, the last segment leaves out its end if
 * that equals the first point. A count below 2 draws nothing; a null points stops. Returns 0. */
void rt_sdl_SDL_RenderDrawLines(guest_cpu *cpu, uint64_t at)
{
  static const char name[] = "SDL_RenderDrawLines";
  sdl_renderer *r = sdl_get(cpu->x[0], SDL_K_RENDERER, name, at);
  const uint64_t points = cpu->x[1];
  const int32_t count = (int32_t)(uint32_t)cpu->x[2];
  if (!points)
    sdl_unsupported(name, "a null points array", at);
  cpu->x[0] = 0;
  if (count < 2)
    return;
  const sdl_point start = sdl_read_point(points, at);
  sdl_point a = start;
  sdl_line(r, start, start, 1, 1, name, at);
  for (int32_t i = 1; i < count; i++) {
    const sdl_point b = sdl_read_point(points + (uint64_t)i * 8, at);
    const int closes = count >= 3 && i == count - 1 && b.x == start.x && b.y == start.y;
    sdl_line(r, a, b, 0, !closes, name, at);
    a = b;
  }
}

/* The outline of a rect in the program's coordinates, each of its points once: the top row, the bottom row, and the
 * columns between them. A width or height of 0 or less draws nothing. */
static void sdl_outline(sdl_renderer *r, int64_t x, int64_t y, int64_t w, int64_t h, const char *name, uint64_t at)
{
  if (w <= 0 || h <= 0)
    return;
  sdl_fill_rect(r, x, y, w, 1, name, at);
  if (h > 1)
    sdl_fill_rect(r, x, y + h - 1, w, 1, name, at);
  sdl_fill_rect(r, x, y + 1, 1, h - 2, name, at);
  if (w > 1)
    sdl_fill_rect(r, x + w - 1, y + 1, 1, h - 2, name, at);
}

/* A viewport side of px pixels in the program's units: the nearest whole number when its edge falls exactly on the
 * viewport's end (a float scale such as 1280 / 1920 leaves the quotient a little off a whole number), otherwise rounded
 * down. */
static int64_t sdl_units(int64_t px, float scale, const char *name, uint64_t at)
{
  const double q = (double)px / (double)scale;
  const int64_t n = sdl_pixel(q + 0.5, name, at);
  return sdl_edge(n, scale, 0, name, at) == px ? n : sdl_pixel(q, name, at);
}

/* int SDL_RenderDrawRect(SDL_Renderer *renderer, const SDL_Rect *rect): the outline; NULL is the viewport's, measured
 * in the program's units (sdl_units). Returns 0. */
void rt_sdl_SDL_RenderDrawRect(guest_cpu *cpu, uint64_t at)
{
  static const char name[] = "SDL_RenderDrawRect";
  sdl_renderer *r = sdl_get(cpu->x[0], SDL_K_RENDERER, name, at);
  if (cpu->x[1]) {
    const sdl_rect g = sdl_read_rect(cpu->x[1], at);
    sdl_outline(r, g.x, g.y, g.w, g.h, name, at);
  } else if (r->view.vw > 0 && r->view.vh > 0) {
    sdl_outline(r, 0, 0, sdl_units(r->view.vw, r->view.sx, name, at), sdl_units(r->view.vh, r->view.sy, name, at),
                name, at);
  }
  cpu->x[0] = 0;
}

/* int SDL_RenderDrawRects(SDL_Renderer *renderer, const SDL_Rect *rects, int count): each outline in order. A count
 * below 1 draws nothing; a null rects stops. Returns 0. */
void rt_sdl_SDL_RenderDrawRects(guest_cpu *cpu, uint64_t at)
{
  sdl_renderer *r = sdl_get(cpu->x[0], SDL_K_RENDERER, "SDL_RenderDrawRects", at);
  const uint64_t rects = cpu->x[1];
  const int32_t count = (int32_t)(uint32_t)cpu->x[2];
  if (!rects)
    sdl_unsupported("SDL_RenderDrawRects", "a null rects array", at);
  for (int32_t i = 0; i < count; i++) {
    const sdl_rect g = sdl_read_rect(rects + (uint64_t)i * 16, at);
    sdl_outline(r, g.x, g.y, g.w, g.h, "SDL_RenderDrawRects", at);
  }
  cpu->x[0] = 0;
}

/* Writes one texel over a target pixel: the texture's colour and alpha mods, then its blend mode. An X format's alpha
 * is 255, whatever was stored. */
static void sdl_put_texel(uint8_t *o, const uint8_t *p, const sdl_texture *t)
{
  sdl_put(o, (unsigned)p[0] * t->cmod[0] / 255u, (unsigned)p[1] * t->cmod[1] / 255u,
          (unsigned)p[2] * t->cmod[2] / 255u, (unsigned)(p[3] | t->opaque) * t->mod / 255u, t->blend);
}

/* What SDL_RenderCopy and SDL_RenderCopyEx share: the texture, the source rect clipped to it (NULL: all of it) and
 * the destination's pixel box (NULL: the whole viewport), not clipped. Whether there is anything to draw. */
static int sdl_copy_args(const guest_cpu *cpu, const sdl_renderer *r, sdl_texture **t, sdl_rect *s, sdl_box *d,
                         const char *name, uint64_t at)
{
  *t = sdl_get(cpu->x[1], SDL_K_TEXTURE, name, at);
  if ((*t)->renderer != cpu->x[0])
    sdl_unsupported(name, "a texture of another renderer", at);
  if (r->target == cpu->x[1])
    sdl_unsupported(name, "copying the current target onto itself", at);
  const sdl_rect all = {0, 0, (*t)->w, (*t)->h};
  *s = cpu->x[2] ? sdl_read_rect(cpu->x[2], at) : all;
  const int any = sdl_rect_box(r, cpu->x[3], d, name, at);
  return sdl_clip(s, (*t)->w, (*t)->h) && any;
}

/* int SDL_RenderCopy(SDL_Renderer *renderer, SDL_Texture *texture, const SDL_Rect *srcrect,
 * const SDL_Rect *dstrect): srcrect (NULL: the whole texture) is clipped to the texture, the destination's pixel box
 * (NULL: the whole viewport) is left as it is, and the clipped source is stretched over it by nearest neighbour:
 * destination x samples src.x + (x - dst.x) * src.w / dst.w (in 64 bits), and the same for y. Then the destination
 * is clipped to the view. Each source channel is c * mod / 255; the texture's blend mode applies. Returns 0. */
void rt_sdl_SDL_RenderCopy(guest_cpu *cpu, uint64_t at)
{
  sdl_renderer *r = sdl_get(cpu->x[0], SDL_K_RENDERER, "SDL_RenderCopy", at);
  sdl_texture *t;
  sdl_rect s;
  sdl_box d;
  const int any = sdl_copy_args(cpu, r, &t, &s, &d, "SDL_RenderCopy", at);
  cpu->x[0] = 0;
  sdl_box c = d;
  if (!any || !sdl_view_clip(r, &c))
    return;
  const int64_t w = d.x1 - d.x0, h = d.y1 - d.y0;
  for (int64_t y = c.y0; y < c.y1; y++) {
    const int64_t sy = s.y + (y - d.y0) * s.h / h;
    const uint8_t *srow = t->rgba + (size_t)sy * (size_t)t->w * 4;
    uint8_t *o = sdl_at(r, c.x0, y);
    for (int64_t x = c.x0; x < c.x1; x++, o += 4) {
      const int64_t sx = s.x + (x - d.x0) * s.w / w;
      sdl_put_texel(o, srow + (size_t)sx * 4, t);
    }
  }
}

/* The sine and cosine of an angle in degrees, clockwise on the screen (y down), |angle| <= SDL_ANGLE_MAX. The runtime's
 * own, with + - * / only: libm's last bit differs between hosts. angle - 90 * k is exact, so multiples of 90 degrees
 * give exactly 0, 1 and -1; what is left is within 45 degrees, where the Taylor polynomials below are good to better
 * than 1e-13. */
static void sdl_rotation(double angle, double *sine, double *cosine)
{
  const int64_t k = (int64_t)sdl_whole(angle / 90.0 + 0.5);
  const double x = (angle - (double)(90 * k)) * (3.14159265358979323846 / 180.0), z = x * x;
  const double s = x * (1.0 + z * (-1.0 / 6.0 + z * (1.0 / 120.0 + z * (-1.0 / 5040.0 + z * (1.0 / 362880.0 +
                   z * (-1.0 / 39916800.0 + z * (1.0 / 6227020800.0)))))));
  const double c = 1.0 + z * (-1.0 / 2.0 + z * (1.0 / 24.0 + z * (-1.0 / 720.0 + z * (1.0 / 40320.0 +
                   z * (-1.0 / 3628800.0 + z * (1.0 / 479001600.0 + z * (-1.0 / 87178291200.0)))))));
  switch ((unsigned)((uint64_t)k & 3)) {
  case 0:
    *sine = s;
    *cosine = c;
    break;
  case 1:
    *sine = c;
    *cosine = -s;
    break;
  case 2:
    *sine = -s;
    *cosine = -c;
    break;
  default:
    *sine = -c;
    *cosine = s;
    break;
  }
}

/* Narrows [*lo, *hi) to the pixels whose offset from origin + centre can lie between the smallest and the largest of
 * the four corner offsets, with a pixel to spare for rounding. */
static void sdl_bound(const double corner[4], int64_t origin, double centre, int64_t *lo, int64_t *hi)
{
  double a = corner[0], b = corner[0];
  for (int i = 1; i < 4; i++) {
    a = corner[i] < a ? corner[i] : a;
    b = corner[i] > b ? corner[i] : b;
  }
  a = sdl_whole((double)origin + centre + a) - 1.0;
  b = sdl_whole((double)origin + centre + b) + 2.0;
  if (a > (double)*lo)
    *lo = a < (double)*hi ? (int64_t)a : *hi;
  if (b < (double)*hi)
    *hi = b > (double)*lo ? (int64_t)b : *lo;
}

/* int SDL_RenderCopyEx(SDL_Renderer *renderer, SDL_Texture *texture, const SDL_Rect *srcrect,
 * const SDL_Rect *dstrect, const double angle, const SDL_Point *center, const SDL_RendererFlip flip): x0 to x3, d0,
 * x4 and w5. The source and the destination's pixel box (w x h) are SDL_RenderCopy's; the copy is turned clockwise by
 * angle degrees around center (relative to dstrect, times the scale; NULL: the middle of the pixel box) in the
 * program's coordinates, so before the scale. Each target pixel's centre is turned back to (u, v) in the pixel box:
 * inside when 0 <= u < w and 0 <= v < h, it samples column floor(u) and row floor(v), counted from the far side when
 * flipped, by SDL_RenderCopy's formula. Returns 0. */
void rt_sdl_SDL_RenderCopyEx(guest_cpu *cpu, uint64_t at)
{
  static const char name[] = "SDL_RenderCopyEx";
  sdl_renderer *r = sdl_get(cpu->x[0], SDL_K_RENDERER, name, at);
  const uint64_t center = cpu->x[4];
  const uint32_t flip = (uint32_t)cpu->x[5];
  double angle;
  memcpy(&angle, &cpu->v[0][0], 8);
  if (flip > 3)
    sdl_unsupported(name, "a flip that is not 0 to 3", at);
  if (!(angle >= -SDL_ANGLE_MAX && angle <= SDL_ANGLE_MAX))
    sdl_unsupported(name, "an angle that is not finite or is beyond 1e12 degrees", at);
  sdl_texture *t;
  sdl_rect s;
  sdl_box d;
  const int any = sdl_copy_args(cpu, r, &t, &s, &d, name, at);
  cpu->x[0] = 0;
  sdl_box c = {0, 0, r->tw, r->th};
  if (!any || !sdl_view_clip(r, &c))
    return;

  const int64_t w = d.x1 - d.x0, h = d.y1 - d.y0;
  const double scx = (double)r->view.sx, scy = (double)r->view.sy;
  double cx = (double)w / 2.0, cy = (double)h / 2.0;
  if (center) {
    const sdl_point p = sdl_read_point(center, at);
    cx = (double)p.x * scx;
    cy = (double)p.y * scy;
    if (!(cx >= -(double)SDL_EDGE_MAX && cx <= (double)SDL_EDGE_MAX && cy >= -(double)SDL_EDGE_MAX &&
          cy <= (double)SDL_EDGE_MAX))
      sdl_unsupported(name, "a coordinate beyond 2^30 pixels", at);
  }
  double sine, cosine;
  sdl_rotation(angle, &sine, &cosine);
  const int even = r->view.sx == r->view.sy;
  const double xy = even ? 1.0 : scx / scy, yx = even ? 1.0 : scy / scx;

  /* The bounding box: the pixel box's corners, turned forward. */
  double bx[4], by[4];
  for (int i = 0; i < 4; i++) {
    const double a = (i & 1 ? (double)w : 0.0) - cx, b = (i & 2 ? (double)h : 0.0) - cy;
    bx[i] = cosine * a - sine * b * xy;
    by[i] = sine * a * yx + cosine * b;
  }
  sdl_bound(bx, d.x0, cx, &c.x0, &c.x1);
  sdl_bound(by, d.y0, cy, &c.y0, &c.y1);

  for (int64_t y = c.y0; y < c.y1; y++) {
    const double dy = (double)(y - d.y0) + 0.5 - cy;
    const double uy = sine * dy * xy, vy = cosine * dy;
    uint8_t *o = sdl_at(r, c.x0, y);
    for (int64_t x = c.x0; x < c.x1; x++, o += 4) {
      const double dx = (double)(x - d.x0) + 0.5 - cx;
      const double u = cx + cosine * dx + uy, v = cy - sine * dx * yx + vy;
      if (!(u >= 0.0 && u < (double)w && v >= 0.0 && v < (double)h))
        continue;
      int64_t col = (int64_t)u, row = (int64_t)v; /* not negative: the cast rounds down */
      if (flip & 1)
        col = w - 1 - col;
      if (flip & 2)
        row = h - 1 - row;
      const int64_t sx = s.x + col * s.w / w, sy = s.y + row * s.h / h;
      sdl_put_texel(o, t->rgba + ((size_t)sy * (size_t)t->w + (size_t)sx) * 4, t);
    }
  }
}

/* void SDL_RenderPresent(SDL_Renderer *renderer): the framebuffer hook (026) with the screen's bytes, R, G, B, A for
 * each pixel, stride 5120. The screen keeps its pixels. A target texture still set stops. The virtual clock moves on by
 * a frame. Then the sound is served (038). */
void rt_sdl_SDL_RenderPresent(guest_cpu *cpu, uint64_t at)
{
  sdl_renderer *r = sdl_get(cpu->x[0], SDL_K_RENDERER, "SDL_RenderPresent", at);
  if (r->target)
    sdl_unsupported("SDL_RenderPresent", "presenting while a texture is the render target", at);
  rt_nx_host_framebuffer(r->fb, SDL_STRIDE);
#ifndef RT_SDL_HOST_CLOCK
  sdl_clock += SDL_FRAME_NS;
#endif
  sdl_serve(cpu, at);
}

/* ---- Surfaces (036). SDL_Surface and SDL_PixelFormat are little-endian guest structs with libSDL2.a's layout. */

enum { /* SDL_Surface's offsets; userdata 40, list_blitmap 56 and map 80 stay 0 */
  SDL_S_FLAGS = 0, SDL_S_FORMAT = 8, SDL_S_W = 16, SDL_S_H = 20, SDL_S_PITCH = 24, SDL_S_PIXELS = 32,
  SDL_S_LOCKED = 48, SDL_S_CLIP = 64, SDL_S_REFCOUNT = 88
};
enum { /* SDL_PixelFormat's; palette 8 and next 48 stay 0 */
  SDL_F_FORMAT = 0, SDL_F_BITS = 16, SDL_F_BYTES = 17, SDL_F_MASKS = 20, SDL_F_LOSSES = 36, SDL_F_SHIFTS = 40,
  SDL_F_REFCOUNT = 44
};

/* The mask of the byte at an offset in a little-endian pixel. */
static uint32_t sdl_byte_mask(unsigned offset)
{
  return UINT32_C(0xff) << (8 * offset);
}

/* Counts the live surfaces of a format, in the runtime and in its guest block, which the first one makes. */
static void sdl_format_count(sdl_format *f, uint32_t add, const char *name, uint64_t at)
{
  if (!f->addr) {
    const uint64_t a = sdl_guest_alloc(SDL_FORMAT_SIZE, name, at);
    const uint8_t offset[4] = {f->r, f->g, f->b, 3};
    g_st32(a + SDL_F_FORMAT, f->format, at);
    g_st8(a + SDL_F_BITS, 32, at);
    g_st8(a + SDL_F_BYTES, 4, at);
    for (unsigned i = 0; i < 4; i++) {
      const int used = i < 3 || f->alpha;
      g_st32(a + SDL_F_MASKS + 4 * i, used ? sdl_byte_mask(offset[i]) : 0, at);
      g_st8(a + SDL_F_LOSSES + i, used ? 0 : 8, at);
      g_st8(a + SDL_F_SHIFTS + i, used ? 8u * offset[i] : 0, at);
    }
    f->addr = a;
  }
  f->live += add;
  g_st32(f->addr + SDL_F_REFCOUNT, f->live, at);
}

/* A new surface, zeroed, with SDL's defaults. */
static uint64_t sdl_new_surface(int32_t w, int32_t h, sdl_format *f, const char *name, uint64_t at)
{
  if (w < 0 || h < 0 || w > SDL_SURFACE_MAX || h > SDL_SURFACE_MAX) {
    char what[64];
    snprintf(what, sizeof what, "a surface of %ldx%ld", (long)w, (long)h);
    sdl_unsupported(name, what, at);
  }
  sdl_surface *s = sdl_host_alloc(sizeof *s, name, at);
  s->f = f;
  s->w = w;
  s->h = h;
  s->blend = f->alpha ? SDL_BLEND_BLEND : SDL_BLEND_NONE;
  s->mod = s->cmod[0] = s->cmod[1] = s->cmod[2] = 255;
  if (w && h)
    s->pixels = sdl_guest_alloc((uint64_t)w * (uint64_t)h * 4, name, at);
  sdl_format_count(f, 1, name, at);
  const uint64_t a = sdl_new_handle(SDL_K_SURFACE, s, name, at);
  g_st32(a + SDL_S_FLAGS, s->pixels ? SDL_SIMD_ALIGNED_ : 0, at);
  g_st64(a + SDL_S_FORMAT, f->addr, at);
  g_st32(a + SDL_S_W, (uint32_t)w, at);
  g_st32(a + SDL_S_H, (uint32_t)h, at);
  g_st32(a + SDL_S_PITCH, (uint32_t)w * 4, at);
  g_st64(a + SDL_S_PIXELS, s->pixels, at);
  g_st32(a + SDL_S_CLIP + 8, (uint32_t)w, at); /* clip_rect's x and y are 0 */
  g_st32(a + SDL_S_CLIP + 12, (uint32_t)h, at);
  g_st32(a + SDL_S_REFCOUNT, 1, at);
  return a;
}

/* The live surface behind a guest pointer. The program may write the struct, but the fields read here must be as they
 * were made: the runtime trusts its own record of them. */
static sdl_surface *sdl_get_surface(uint64_t a, const char *name, uint64_t at)
{
  sdl_surface *s = sdl_get(a, SDL_K_SURFACE, name, at);
  const sdl_rect c = sdl_read_rect(a + SDL_S_CLIP, at);
  if (g_ld64(a + SDL_S_FORMAT, at) != s->f->addr || (uint32_t)g_ld32(a + SDL_S_W, at) != (uint32_t)s->w ||
      (uint32_t)g_ld32(a + SDL_S_H, at) != (uint32_t)s->h ||
      (uint32_t)g_ld32(a + SDL_S_PITCH, at) != (uint32_t)s->w * 4 ||
      g_ld64(a + SDL_S_PIXELS, at) != s->pixels || c.x != 0 || c.y != 0 || c.w != s->w || c.h != s->h)
    sdl_unsupported(name, "a surface whose format, w, h, pitch, pixels or clip_rect the program changed", at);
  return s;
}

/* The host address of a surface's pixel (x, y), with the rest of its row's w pixels in guest memory. */
static uint8_t *sdl_row(const sdl_surface *s, int64_t x, int64_t y, int64_t w, uint64_t at)
{
  return c_ptr(s->pixels + ((uint64_t)y * (uint64_t)s->w + (uint64_t)x) * 4, (uint64_t)w * 4, at);
}

/* A guest pixel's value, from its little-endian bytes. */
static uint32_t sdl_pixel_value(const uint8_t *p)
{
  return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* SDL_Surface *SDL_CreateRGBSurface(Uint32 flags, int width, int height, int depth, Uint32 Rmask, Uint32 Gmask,
 * Uint32 Bmask, Uint32 Amask): depth 32, and one of the four formats' masks; R, G and B all 0 is XRGB8888, whatever A
 * is. The flags are ignored. */
void rt_sdl_SDL_CreateRGBSurface(guest_cpu *cpu, uint64_t at)
{
  static const char name[] = "SDL_CreateRGBSurface";
  const int32_t depth = (int32_t)(uint32_t)cpu->x[3];
  const uint32_t r = (uint32_t)cpu->x[4], g = (uint32_t)cpu->x[5], b = (uint32_t)cpu->x[6], a = (uint32_t)cpu->x[7];
  char what[80];
  if (depth != 32) {
    snprintf(what, sizeof what, "a surface depth of %ld (32 only)", (long)depth);
    sdl_unsupported(name, what, at);
  }
  sdl_format *f = !r && !g && !b ? sdl_format_of(SDL_FORMAT_XRGB8888) : NULL;
  for (size_t i = 0; !f && i < SDL_NFORMATS; i++) {
    sdl_format *o = &sdl_formats[i];
    if (r == sdl_byte_mask(o->r) && g == sdl_byte_mask(o->g) && b == sdl_byte_mask(o->b) &&
        a == (o->alpha ? sdl_byte_mask(3) : 0))
      f = o;
  }
  if (!f) {
    snprintf(what, sizeof what, "the masks 0x%08x, 0x%08x, 0x%08x, 0x%08x", (unsigned)r, (unsigned)g, (unsigned)b,
             (unsigned)a);
    sdl_unsupported(name, what, at);
  }
  cpu->x[0] = sdl_new_surface((int32_t)(uint32_t)cpu->x[1], (int32_t)(uint32_t)cpu->x[2], f, name, at);
}

/* SDL_Surface *SDL_CreateRGBSurfaceWithFormat(Uint32 flags, int width, int height, int depth, Uint32 format): one of
 * the four formats. The flags and the depth are ignored. */
void rt_sdl_SDL_CreateRGBSurfaceWithFormat(guest_cpu *cpu, uint64_t at)
{
  static const char name[] = "SDL_CreateRGBSurfaceWithFormat";
  sdl_format *f = sdl_format_of((uint32_t)cpu->x[4]);
  if (!f)
    sdl_bad_format(name, (uint32_t)cpu->x[4], at);
  cpu->x[0] = sdl_new_surface((int32_t)(uint32_t)cpu->x[1], (int32_t)(uint32_t)cpu->x[2], f, name, at);
}

/* void SDL_FreeSurface(SDL_Surface *surface): takes 1 off the guest's refcount, and frees the surface, locked or not,
 * when that leaves 0 or less. Nothing for NULL. */
void rt_sdl_SDL_FreeSurface(guest_cpu *cpu, uint64_t at)
{
  static const char name[] = "SDL_FreeSurface";
  const uint64_t a = cpu->x[0];
  if (!a)
    return;
  sdl_surface *s = sdl_get_surface(a, name, at);
  const uint32_t count = (uint32_t)g_ld32(a + SDL_S_REFCOUNT, at) - 1u;
  g_st32(a + SDL_S_REFCOUNT, count, at);
  if ((int32_t)count > 0)
    return;
  if (s->pixels)
    c_release_owned(s->pixels, at);
  sdl_format_count(s->f, UINT32_MAX, name, at); /* - 1 */
  free(s);
  sdl_retire(sdl_find(a));
}

/* int SDL_LockSurface(SDL_Surface *surface): counts in the guest's locked. Returns 0. */
void rt_sdl_SDL_LockSurface(guest_cpu *cpu, uint64_t at)
{
  const uint64_t locked = cpu->x[0] + SDL_S_LOCKED;
  sdl_get_surface(cpu->x[0], "SDL_LockSurface", at);
  g_st32(locked, (uint32_t)g_ld32(locked, at) + 1u, at);
  cpu->x[0] = 0;
}

/* void SDL_UnlockSurface(SDL_Surface *surface): nothing when it is not locked. */
void rt_sdl_SDL_UnlockSurface(guest_cpu *cpu, uint64_t at)
{
  const uint64_t locked = cpu->x[0] + SDL_S_LOCKED;
  sdl_get_surface(cpu->x[0], "SDL_UnlockSurface", at);
  const uint32_t n = (uint32_t)g_ld32(locked, at);
  if (n)
    g_st32(locked, n - 1u, at);
}

/* The pixel value of a colour in the guest SDL_PixelFormat at fmt, which must be one of the runtime's; an X byte
 * is 0. */
static uint32_t sdl_map(uint64_t fmt, uint8_t r, uint8_t g, uint8_t b, uint8_t a, const char *name, uint64_t at)
{
  for (size_t i = 0; fmt && i < SDL_NFORMATS; i++) {
    const sdl_format *f = &sdl_formats[i];
    if (f->addr == fmt)
      return (uint32_t)r << (8 * f->r) | (uint32_t)g << (8 * f->g) | (uint32_t)b << (8 * f->b) |
             (f->alpha ? (uint32_t)a << 24 : 0);
  }
  sdl_unsupported(name, "a pixel format that is not a surface's", at);
}

/* Uint32 SDL_MapRGB(const SDL_PixelFormat *format, Uint8 r, Uint8 g, Uint8 b): alpha 255. */
void rt_sdl_SDL_MapRGB(guest_cpu *cpu, uint64_t at)
{
  cpu->x[0] = sdl_map(cpu->x[0], (uint8_t)cpu->x[1], (uint8_t)cpu->x[2], (uint8_t)cpu->x[3], 255, "SDL_MapRGB", at);
}

/* Uint32 SDL_MapRGBA(const SDL_PixelFormat *format, Uint8 r, Uint8 g, Uint8 b, Uint8 a) */
void rt_sdl_SDL_MapRGBA(guest_cpu *cpu, uint64_t at)
{
  cpu->x[0] = sdl_map(cpu->x[0], (uint8_t)cpu->x[1], (uint8_t)cpu->x[2], (uint8_t)cpu->x[3], (uint8_t)cpu->x[4],
                      "SDL_MapRGBA", at);
}

/* int SDL_FillRect(SDL_Surface *dst, const SDL_Rect *rect, Uint32 color): the clipped rect (NULL: the whole surface)
 * gets color as it is, the X byte included. A locked surface is accepted. Returns 0. */
void rt_sdl_SDL_FillRect(guest_cpu *cpu, uint64_t at)
{
  const sdl_surface *s = sdl_get_surface(cpu->x[0], "SDL_FillRect", at);
  const uint32_t color = (uint32_t)cpu->x[2];
  const uint8_t bytes[4] = {(uint8_t)color, (uint8_t)(color >> 8), (uint8_t)(color >> 16), (uint8_t)(color >> 24)};
  sdl_rect c = {0, 0, s->w, s->h};
  if (cpu->x[1])
    c = sdl_read_rect(cpu->x[1], at);
  cpu->x[0] = 0;
  if (!sdl_clip(&c, s->w, s->h))
    return;
  for (int32_t y = 0; y < c.h; y++) {
    uint8_t *d = sdl_row(s, c.x, c.y + y, c.w, at);
    for (int32_t x = 0; x < c.w; x++, d += 4)
      memcpy(d, bytes, 4);
  }
}

/* int SDL_SetColorKey(SDL_Surface *surface, int flag, Uint32 key): flag 0 turns the key off, any other on.
 * Returns 0. */
void rt_sdl_SDL_SetColorKey(guest_cpu *cpu, uint64_t at)
{
  sdl_surface *s = sdl_get_surface(cpu->x[0], "SDL_SetColorKey", at);
  s->keyed = (uint32_t)cpu->x[1] != 0;
  s->key = (uint32_t)cpu->x[2];
  cpu->x[0] = 0;
}

/* int SDL_SetSurfaceBlendMode(SDL_Surface *surface, SDL_BlendMode blendMode): NONE or BLEND; returns 0. */
void rt_sdl_SDL_SetSurfaceBlendMode(guest_cpu *cpu, uint64_t at)
{
  sdl_surface *s = sdl_get_surface(cpu->x[0], "SDL_SetSurfaceBlendMode", at);
  s->blend = sdl_blend_mode(cpu->x[1], "SDL_SetSurfaceBlendMode", at);
  cpu->x[0] = 0;
}

/* int SDL_SetSurfaceAlphaMod(SDL_Surface *surface, Uint8 alpha): returns 0. */
void rt_sdl_SDL_SetSurfaceAlphaMod(guest_cpu *cpu, uint64_t at)
{
  sdl_surface *s = sdl_get_surface(cpu->x[0], "SDL_SetSurfaceAlphaMod", at);
  s->mod = (uint8_t)cpu->x[1];
  cpu->x[0] = 0;
}

/* int SDL_SetSurfaceColorMod(SDL_Surface *surface, Uint8 r, Uint8 g, Uint8 b): returns 0. */
void rt_sdl_SDL_SetSurfaceColorMod(guest_cpu *cpu, uint64_t at)
{
  sdl_surface *s = sdl_get_surface(cpu->x[0], "SDL_SetSurfaceColorMod", at);
  s->cmod[0] = (uint8_t)cpu->x[1];
  s->cmod[1] = (uint8_t)cpu->x[2];
  s->cmod[2] = (uint8_t)cpu->x[3];
  cpu->x[0] = 0;
}

/* One row of a blit: n pixels of surface s's format, from p, over n of format df at d. A pixel that matches the key (by
 * R, G and B in a format with alpha, by all 32 bits in an X format) is skipped; the others are multiplied by the mods
 * and written with the source's blend mode. An X byte reads as 255 and is written as 0. */
static void sdl_blit_row(const sdl_surface *s, const uint8_t *p, const sdl_format *df, uint8_t *d, int64_t n)
{
  const sdl_format *sf = s->f;
  const uint32_t compared = sf->alpha ? 0x00ffffffu : 0xffffffffu;
  const unsigned sx = sf->alpha ? 0 : 255, dx = df->alpha ? 0 : 255;
  for (int64_t i = 0; i < n; i++, p += 4, d += 4) {
    if (s->keyed && !((sdl_pixel_value(p) ^ s->key) & compared))
      continue;
    uint8_t o[4] = {d[df->r], d[df->g], d[df->b], (uint8_t)(d[3] | dx)};
    sdl_put(o, (unsigned)p[sf->r] * s->cmod[0] / 255u, (unsigned)p[sf->g] * s->cmod[1] / 255u,
            (unsigned)p[sf->b] * s->cmod[2] / 255u, (p[3] | sx) * s->mod / 255u, s->blend);
    d[df->r] = o[0];
    d[df->g] = o[1];
    d[df->b] = o[2];
    d[3] = df->alpha ? o[3] : 0;
  }
}

/* One axis of SDL_UpperBlit's clipping, in SDL 2.28.5's order: the source against its surface, which moves the
 * destination, then the destination against its own. */
static void sdl_blit_axis(int64_t *s, int64_t *d, int64_t *size, int32_t src_size, int32_t dst_size)
{
  if (*s < 0) {
    *size += *s;
    *d -= *s;
    *s = 0;
  }
  if (*size > src_size - *s)
    *size = src_size - *s;
  if (*d < 0) {
    *size += *d;
    *s -= *d;
    *d = 0;
  }
  if (*size > dst_size - *d)
    *size = dst_size - *d;
}

/* int SDL_UpperBlit(SDL_Surface *src, const SDL_Rect *srcrect, SDL_Surface *dst, SDL_Rect *dstrect): what the
 * SDL_BlitSurface macro names. dstrect gets the clipped position and size, 0 by 0 when nothing is left. A locked
 * surface stops. A surface may be blitted to itself: the source is copied first. Returns 0. */
void rt_sdl_SDL_UpperBlit(guest_cpu *cpu, uint64_t at)
{
  static const char name[] = "SDL_UpperBlit";
  const uint64_t srcrect = cpu->x[1], dstrect = cpu->x[3];
  const sdl_surface *s = sdl_get_surface(cpu->x[0], name, at), *d = sdl_get_surface(cpu->x[2], name, at);
  if (g_ld32(cpu->x[0] + SDL_S_LOCKED, at) || g_ld32(cpu->x[2] + SDL_S_LOCKED, at))
    sdl_unsupported(name, "a blit from or to a locked surface", at);
  sdl_rect from = {0, 0, s->w, s->h}, to = {0, 0, 0, 0};
  if (srcrect)
    from = sdl_read_rect(srcrect, at);
  if (dstrect)
    to = sdl_read_rect(dstrect, at);
  int64_t sx = from.x, sy = from.y, w = from.w, h = from.h, dx = to.x, dy = to.y;
  sdl_blit_axis(&sx, &dx, &w, s->w, d->w);
  sdl_blit_axis(&sy, &dy, &h, s->h, d->h);
  const int any = w > 0 && h > 0;
  if (dstrect) { /* after srcrect was read: one rect may be both */
    g_st32(dstrect, (uint32_t)dx, at);
    g_st32(dstrect + 4, (uint32_t)dy, at);
    g_st32(dstrect + 8, any ? (uint32_t)w : 0, at);
    g_st32(dstrect + 12, any ? (uint32_t)h : 0, at);
  }
  cpu->x[0] = 0;
  if (!any)
    return;
  const size_t row = (size_t)w * 4;
  uint8_t *copy = NULL;
  if (s == d) {
    copy = sdl_host_alloc(row * (size_t)h, name, at);
    for (int64_t y = 0; y < h; y++)
      memcpy(copy + (size_t)y * row, sdl_row(s, sx, sy + y, w, at), row);
  }
  for (int64_t y = 0; y < h; y++)
    sdl_blit_row(s, copy ? copy + (size_t)y * row : sdl_row(s, sx, sy + y, w, at), d->f, sdl_row(d, dx, dy + y, w, at),
                 w);
  free(copy);
}

/* SDL_Texture *SDL_CreateTextureFromSurface(SDL_Renderer *renderer, SDL_Surface *surface): a static texture with the
 * surface's pixels, mods, blend mode and format. With a colour key, an X format becomes the one with alpha, the pixels
 * whose R, G and B are the key's get alpha 0, and the blend mode is BLEND. */
void rt_sdl_SDL_CreateTextureFromSurface(guest_cpu *cpu, uint64_t at)
{
  static const char name[] = "SDL_CreateTextureFromSurface";
  const uint64_t rh = cpu->x[0];
  sdl_get(rh, SDL_K_RENDERER, name, at);
  const sdl_surface *s = sdl_get_surface(cpu->x[1], name, at);
  uint32_t format = s->f->format;
  if (s->keyed && !s->f->alpha)
    format = format == SDL_FORMAT_XRGB8888 ? SDL_FORMAT_ARGB8888 : SDL_FORMAT_ABGR8888;
  const uint64_t th = sdl_new_texture(rh, format, SDL_ACCESS_STATIC, s->w, s->h, name, at);
  sdl_texture *t = sdl_get(th, SDL_K_TEXTURE, name, at);
  t->mod = s->mod;
  memcpy(t->cmod, s->cmod, sizeof t->cmod);
  t->blend = s->keyed ? SDL_BLEND_BLEND : s->blend;
  const sdl_rect all = {0, 0, s->w, s->h};
  sdl_convert(t, all, s->pixels, (uint64_t)s->w * 4, at);
  if (s->keyed) {
    const uint8_t r = (uint8_t)(s->key >> (8 * s->f->r)), g = (uint8_t)(s->key >> (8 * s->f->g)),
                  b = (uint8_t)(s->key >> (8 * s->f->b));
    uint8_t *p = t->rgba;
    for (size_t n = (size_t)s->w * (size_t)s->h; n; n--, p += 4) {
      if (p[0] == r && p[1] == g && p[2] == b)
        p[3] = 0;
      else if (!s->f->alpha)
        p[3] = 255;
    }
  }
  cpu->x[0] = th;
}
