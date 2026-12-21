/* sdl.c: SDL2 by symbol, video and render part 1 (ticket 034; docs/translator.md, "SDL2 video and render (034)").
 * Included at the end of runtime.c, after nx.c, so it shares their includes and static helpers (c_alloc, c_ptr,
 * c_release, rt_fatal) and the framebuffer hook; it has no includes of its own.
 *
 * SDL2's own code is never translated. A libnx program translated with --nx-map that calls a function on the SDL
 * list (recomp.py --sdl-list) calls rt_sdl_<name> here, with its arguments and result as AAPCS64 passes them. The
 * wrappers draw with a small software renderer of this project's own (decision D24) into one 1280x720 RGBA buffer
 * in host memory, which SDL_RenderPresent hands to 026's framebuffer hook, rt_nx_host_framebuffer, in the same byte
 * order as framebufferEnd (R, G, B, A for each pixel). Its rules are written in docs/translator.md; the pixels are
 * the same on every host.
 *
 * Arguments: the caller leaves the bits above a parameter's C type undefined, so each one is masked to its type:
 * Uint8 is (uint8_t)x[n], int and enums (int32_t)(uint32_t)x[n], Uint32 (uint32_t)x[n]; pointers are the whole
 * register. Guest structs (SDL_Rect: 4 ints) are read field by field with g_ld32, little-endian, as int32_t.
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
#define SDL_RENDERER_FLAGS_ 0x7u /* SOFTWARE | ACCELERATED | PRESENTVSYNC (TARGETTEXTURE, 8, is not supported) */
#define SDL_FORMAT_ARGB8888 0x16362004u
#define SDL_FORMAT_ABGR8888 0x16762004u
#define SDL_ACCESS_STATIC 0
#define SDL_ACCESS_STREAMING 1
#define SDL_BLEND_NONE 0
#define SDL_BLEND_BLEND 1
#define SDL_TEXTURE_MAX 4096 /* the largest texture side accepted */
#define SDL_HANDLE_SIZE 16   /* the guest block behind a handle */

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

typedef struct {
  uint64_t window;
  uint8_t color[4]; /* the draw colour, R, G, B, A */
  int blend;        /* the draw blend mode */
  uint8_t *fb;      /* SDL_W x SDL_H, R, G, B, A in memory order */
} sdl_renderer;

