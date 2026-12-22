/* sdl.c: SDL2 by symbol, video and render (tickets 034 and 035; docs/translator.md, "SDL2 video and render (034)" and
 * "SDL2 render part 2 (035)").
 * Included at the end of runtime.c, after nx.c, so it shares their includes and static helpers (c_alloc, c_ptr,
 * c_release, rt_fatal) and the framebuffer hook; it has no includes of its own.
 *
 * SDL2's own code is never translated. A libnx program translated with --nx-map that calls a function on the SDL
 * list (recomp.py --sdl-list) calls rt_sdl_<name> here, with its arguments and result as AAPCS64 passes them. The
 * wrappers draw with a small software renderer of this project's own (decision D24) into one 1280x720 RGBA buffer
 * in host memory (or, 035, into a target texture). SDL_RenderPresent hands that buffer to 026's framebuffer hook,
 * rt_nx_host_framebuffer, in the same byte order as framebufferEnd (R, G, B, A for each pixel). The rules are written
 * in docs/translator.md; the pixels are the same on every host.
 *
 * Arguments: the caller leaves the bits above a parameter's C type undefined, so each one is masked to its type:
 * Uint8 is (uint8_t)x[n], int and enums (int32_t)(uint32_t)x[n], Uint32 (uint32_t)x[n]; pointers are the whole
 * register. A double is all of v[n][0], a float its low 32 bits. Guest structs (SDL_Rect: 4 ints, SDL_Point: 2) are
 * read field by field with g_ld32, little-endian, as int32_t.
 *
 * Handles: SDL_Window, SDL_Renderer and SDL_Texture pointers are guest addresses of small zeroed guest heap blocks
 * (the guest never reads them: the types are opaque). The host state for each sits in a table keyed by that address.
 * The blocks are never freed and a destroyed handle stays in the table, marked destroyed, so a later handle never
 * reuses its address. A wrong or destroyed handle, and any unsupported argument, stops the program (exit 3) with
 * "recomp: SDL_<name>: ...": never a silent wrong picture. Real SDL returns an error code there instead; this is a
 * documented deviation. */

#define SDL_W 1280
#define SDL_H 720
#define SDL_STRIDE (SDL_W * 4)
#define SDL_INIT_VIDEO_ 0x00000020u
#define SDL_INIT_EVENTS_ 0x00004000u
#define SDL_RENDERER_FLAGS_ 0xfu /* SOFTWARE | ACCELERATED | PRESENTVSYNC | TARGETTEXTURE */
#define SDL_FORMAT_ARGB8888 0x16362004u
#define SDL_FORMAT_ABGR8888 0x16762004u
#define SDL_ACCESS_STATIC 0
#define SDL_ACCESS_STREAMING 1
#define SDL_ACCESS_TARGET 2
#define SDL_BLEND_NONE 0
#define SDL_BLEND_BLEND 1
#define SDL_TEXTURE_MAX 4096 /* the largest texture side accepted */
#define SDL_HANDLE_SIZE 16   /* the guest block behind a handle */
#define SDL_EDGE_MAX (INT64_C(1) << 30) /* the furthest pixel edge accepted */
#define SDL_LINE_MAX 16384   /* the furthest line coordinate accepted */
#define SDL_ANGLE_MAX 1e12   /* the largest angle accepted, in degrees */

enum { SDL_K_WINDOW = 1, SDL_K_RENDERER, SDL_K_TEXTURE };
static const char *const sdl_kind_names[] = {"", "window", "renderer", "texture"};

typedef struct {
  uint64_t addr; /* the guest handle */
  int kind;
  int dead;      /* destroyed: the address stays taken */
  void *obj;     /* the host state; NULL once destroyed */
} sdl_handle;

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
  uint8_t *rgba;            /* host copy: w x h, R, G, B, A */
  uint64_t buf;             /* streaming: the guest buffer LockTexture hands out (w * h * 4 bytes), else 0 */
  int locked, lx, ly, lw, lh; /* the locked rect */
} sdl_texture;

static sdl_handle *sdl_handles;
static size_t sdl_nhandles, sdl_caphandles;
static int sdl_inited;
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

/* A zeroed guest heap block of n bytes, never freed by the handle code. */
static uint64_t sdl_guest_alloc(uint64_t n, const char *name, uint64_t at)
{
  uint64_t a = c_alloc(n, at);
  if (!a) {
    fprintf(stderr, "recomp: %s: out of guest heap (call at 0x%llx)\n", name, (unsigned long long)at);
    rt_fatal();
  }
  memset(c_ptr(a, n, at), 0, (size_t)n);
  return a;
}