typedef struct {
  uint64_t renderer;
  uint32_t format;
  int access, w, h;
  int blend;
  uint8_t mod;              /* the alpha mod */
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

static void sdl_kill_texture(sdl_handle *h, uint64_t at)
{
  sdl_texture *t = h->obj;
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

/* Fills a rect of the target (already clipped) with the draw colour and a blend mode. */
static void sdl_fill(sdl_renderer *r, sdl_rect c, int blend)
{
  for (int32_t y = c.y; y < c.y + c.h; y++) {
    uint8_t *d = r->fb + (size_t)y * SDL_STRIDE + (size_t)c.x * 4;
    for (int32_t x = 0; x < c.w; x++, d += 4)
      sdl_put(d, r->color[0], r->color[1], r->color[2], r->color[3], blend);
  }
}

/* A rect of the target from a guest SDL_Rect: zero or negative width or height draws nothing (this project's rule);
 * then clipped to the screen. Whether anything is left. */
static int sdl_target_rect(uint64_t addr, sdl_rect *c, uint64_t at)
{
  *c = sdl_read_rect(addr, at);
  return sdl_clip(c, SDL_W, SDL_H);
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
 * flags from SOFTWARE, ACCELERATED and PRESENTVSYNC. The draw colour starts (0, 0, 0, 255), the blend mode NONE,
 * and the target all zero bytes. */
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
 * ARGB8888, STATIC or STREAMING, sides 1 to 4096. Blend mode NONE, alpha mod 255 (as libSDL2.a's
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
  if (access != SDL_ACCESS_STATIC && access != SDL_ACCESS_STREAMING) {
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
    sdl_unsupported("SDL_LockTexture", "locking a static texture", at);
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
 * static or an unlocked texture, as SDL. */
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

/* int SDL_RenderClear(SDL_Renderer *renderer): the whole target gets the draw colour, whatever the blend mode;
 * returns 0. */
void rt_sdl_SDL_RenderClear(guest_cpu *cpu, uint64_t at)
{
  sdl_renderer *r = sdl_get(cpu->x[0], SDL_K_RENDERER, "SDL_RenderClear", at);
  const sdl_rect all = {0, 0, SDL_W, SDL_H};
  sdl_fill(r, all, SDL_BLEND_NONE);
  cpu->x[0] = 0;
}

/* int SDL_RenderFillRect(SDL_Renderer *renderer, const SDL_Rect *rect): NULL is the whole target; with the draw
 * blend mode. Returns 0. */
void rt_sdl_SDL_RenderFillRect(guest_cpu *cpu, uint64_t at)
{
  sdl_renderer *r = sdl_get(cpu->x[0], SDL_K_RENDERER, "SDL_RenderFillRect", at);
  sdl_rect c = {0, 0, SDL_W, SDL_H};
  if (!cpu->x[1] || sdl_target_rect(cpu->x[1], &c, at))
    sdl_fill(r, c, r->blend);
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
    sdl_rect c;
    if (sdl_target_rect(rects + (uint64_t)i * 16, &c, at))
      sdl_fill(r, c, r->blend);
  }
  cpu->x[0] = 0;
}

/* int SDL_RenderCopy(SDL_Renderer *renderer, SDL_Texture *texture, const SDL_Rect *srcrect,
 * const SDL_Rect *dstrect): srcrect (NULL: the whole texture) is clipped to the texture, the destination (NULL: the
 * whole target) is left as it is, and the clipped source is stretched over it by nearest neighbour: destination x
 * samples src.x + (x - dst.x) * src.w / dst.w (in 64 bits), and the same for y. Then the destination is clipped to
 * the screen. The source alpha is a * mod / 255; the texture's blend mode applies. Returns 0. */
void rt_sdl_SDL_RenderCopy(guest_cpu *cpu, uint64_t at)
{
  sdl_renderer *r = sdl_get(cpu->x[0], SDL_K_RENDERER, "SDL_RenderCopy", at);
  sdl_texture *t = sdl_get(cpu->x[1], SDL_K_TEXTURE, "SDL_RenderCopy", at);
  if (t->renderer != cpu->x[0])
    sdl_unsupported("SDL_RenderCopy", "a texture of another renderer", at);
  sdl_rect s = {0, 0, t->w, t->h}, d = {0, 0, SDL_W, SDL_H};
  if (cpu->x[2])
    s = sdl_read_rect(cpu->x[2], at);
  if (cpu->x[3])
    d = sdl_read_rect(cpu->x[3], at);
  cpu->x[0] = 0;
  if (!sdl_clip(&s, t->w, t->h) || d.w <= 0 || d.h <= 0)
    return;
  sdl_rect c = d;
  if (!sdl_clip(&c, SDL_W, SDL_H))
    return;
  for (int32_t y = c.y; y < c.y + c.h; y++) {
    const int64_t sy = s.y + ((int64_t)(y - d.y) * s.h) / d.h;
    const uint8_t *srow = t->rgba + (size_t)sy * (size_t)t->w * 4;
    uint8_t *o = r->fb + (size_t)y * SDL_STRIDE + (size_t)c.x * 4;
    for (int32_t x = c.x; x < c.x + c.w; x++, o += 4) {
      const int64_t sx = s.x + ((int64_t)(x - d.x) * s.w) / d.w;
      const uint8_t *p = srow + (size_t)sx * 4;
      sdl_put(o, p[0], p[1], p[2], (unsigned)p[3] * t->mod / 255u, t->blend);
    }
  }
}

/* void SDL_RenderPresent(SDL_Renderer *renderer): the framebuffer hook (026) with the target's bytes, R, G, B, A for
 * each pixel, stride 5120. The target keeps its pixels. */
void rt_sdl_SDL_RenderPresent(guest_cpu *cpu, uint64_t at)
{
  sdl_renderer *r = sdl_get(cpu->x[0], SDL_K_RENDERER, "SDL_RenderPresent", at);
  rt_nx_host_framebuffer(r->fb, SDL_STRIDE);
}