/* A new handle of a kind for obj. */
static uint64_t sdl_new_handle(int kind, void *obj, const char *name, uint64_t at)
{
  if (sdl_nhandles == sdl_caphandles) {
    size_t cap = sdl_caphandles ? sdl_caphandles * 2 : 16;
    sdl_handle *h = realloc(sdl_handles, cap * sizeof *h);
    if (!h) {
      fprintf(stderr, "recomp: %s: out of host memory (call at 0x%llx)\n", name, (unsigned long long)at);
      rt_fatal();
    }
    sdl_handles = h;
    sdl_caphandles = cap;
  }
  const uint64_t addr = sdl_guest_alloc(SDL_HANDLE_SIZE, name, at);
  sdl_handles[sdl_nhandles].addr = addr;
  sdl_handles[sdl_nhandles].kind = kind;
  sdl_handles[sdl_nhandles].dead = 0;
  sdl_handles[sdl_nhandles].obj = obj;
  sdl_nhandles++;
  return addr;
}

static sdl_handle *sdl_find(uint64_t addr)
{
  for (size_t i = 0; i < sdl_nhandles; i++)
    if (sdl_handles[i].addr == addr)
      return &sdl_handles[i];
  return NULL;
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

/* ---- Destruction: the handle stays, marked destroyed */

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
  if (t->buf) {
    unsigned cls = c_block(t->buf);
    if (!cls) { /* the guest freed the texture's buffer (a NULL-rect lock hands it out) */
      fprintf(stderr, "recomp: SDL_DestroyTexture: the texture's buffer 0x%llx was freed by the guest (at 0x%llx)\n",
              (unsigned long long)t->buf, (unsigned long long)at);
      rt_fatal();
    }
    c_release(t->buf, cls, at);
  }
  free(t);
  h->obj = NULL;
  h->dead = 1;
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
  h->obj = NULL;
  h->dead = 1;
}

static void sdl_kill_window(sdl_handle *h, uint64_t at)
{
  sdl_window *w = h->obj;
  if (w->renderer) { /* SDL destroys a window's renderer with it */
    sdl_handle *r = sdl_find(w->renderer);
    if (r && !r->dead)
      sdl_kill_renderer(r, at);
  }
  free(h->obj);
  h->obj = NULL;
  h->dead = 1;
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

/* Converts rows of guest pixels (pitch bytes apart, from src) into the texture's host copy at (x0, y0): ABGR8888 is
 * R, G, B, A in memory on the little-endian guest; ARGB8888 is B, G, R, A. */
static void sdl_convert(sdl_texture *t, sdl_rect c, uint64_t src, uint64_t pitch, uint64_t at)
{
  for (int32_t row = 0; row < c.h; row++) {
    const unsigned char *p = c_ptr(src + (uint64_t)row * pitch, (uint64_t)c.w * 4, at);
    uint8_t *d = t->rgba + ((size_t)(c.y + row) * (size_t)t->w + (size_t)c.x) * 4;
    if (t->format == SDL_FORMAT_ABGR8888) {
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

/* ---- Init and quit */

/* int SDL_Init(Uint32 flags): only SDL_INIT_VIDEO (and SDL_INIT_EVENTS, which it implies); returns 0. */
void rt_sdl_SDL_Init(guest_cpu *cpu, uint64_t at)
{
  const uint32_t flags = (uint32_t)cpu->x[0];
  if (flags & ~(SDL_INIT_VIDEO_ | SDL_INIT_EVENTS_)) {
    char what[64];
    snprintf(what, sizeof what, "subsystem flags 0x%x", (unsigned)flags);
    sdl_unsupported("SDL_Init", what, at);
  }
  if (flags & SDL_INIT_VIDEO_)
    sdl_inited = 1;
  cpu->x[0] = 0;
}

/* void SDL_Quit(void): destroys every live window (with its renderer and textures) and texture. */
void rt_sdl_SDL_Quit(guest_cpu *cpu, uint64_t at)
{
  (void)cpu;
  for (size_t i = 0; i < sdl_nhandles; i++)
    if (!sdl_handles[i].dead && sdl_handles[i].kind == SDL_K_WINDOW)
      sdl_kill_window(&sdl_handles[i], at);
  for (size_t i = 0; i < sdl_nhandles; i++)
    if (!sdl_handles[i].dead)
      (sdl_handles[i].kind == SDL_K_TEXTURE ? sdl_kill_texture : sdl_kill_renderer)(&sdl_handles[i], at);
  sdl_inited = 0;
}

/* const char *SDL_GetError(void): an empty guest string (no supported call fails: the failures stop). */
void rt_sdl_SDL_GetError(guest_cpu *cpu, uint64_t at)
{
  if (!sdl_error_str)
    sdl_error_str = sdl_guest_alloc(16, "SDL_GetError", at);
  cpu->x[0] = sdl_error_str;
}

/* ---- Windows */

/* SDL_Window *SDL_CreateWindow(const char *title, int x, int y, int w, int h, Uint32 flags): one window, 1280x720,
 * after SDL_Init(SDL_INIT_VIDEO). The title, position and flags are ignored. */
void rt_sdl_SDL_CreateWindow(guest_cpu *cpu, uint64_t at)
{
  const int32_t w = (int32_t)(uint32_t)cpu->x[3], h = (int32_t)(uint32_t)cpu->x[4];
  if (!sdl_inited)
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

/* SDL_Texture *SDL_CreateTexture(SDL_Renderer *renderer, Uint32 format, int access, int w, int h): ABGR8888 or
 * ARGB8888, STATIC, STREAMING or TARGET, sides 1 to 4096. Blend mode NONE, all mods 255 (as libSDL2.a's
 * SDL_CreateTexture leaves them), pixels all zero. A streaming texture also gets its zeroed guest buffer, which
 * SDL_LockTexture hands out (SDL_UpdateTexture does not write it, as the Switch's GLES2 backend does not). */
void rt_sdl_SDL_CreateTexture(guest_cpu *cpu, uint64_t at)
{
  const uint64_t rh = cpu->x[0];
  sdl_get(rh, SDL_K_RENDERER, "SDL_CreateTexture", at);
  const uint32_t format = (uint32_t)cpu->x[1];
  const int32_t access = (int32_t)(uint32_t)cpu->x[2];
  const int32_t w = (int32_t)(uint32_t)cpu->x[3], h = (int32_t)(uint32_t)cpu->x[4];
  char what[80];
  if (format != SDL_FORMAT_ABGR8888 && format != SDL_FORMAT_ARGB8888) {
    snprintf(what, sizeof what, "pixel format 0x%08x", (unsigned)format);
    sdl_unsupported("SDL_CreateTexture", what, at);
  }
  if (access != SDL_ACCESS_STATIC && access != SDL_ACCESS_STREAMING && access != SDL_ACCESS_TARGET) {
    snprintf(what, sizeof what, "texture access %ld", (long)access);
    sdl_unsupported("SDL_CreateTexture", what, at);
  }
  if (w < 1 || h < 1 || w > SDL_TEXTURE_MAX || h > SDL_TEXTURE_MAX) {
    snprintf(what, sizeof what, "a texture of %ldx%ld", (long)w, (long)h);
    sdl_unsupported("SDL_CreateTexture", what, at);
  }
  sdl_texture *t = sdl_host_alloc(sizeof *t, "SDL_CreateTexture", at);
  t->renderer = rh;
  t->format = format;
  t->access = access;
  t->w = w;
  t->h = h;
  t->blend = SDL_BLEND_NONE;
  t->mod = 255;
  t->cmod[0] = t->cmod[1] = t->cmod[2] = 255;
  t->rgba = sdl_host_alloc((size_t)w * (size_t)h * 4, "SDL_CreateTexture", at);
  if (access == SDL_ACCESS_STREAMING)
    t->buf = sdl_guest_alloc((uint64_t)w * (uint64_t)h * 4, "SDL_CreateTexture", at);
  cpu->x[0] = sdl_new_handle(SDL_K_TEXTURE, t, "SDL_CreateTexture", at);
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

/* Writes one texel over a target pixel: the texture's colour and alpha mods, then its blend mode. */
static void sdl_put_texel(uint8_t *o, const uint8_t *p, const sdl_texture *t)
{
  sdl_put(o, (unsigned)p[0] * t->cmod[0] / 255u, (unsigned)p[1] * t->cmod[1] / 255u,
          (unsigned)p[2] * t->cmod[2] / 255u, (unsigned)p[3] * t->mod / 255u, t->blend);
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
 * each pixel, stride 5120. The screen keeps its pixels. A target texture still set stops. */
void rt_sdl_SDL_RenderPresent(guest_cpu *cpu, uint64_t at)
{
  sdl_renderer *r = sdl_get(cpu->x[0], SDL_K_RENDERER, "SDL_RenderPresent", at);
  if (r->target)
    sdl_unsupported("SDL_RenderPresent", "presenting while a texture is the render target", at);
  rt_nx_host_framebuffer(r->fb, SDL_STRIDE);
}
