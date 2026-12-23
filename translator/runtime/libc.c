/* libc.c: the C library by symbol (ticket 023; docs/translator.md, "C library"). Included at the end of runtime.c,
 * so it shares runtime.c's includes and static helpers; its only include is rt_math.h (040). The files of a libnx program
 * (041) are in files.c, included right after this; the stdio wrappers here hand over what goes to them.
 *
 * A program translated with --map starts at main through rt_start. Each call it makes into the C library goes to an
 * rt_c_ wrapper here. A wrapper takes its arguments as AAPCS64 passes them (x0 to x7, v0 to v7 for FP, then 8-byte
 * stack slots from SP), checks every guest pointer against the arena, does the work with the host's C library (or,
 * for memory allocation, with the allocator below over guest memory) and writes its result to x0. It changes no
 * other guest register. Guest memory stays little-endian: every guest value is read and written with the g_ld and
 * g_st helpers, and byte arrays are copied as bytes.
 *
 * The host functions used here are only write, exit, calloc, memcpy, memmove, memset, memchr, strrchr, strstr,
 * snprintf, fwrite, fputc, fflush and fprintf, and stdout and stderr. Format strings handed to the host's snprintf
 * have no length other than ll and no conversion newlib 1.20 lacks (the PS3's C library): the runtime handles the
 * lengths, %p, %c, %s, infinities and NaNs itself. */

#define RT_HEAP_SIZE (UINT64_C(32) * 1024 * 1024) /* 32 MiB */
#define RT_HEAP_RESERVED 64                       /* errno's word, argv and "prog", before the first block */
#define C_CLASSES 22                              /* block sizes 16 << 0 to 16 << 21 bytes */
#define C_FREE 0x80u                              /* in c_heap_cls: the block is free */
#define C_OWNED 0x40u                             /* in c_heap_cls: the block is the runtime's (c_own) */
#define C_INT_MAX UINT64_C(0x7fffffff)
#define C_EOF UINT64_C(0xffffffff) /* the int -1, in w0 */

/* Linux error numbers the guest sees (the guest's values, not the host's). */
#define GUEST_EINVAL 22
#define GUEST_ENOMEM 12
#define GUEST_ERANGE 34

static const rt_program *c_prog;
static uint64_t c_errno_addr; /* the main thread's errno word */
static const rt_tls *c_tls;   /* (031) the program's PT_TLS image, or NULL */
static uint64_t c_tls_new(uint64_t *blk, uint64_t at);

/* A program's open file (041), in files.c. */
typedef struct c_file c_file;
static c_file *c_file_find(uint64_t guest);
static int c_file_reserve(c_file *f, uint64_t n);
static int c_file_error(const c_file *f);
static int c_file_write(c_file *f, const void *s, uint64_t n);
static int c_file_flush(c_file *f);
static int c_files_flush(void);
static uint64_t c_reent_stdout, c_reent_stderr; /* the FILEs __getreent's block names, or 0 before its first call */

/* Threads (ticket 031): with RT_THREADS the heap is locked, every output wrapper (the printf family, puts, putchar,
 * fputs, fputc, fwrite, fflush) writes under one lock (so one call's output is never split by another thread's, and
 * the output hook is never entered by two threads at once), and errno is the calling thread's (pthread.c). Without it these are nothing. */
#ifdef RT_THREADS
static rt_th_mutex c_heap_lock = RT_TH_MUTEX_INIT, c_io_lock = RT_TH_MUTEX_INIT;
#define C_LOCK(m) rt_th_lock(&(m))
#define C_UNLOCK(m) rt_th_unlock(&(m))
static uint64_t c_thread_errno(void);
static void c_threads_start(guest_cpu *cpu);
#define C_ERRNO_ADDR c_thread_errno()
#else
#define C_LOCK(m) ((void)0)
#define C_UNLOCK(m) ((void)0)
#define C_ERRNO_ADDR c_errno_addr
#endif
/* The heap: blocks of 16 << class bytes, from c_heap_lo up to the bump pointer c_heap_top, below c_heap_end. Freed
 * blocks go on one list per class, linked through their first 8 bytes (guest memory). c_heap_cls holds, for each
 * 16-byte granule, 0 or the class + 1 of the block that starts there, with C_FREE while it is free; so a free of
 * anything but a live block's start is found. C_OWNED marks a live block the guest may read and write but not free
 * (036: the SDL wrappers' blocks). Deterministic: no host address decides anything. */
static uint64_t c_heap_lo, c_heap_top, c_heap_end;
static unsigned char *c_heap_cls;
static uint64_t c_free_head[C_CLASSES];

/* ---- Small helpers */

/* Bytes of the arena from addr to its end; 0 when addr is outside. */
static uint64_t c_avail(uint64_t addr)
{
  uint64_t off = addr - rt_mem_start;
  return off < rt_mem_size ? rt_mem_size - off : 0;
}

/* A host pointer to guest bytes [addr, addr+len), len >= 1; a bad range stops (exit 3) with the call's address. */
static unsigned char *c_ptr(uint64_t addr, uint64_t len, uint64_t at)
{
  unsigned char *p = rt_ptr(addr, len);
  if (!p)
    rt_bad_address(addr, at);
  return p;
}

static uint64_t c_guest(const unsigned char *p)
{
  return rt_mem_start + (uint64_t)(p - rt_mem);
}

/* The length of the string at addr, reading at most max bytes: its NUL must be in the arena unless max bytes come
 * first. Stops at the first byte outside the arena. */
static uint64_t c_strnlen(uint64_t addr, uint64_t max, uint64_t at)
{
  uint64_t avail, lim;
  const unsigned char *p, *z;
  if (max == 0)
    return 0;
  avail = c_avail(addr);
  if (avail == 0)
    rt_bad_address(addr, at);
  lim = max < avail ? max : avail;
  p = rt_mem + (size_t)(addr - rt_mem_start);
  z = memchr(p, 0, (size_t)lim);
  if (z)
    return (uint64_t)(z - p);
  if (lim < max)
    rt_bad_address(addr + lim, at);
  return lim;
}

static uint64_t c_strlen(uint64_t addr, uint64_t at)
{
  return c_strnlen(addr, UINT64_MAX, at);
}

/* The host bytes of a string already checked by c_strnlen (with a length of at least 1, or its NUL). */
static const unsigned char *c_str(uint64_t addr)
{
  return rt_mem + (size_t)(addr - rt_mem_start);
}

static void c_set_errno(uint32_t e)
{
  g_st32(C_ERRNO_ADDR, e, 0);
}

/* The program's own end: exit, or a return from main. The files it left open are saved here (041), not after a stop with an
 * error (rt_fatal) and before the host program's atexit functions. */
_Noreturn static void c_exit_status(uint64_t status)
{
  c_files_flush();
  fflush(stdout);
  fflush(stderr);
  exit((int)(status & 0xff));
}

/* The dispatch loop of a C library program: as rt_run, and it returns when PC reaches stop. */
static void c_loop(guest_cpu *cpu, uint64_t stop)
{
  const rt_chunk *chunks = c_prog->chunks;
  uint64_t count = c_prog->nchunks;
  for (;;) {
    uint64_t pc = cpu->pc, lo = 0, hi = count;
    if (pc == stop)
      return;
    if (pc & 3)
      rt_stop_dispatch(pc);
    while (lo < hi) {
      uint64_t mid = lo + (hi - lo) / 2;
      if (chunks[mid].end <= pc)
        lo = mid + 1;
      else
        hi = mid;
    }
    if (lo == count || pc < chunks[lo].start)
      rt_stop_dispatch(pc);
    chunks[lo].fn(cpu);
  }
}

_Noreturn void rt_start(guest_cpu *cpu, const rt_program *prog)
{
  uint64_t i, top, base, argv;
  c_prog = prog;
  top = rt_layout(prog->segs, prog->nsegs, RT_HEAP_SIZE, &base);
  for (i = 0; i < prog->nruns; i++) {
    const rt_bytes *r = &prog->runs[i];
    unsigned char *p;
    if (r->len == 0)
      continue;
    p = rt_ptr(r->addr, r->len);
    if (!p) {
      fprintf(stderr, "recomp: program data outside guest memory\n");
      rt_fatal();
    }
    memcpy(p, prog->bytes + r->off, (size_t)r->len);
  }
  /* The heap's first bytes: errno's word, then argv = { "prog", NULL } and the string. */
  c_errno_addr = base;
  argv = base + 16;
  g_st64(argv, base + 32, 0);
  g_st64(argv + 8, 0, 0);
  memcpy(c_ptr(base + 32, 5, 0), "prog", 5);
  c_heap_lo = c_heap_top = base + RT_HEAP_RESERVED;
  c_heap_end = base + RT_HEAP_SIZE;
  c_heap_cls = calloc((size_t)((c_heap_end - c_heap_lo) / 16), 1);
  if (!c_heap_cls) {
    fprintf(stderr, "recomp: out of memory for the heap\n");
    rt_fatal();
  }
  cpu->sp = top;
  cpu->x[0] = 1;
  cpu->x[1] = argv;
  cpu->x[29] = 0;
  cpu->x[30] = RT_RET_MAIN;
  cpu->pc = prog->main_addr;
  if (c_tls) {
    uint64_t blk;
    cpu->tpidr = c_tls_new(&blk, 0);
    if (!cpu->tpidr) {
      fprintf(stderr, "recomp: out of memory for the thread-local block\n");
      rt_fatal();
    }
  }
#ifdef RT_THREADS
  c_threads_start(cpu);
#endif
  c_loop(cpu, RT_RET_MAIN);
  c_exit_status(cpu->x[0]);
}

/* ---- Memory allocation */

/* A block of at least n bytes, 16-byte aligned, or 0 when the heap has no room. */
static uint64_t c_alloc_locked(uint64_t n, uint64_t at);

static uint64_t c_alloc(uint64_t n, uint64_t at)
{
  uint64_t a;
  C_LOCK(c_heap_lock);
  a = c_alloc_locked(n, at);
  C_UNLOCK(c_heap_lock);
  return a;
}

static uint64_t c_alloc_locked(uint64_t n, uint64_t at)
{
  unsigned k = 0;
  uint64_t size = 16, a;
  if (n > c_heap_end - c_heap_lo)
    return 0;
  while (size < n) {
    size <<= 1;
    k++;
  }
  if (k >= C_CLASSES)
    return 0;
  a = c_free_head[k];
  if (a) {
    uint64_t g = (a - c_heap_lo) / 16, next = g_ld64(a, at);
    if (next) {
      uint64_t gn = (next - c_heap_lo) / 16;
      if (next < c_heap_lo || next >= c_heap_top || (next - c_heap_lo) % 16 || c_heap_cls[gn] != (C_FREE | (k + 1))) {
        fprintf(stderr, "recomp: heap damaged (a freed block was written) at 0x%llx\n", (unsigned long long)at);
        rt_fatal();
      }
    }
    c_free_head[k] = next;
    c_heap_cls[g] = (unsigned char)(k + 1);
    return a;
  }
  if (size > c_heap_end - c_heap_top)
    return 0;
  a = c_heap_top;
  c_heap_top += size;
  c_heap_cls[(a - c_heap_lo) / 16] = (unsigned char)(k + 1);
  return a;
}

/* The class + 1 of the live block that starts at p, or 0. A block marked by c_own gives 0, so the guest's free and
 * realloc of one stop. */
static unsigned c_block(uint64_t p)
{
  unsigned c = 0;
  C_LOCK(c_heap_lock);
  if (p >= c_heap_lo && p < c_heap_top && (p - c_heap_lo) % 16 == 0) {
    c = c_heap_cls[(p - c_heap_lo) / 16];
    if (c & (C_FREE | C_OWNED))
      c = 0;
  }
  C_UNLOCK(c_heap_lock);
  return c;
}

static void c_release(uint64_t p, unsigned cls, uint64_t at)
{
  C_LOCK(c_heap_lock);
  g_st64(p, c_free_head[cls - 1], at);
  c_free_head[cls - 1] = p;
  c_heap_cls[(p - c_heap_lo) / 16] = (unsigned char)(C_FREE | cls);
  C_UNLOCK(c_heap_lock);
}

/* Marks a block c_alloc has just returned as the runtime's own (036). */
static void c_own(uint64_t p)
{
  C_LOCK(c_heap_lock);
  c_heap_cls[(p - c_heap_lo) / 16] |= C_OWNED;
  C_UNLOCK(c_heap_lock);
}

/* Releases a block marked by c_own, and its mark. */
static void c_release_owned(uint64_t p, uint64_t at)
{
  C_LOCK(c_heap_lock);
  const unsigned cls = c_heap_cls[(p - c_heap_lo) / 16] & ~C_OWNED;
  C_UNLOCK(c_heap_lock);
  c_release(p, cls, at);
}

/* ---- Thread-local storage (ticket 031): AArch64's variant 1. TP points to a 16-byte thread control block (zero);
 * the block follows at TP + align_up(16, p_align), as the linker's local-exec offsets assume, with the .tdata bytes
 * copied from the image and the .tbss bytes zeroed. TP is aligned to max(16, p_align). The block is a heap block. */
void rt_set_tls(const rt_tls *tls)
{
  c_tls = tls;
}

/* A new block: returns TP, and the heap block to free in *blk; 0 when the heap has no room. */
static uint64_t c_tls_new(uint64_t *blk, uint64_t at)
{
  uint64_t align = c_tls->align < 16 ? 16 : c_tls->align, off = (16 + c_tls->align - 1) & ~(c_tls->align - 1);
  uint64_t size, b, tp;
  if (c_tls->memsz > RT_HEAP_SIZE || c_tls->filesz > c_tls->memsz)
    return 0;
  size = off + c_tls->memsz + align - 16;
  b = c_alloc(size, at);
  if (!b)
    return 0;
  tp = (b + align - 1) & ~(align - 1);
  memset(c_ptr(tp, off + c_tls->memsz, at), 0, (size_t)(off + c_tls->memsz));
  if (c_tls->filesz)
    memcpy(c_ptr(tp + off, c_tls->filesz, at), c_ptr(c_tls->addr, c_tls->filesz, at), (size_t)c_tls->filesz);
  *blk = b;
  return tp;
}

void rt_c_malloc(guest_cpu *cpu, uint64_t at)
{
  uint64_t p = c_alloc(cpu->x[0], at);
  if (!p)
    c_set_errno(GUEST_ENOMEM);
  cpu->x[0] = p;
}

void rt_c_calloc(guest_cpu *cpu, uint64_t at)
{
  uint64_t n = cpu->x[0], size = cpu->x[1], p = 0, total = 0;
  if (size == 0 || n <= UINT64_MAX / size) {
    total = n * size;
    p = c_alloc(total, at);
  }
  if (!p)
    c_set_errno(GUEST_ENOMEM);
  else if (total != 0)
    memset(c_ptr(p, total, at), 0, (size_t)total);
  cpu->x[0] = p;
}

void rt_c_free(guest_cpu *cpu, uint64_t at)
{
  uint64_t p = cpu->x[0];
  unsigned cls;
  if (!p)
    return;
  cls = c_block(p);
  if (!cls) {
    fprintf(stderr, "recomp: bad free of 0x%llx at 0x%llx\n", (unsigned long long)p, (unsigned long long)at);
    rt_fatal();
  }
  c_release(p, cls, at);
}

void rt_c_realloc(guest_cpu *cpu, uint64_t at)
{
  uint64_t p = cpu->x[0], n = cpu->x[1], q, cap;
  unsigned cls;
  if (!p) {
    rt_c_malloc(cpu, at);
    return;
  }
  cls = c_block(p);
  if (!cls) {
    fprintf(stderr, "recomp: bad realloc of 0x%llx at 0x%llx\n", (unsigned long long)p, (unsigned long long)at);
    rt_fatal();
  }
  if (n == 0) { /* glibc 2.39: frees p and returns NULL */
    c_release(p, cls, at);
    cpu->x[0] = 0;
    return;
  }
  cap = UINT64_C(16) << (cls - 1);
  if (n <= cap) {
    cpu->x[0] = p;
    return;
  }
  q = c_alloc(n, at);
  if (!q) {
    c_set_errno(GUEST_ENOMEM);
    cpu->x[0] = 0;
    return;
  }
  memcpy(c_ptr(q, cap, at), c_ptr(p, cap, at), (size_t)cap);
  c_release(p, cls, at);
  cpu->x[0] = q;
}

/* ---- Strings and memory */

void rt_c_memcpy(guest_cpu *cpu, uint64_t at)
{
  uint64_t d = cpu->x[0], s = cpu->x[1], n = cpu->x[2];
  if (n)
    memmove(c_ptr(d, n, at), c_ptr(s, n, at), (size_t)n); /* overlapping memcpy is the guest's bug: copy safely */
  cpu->x[0] = d;
}

void rt_c_memmove(guest_cpu *cpu, uint64_t at)
{
  uint64_t d = cpu->x[0], s = cpu->x[1], n = cpu->x[2];
  if (n)
    memmove(c_ptr(d, n, at), c_ptr(s, n, at), (size_t)n);
  cpu->x[0] = d;
}

void rt_c_memset(guest_cpu *cpu, uint64_t at)
{
  uint64_t d = cpu->x[0], n = cpu->x[2];
  if (n)
    memset(c_ptr(d, n, at), (int)(cpu->x[1] & 0xff), (size_t)n);
  cpu->x[0] = d;
}

/* The comparisons return the difference of the first differing bytes (as unsigned char), as an int in w0: the same
 * on every host. glibc on ARM64 returns that for memcmp; its strcmp and strncmp return other values of the same
 * sign. */
static uint64_t c_diff(unsigned a, unsigned b)
{
  return (uint32_t)(a - b);
}

void rt_c_memcmp(guest_cpu *cpu, uint64_t at)
{
  uint64_t a = cpu->x[0], b = cpu->x[1], n = cpu->x[2], i, r = 0;
  if (n) {
    const unsigned char *pa = c_ptr(a, n, at), *pb = c_ptr(b, n, at);
    for (i = 0; i < n; i++)
      if (pa[i] != pb[i]) {
        r = c_diff(pa[i], pb[i]);
        break;
      }
  }
  cpu->x[0] = r;
}

void rt_c_memchr(guest_cpu *cpu, uint64_t at)
{
  uint64_t s = cpu->x[0], n = cpu->x[2], avail, lim, r = 0;
  if (n) {
    const unsigned char *p, *z;
    avail = c_avail(s);
    if (avail == 0)
      rt_bad_address(s, at);
    lim = n < avail ? n : avail;
    p = c_str(s);
    z = memchr(p, (int)(cpu->x[1] & 0xff), (size_t)lim);
    if (z)
      r = c_guest(z);
    else if (lim < n)
      rt_bad_address(s + lim, at);
  }
  cpu->x[0] = r;
}

void rt_c_strlen(guest_cpu *cpu, uint64_t at)
{
  cpu->x[0] = c_strlen(cpu->x[0], at);
}

void rt_c_strcmp(guest_cpu *cpu, uint64_t at)
{
  uint64_t a = cpu->x[0], b = cpu->x[1], i;
  const unsigned char *pa, *pb;
  c_strlen(a, at);
  c_strlen(b, at);
  pa = c_str(a);
  pb = c_str(b);
  for (i = 0; pa[i] == pb[i] && pa[i]; i++)
    ;
  cpu->x[0] = c_diff(pa[i], pb[i]);
}

void rt_c_strncmp(guest_cpu *cpu, uint64_t at)
{
  uint64_t a = cpu->x[0], b = cpu->x[1], n = cpu->x[2], i, r = 0;
  if (n) {
    const unsigned char *pa, *pb;
    c_strnlen(a, n, at);
    c_strnlen(b, n, at);
    pa = c_str(a);
    pb = c_str(b);
    for (i = 0; i < n; i++)
      if (pa[i] != pb[i] || !pa[i]) {
        r = c_diff(pa[i], pb[i]);
        break;
      }
  }
  cpu->x[0] = r;
}

void rt_c_strcpy(guest_cpu *cpu, uint64_t at)
{
  uint64_t d = cpu->x[0], s = cpu->x[1], n = c_strlen(s, at) + 1;
  memmove(c_ptr(d, n, at), c_str(s), (size_t)n);
  cpu->x[0] = d;
}

void rt_c_strncpy(guest_cpu *cpu, uint64_t at)
{
  uint64_t d = cpu->x[0], s = cpu->x[1], n = cpu->x[2];
  if (n) {
    uint64_t len = c_strnlen(s, n, at);
    unsigned char *pd = c_ptr(d, n, at);
    if (len)
      memmove(pd, c_str(s), (size_t)len);
    memset(pd + len, 0, (size_t)(n - len));
  }
  cpu->x[0] = d;
}

void rt_c_strcat(guest_cpu *cpu, uint64_t at)
{
  uint64_t d = cpu->x[0], s = cpu->x[1], ld = c_strlen(d, at), ls = c_strlen(s, at) + 1;
  memmove(c_ptr(d + ld, ls, at), c_str(s), (size_t)ls);
  cpu->x[0] = d;
}

void rt_c_strchr(guest_cpu *cpu, uint64_t at)
{
  uint64_t s = cpu->x[0], len = c_strlen(s, at), r = 0;
  unsigned c = (unsigned)(cpu->x[1] & 0xff);
  if (c == 0) {
    r = s + len;
  } else if (len) {
    const unsigned char *z = memchr(c_str(s), (int)c, (size_t)len);
    if (z)
      r = c_guest(z);
  }
  cpu->x[0] = r;
}

void rt_c_strrchr(guest_cpu *cpu, uint64_t at)
{
  uint64_t s = cpu->x[0], len = c_strlen(s, at), r = 0;
  unsigned c = (unsigned)(cpu->x[1] & 0xff);
  if (c == 0) {
    r = s + len;
  } else {
    const char *z = strrchr((const char *)c_str(s), (int)(unsigned char)c);
    if (z)
      r = c_guest((const unsigned char *)z);
  }
  cpu->x[0] = r;
}

void rt_c_strstr(guest_cpu *cpu, uint64_t at)
{
  uint64_t h = cpu->x[0], n = cpu->x[1], r;
  const char *z;
  c_strlen(h, at);
  c_strlen(n, at);
  z = strstr((const char *)c_str(h), (const char *)c_str(n));
  r = z ? c_guest((const unsigned char *)z) : 0;
  cpu->x[0] = r;
}

/* ---- Numbers: strtol and strtoul as glibc 2.39 does them in the C locale (bases 0 and 2 to 36; for base 0 or 16,
 * "0x" with no hex digit after it converts the 0, and *endptr points at the x). Written here, not taken from the
 * host, so every host gives the same result and errno. */
static uint64_t c_strto(uint64_t nptr, uint64_t endp, uint64_t base64, int is_signed, uint64_t at)
{
  uint32_t b32 = (uint32_t)base64;
  uint64_t len, i = 0, save, acc = 0, base, end, r;
  const unsigned char *p;
  int neg = 0, over = 0;
  if ((b32 & 0x80000000u) || b32 == 1 || b32 > 36) {
    c_set_errno(GUEST_EINVAL);
    return 0;
  }
  base = b32;
  len = c_strlen(nptr, at);
  p = c_str(nptr); /* p[len] is the NUL */
  while (i < len && (p[i] == ' ' || (p[i] >= '\t' && p[i] <= '\r')))
    i++;
  if (p[i] == '-') {
    neg = 1;
    i++;
  } else if (p[i] == '+') {
    i++;
  }
  if (p[i] == '0') {
    if ((base == 0 || base == 16) && (p[i + 1] == 'x' || p[i + 1] == 'X')) {
      i += 2;
      base = 16;
    } else if (base == 0) {
      base = 8;
    }
  } else if (base == 0) {
    base = 10;
  }
  save = i;
  for (;; i++) {
    unsigned c = p[i];
    uint64_t d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'z' ? c - 'a' + 10 : c >= 'A' && c <= 'Z' ? c - 'A' + 10 : 99;
    if (d >= base)
      break;
    if (acc > (UINT64_MAX - d) / base)
      over = 1;
    else
      acc = acc * base + d;
  }
  if (i == save) { /* no number */
    end = save >= 2 && (p[save - 1] == 'x' || p[save - 1] == 'X') && p[save - 2] == '0' ? save - 1 : 0;
    if (endp)
      g_st64(endp, nptr + end, at);
    return 0;
  }
  if (is_signed) {
    if (over || acc > (neg ? UINT64_C(0x8000000000000000) : UINT64_C(0x7fffffffffffffff))) {
      c_set_errno(GUEST_ERANGE);
      r = neg ? UINT64_C(0x8000000000000000) : UINT64_C(0x7fffffffffffffff);
    } else {
      r = neg ? UINT64_C(0) - acc : acc;
    }
  } else if (over) {
    c_set_errno(GUEST_ERANGE);
    r = UINT64_MAX;
  } else {
    r = neg ? UINT64_C(0) - acc : acc;
  }
  if (endp)
    g_st64(endp, nptr + i, at);
  return r;
}

void rt_c_strtol(guest_cpu *cpu, uint64_t at)
{
  cpu->x[0] = c_strto(cpu->x[0], cpu->x[1], cpu->x[2], 1, at);
}

void rt_c_strtoul(guest_cpu *cpu, uint64_t at)
{
  cpu->x[0] = c_strto(cpu->x[0], cpu->x[1], cpu->x[2], 0, at);
}

/* glibc's atoi is (int) strtol(s, NULL, 10): the low 32 bits, and errno set on overflow. */
void rt_c_atoi(guest_cpu *cpu, uint64_t at)
{
  cpu->x[0] = (uint32_t)c_strto(cpu->x[0], 0, 10, 1, at);
}

/* char *itoa(int value, char *str, int base) (ticket 026): newlib's __itoa. A base outside 2 to 36 writes "" and
 * returns NULL. Otherwise a '-' when base is 10 and value is negative, then the digits of the value (of its magnitude
 * for that '-', of its 32-bit unsigned value for any other base), lower-case, and a NUL; returns str. It writes as
 * many bytes as that takes, whatever the guest's array holds: switch-breakout's 1-byte array gets 2 bytes, as newlib
 * writes them (docs/breakout.md). */
void rt_c_itoa(guest_cpu *cpu, uint64_t at)
{
  static const char digits[] = "0123456789abcdefghijklmnopqrstuvwxyz";
  int32_t value = (int32_t)(uint32_t)cpu->x[0];
  uint64_t str = cpu->x[1];
  int32_t base = (int32_t)(uint32_t)cpu->x[2];
  char buf[34], rev[32];
  unsigned n = 0, k = 0;
  uint32_t u;
  if (base < 2 || base > 36) {
    *c_ptr(str, 1, at) = 0;
    cpu->x[0] = 0;
    return;
  }
  if (base == 10 && value < 0) {
    buf[n++] = '-';
    u = 0u - (uint32_t)value;
  } else {
    u = (uint32_t)value;
  }
  do {
    rev[k++] = digits[u % (uint32_t)base];
    u /= (uint32_t)base;
  } while (u);
  while (k)
    buf[n++] = rev[--k];
  buf[n++] = 0;
  memcpy(c_ptr(str, n, at), buf, n);
  cpu->x[0] = str;
}

/* int rand(void) (ticket 040): newlib's: a 64-bit state, 1 at the start, times 6364136223846793005 plus 1; the result
 * is its bits 32 to 62. The program on the lists here never calls srand, so there is none. One state for the program: a
 * libnx program has no guest threads here. */
void rt_c_rand(guest_cpu *cpu, uint64_t at)
{
  static uint64_t state = 1;
  (void)at;
  state = state * UINT64_C(6364136223846793005) + 1;
  cpu->x[0] = state >> 32 & 0x7fffffffu;
}

#include "rt_math.h"

_Noreturn static void c_math_range(const char *name, uint64_t at)
{
  fprintf(stderr, "recomp: %s of a number beyond 2^27 * pi/2 at 0x%llx is not supported\n", name,
          (unsigned long long)at);
  rt_fatal();
}

/* sin(x + quadrant * pi/2) as double bits, for x's double bits. A NaN gives itself quieted, an infinity the default
 * NaN; a finite x out of rt_math.h's range stops (exit 3). */
static uint64_t c_sincos(uint64_t x, unsigned quadrant, const char *name, uint64_t at)
{
  if ((x & UINT64_C(0x7fffffffffffffff)) >= UINT64_C(0x7ff0000000000000))
    return x & UINT64_C(0xfffffffffffff) ? x | UINT64_C(0x8000000000000) : UINT64_C(0x7ff8000000000000);
  if (!rt_m_in_range(g_hd(x)))
    c_math_range(name, at);
  return g_bd(rt_m_sincos(g_hd(x), quadrant));
}

/* The same in single precision: worked out in double and rounded once more. */
static uint32_t c_sincosf(uint32_t x, unsigned quadrant, const char *name, uint64_t at)
{
  if ((x & 0x7fffffffu) >= 0x7f800000u)
    return x & 0x7fffffu ? x | 0x400000u : 0x7fc00000u;
  if (!rt_m_in_range((double)g_hf(x)))
    c_math_range(name, at);
  return g_bf((float)rt_m_sincos((double)g_hf(x), quadrant));
}

/* double sin(double), float sinf(float), float cosf(float) (ticket 040): v0 in, v0 out, the rest of the register
 * zeroed; x0 is not changed. */
void rt_c_sin(guest_cpu *cpu, uint64_t at)
{
  cpu->v[0][0] = c_sincos(cpu->v[0][0], RT_M_SIN, "sin", at);
  cpu->v[0][1] = 0;
}

void rt_c_sinf(guest_cpu *cpu, uint64_t at)
{
  cpu->v[0][0] = c_sincosf((uint32_t)cpu->v[0][0], RT_M_SIN, "sinf", at);
  cpu->v[0][1] = 0;
}

void rt_c_cosf(guest_cpu *cpu, uint64_t at)
{
  cpu->v[0][0] = c_sincosf((uint32_t)cpu->v[0][0], RT_M_COS, "cosf", at);
  cpu->v[0][1] = 0;
}

void rt_c_errno_location(guest_cpu *cpu, uint64_t at)
{
  (void)at;
  cpu->x[0] = C_ERRNO_ADDR;
}

_Noreturn void rt_c_exit(guest_cpu *cpu, uint64_t at)
{
  (void)at;
  c_exit_status(cpu->x[0]);
}

/* ---- qsort: glibc 2.39's merge sort (msort_with_tmp): top-down, the left half n / 2 elements, the left element
 * taken when the comparator returns <= 0, then the merged run copied back. So the order of equal keys and the
 * comparator's calls are glibc's on every host. Each comparison is a nested run of the dispatch loop from the
 * guest's state, with x0 and x1 the elements' addresses and x30 = RT_RET_NESTED. The temporary buffer is a heap
 * block. Every guest register is as it was when qsort returns. */
typedef struct {
  guest_cpu *cpu;
  uint64_t size, cmp, tmp, sp, at;
} c_sort;

static int c_compare(c_sort *s, uint64_t a, uint64_t b)
{
  guest_cpu *cpu = s->cpu;
  cpu->x[0] = a;
  cpu->x[1] = b;
  cpu->x[30] = RT_RET_NESTED;
  cpu->sp = s->sp;
  cpu->pc = s->cmp;
  c_loop(cpu, RT_RET_NESTED);
  return (uint32_t)cpu->x[0] == 0 ? 0 : (cpu->x[0] & 0x80000000u) ? -1 : 1;
}

static void c_msort(c_sort *s, uint64_t b, uint64_t n)
{
  uint64_t n1, n2, b1, b2, t, size = s->size;
  if (n <= 1)
    return;
  n1 = n / 2;
  n2 = n - n1;
  b1 = b;
  b2 = b + n1 * size;
  c_msort(s, b1, n1);
  c_msort(s, b2, n2);
  t = s->tmp;
  while (n1 > 0 && n2 > 0) {
    if (c_compare(s, b1, b2) <= 0) {
      memmove(rt_mem + (size_t)(t - rt_mem_start), rt_mem + (size_t)(b1 - rt_mem_start), (size_t)size);
      b1 += size;
      n1--;
    } else {
      memmove(rt_mem + (size_t)(t - rt_mem_start), rt_mem + (size_t)(b2 - rt_mem_start), (size_t)size);
      b2 += size;
      n2--;
    }
    t += size;
  }
  if (n1 > 0)
    memmove(rt_mem + (size_t)(t - rt_mem_start), rt_mem + (size_t)(b1 - rt_mem_start), (size_t)(n1 * size));
  memmove(rt_mem + (size_t)(b - rt_mem_start), rt_mem + (size_t)(s->tmp - rt_mem_start), (size_t)((n - n2) * size));
}

void rt_c_qsort(guest_cpu *cpu, uint64_t at)
{
  uint64_t base = cpu->x[0], n = cpu->x[1], size = cpu->x[2];
  guest_cpu saved = *cpu;
  c_sort s;
  if (n <= 1 || size == 0)
    return;
  if (n > UINT64_MAX / size)
    rt_bad_address(base, at);
  c_ptr(base, n * size, at);
  s.cpu = cpu;
  s.size = size;
  s.cmp = cpu->x[3];
  s.sp = cpu->sp;
  s.at = at;
  s.tmp = c_alloc(n * size, at);
  if (!s.tmp) {
    fprintf(stderr, "recomp: out of memory in qsort at 0x%llx\n", (unsigned long long)at);
    rt_fatal();
  }
  c_msort(&s, base, n);
  c_release(s.tmp, c_block(s.tmp), at);
  *cpu = saved;
}

/* ---- stdio: the guest's stdout and stderr, which are the host's, and a libnx program's files (041). Bytes for stdout
 * also go to the output hook (rt_out in runtime.c, ticket 025), through c_write and c_putc. */

/* The stream behind a FILE pointer: the host's, or NULL and the program's file in *file. */
static FILE *c_stream(uint64_t f, c_file **file, uint64_t at)
{
  *file = c_file_find(f);
  if (*file)
    return NULL;
  if (f && (f == c_prog->stdout_addr || f == c_reent_stdout))
    return stdout;
  if (f && (f == c_prog->stderr_addr || f == c_reent_stderr))
    return stderr;
  fprintf(stderr, "recomp: unsupported stream 0x%llx at 0x%llx\n", (unsigned long long)f, (unsigned long long)at);
  rt_fatal();
}

/* fwrite to a host stream; bytes for stdout also go to the output hook. */
static void c_write(FILE *f, const void *s, size_t len)
{
  fwrite(s, 1, len, f);
  if (f == stdout)
    rt_out(s, len);
}

/* fputc to a host stream; a byte for stdout also goes to the output hook. */
static void c_putc(unsigned c, FILE *f)
{
  unsigned char b = (unsigned char)c;
  fputc((int)c, f);
  if (f == stdout)
    rt_out(&b, 1);
}

void rt_c_puts(guest_cpu *cpu, uint64_t at)
{
  uint64_t s = cpu->x[0], len = c_strlen(s, at);
  C_LOCK(c_io_lock);
  if (len)
    c_write(stdout, c_str(s), (size_t)len);
  c_putc('\n', stdout);
  C_UNLOCK(c_io_lock);
  cpu->x[0] = len + 1 < C_INT_MAX ? len + 1 : C_INT_MAX;
}

void rt_c_putchar(guest_cpu *cpu, uint64_t at)
{
  unsigned c = (unsigned)(cpu->x[0] & 0xff);
  (void)at;
  C_LOCK(c_io_lock);
  c_putc(c, stdout);
  C_UNLOCK(c_io_lock);
  cpu->x[0] = c;
}

void rt_c_fputs(guest_cpu *cpu, uint64_t at)
{
  uint64_t s = cpu->x[0], len = c_strlen(s, at);
  c_file *file;
  FILE *f = c_stream(cpu->x[1], &file, at);
  if (file) { /* newlib's result: 0 */
    cpu->x[0] = len && c_file_write(file, c_str(s), len) != 0 ? C_EOF : 0;
    return;
  }
  C_LOCK(c_io_lock);
  if (len)
    c_write(f, c_str(s), (size_t)len);
  C_UNLOCK(c_io_lock);
  cpu->x[0] = 1;
}

void rt_c_fputc(guest_cpu *cpu, uint64_t at)
{
  unsigned c = (unsigned)(cpu->x[0] & 0xff);
  c_file *file;
  FILE *f = c_stream(cpu->x[1], &file, at);
  if (file) {
    unsigned char b = (unsigned char)c;
    cpu->x[0] = c_file_write(file, &b, 1) != 0 ? C_EOF : c;
    return;
  }
  C_LOCK(c_io_lock);
  c_putc(c, f);
  C_UNLOCK(c_io_lock);
  cpu->x[0] = c;
}

/* int putc(int c, FILE *fp) (041): a function too in newlib's C interface. */
void rt_c_putc(guest_cpu *cpu, uint64_t at)
{
  rt_c_fputc(cpu, at);
}

void rt_c_fwrite(guest_cpu *cpu, uint64_t at)
{
  uint64_t p = cpu->x[0], size = cpu->x[1], n = cpu->x[2];
  c_file *file;
  FILE *f = c_stream(cpu->x[3], &file, at);
  if (size && n > UINT64_MAX / size)
    rt_bad_address(p, at);
  if (file) { /* newlib's result: n for nothing to write, also with a size of 0 */
    cpu->x[0] = size && n && c_file_write(file, c_ptr(p, size * n, at), size * n) != 0 ? 0 : n;
    return;
  }
  if (size == 0 || n == 0) {
    cpu->x[0] = 0;
    return;
  }
  {
    unsigned char *bytes = c_ptr(p, size * n, at);
    C_LOCK(c_io_lock);
    c_write(f, bytes, (size_t)(size * n));
    C_UNLOCK(c_io_lock);
  }
  cpu->x[0] = n;
}

void rt_c_fflush(guest_cpu *cpu, uint64_t at)
{
  c_file *file = NULL;
  FILE *f = cpu->x[0] ? c_stream(cpu->x[0], &file, at) : NULL;
  uint64_t result = 0;
  if (file) {
    cpu->x[0] = c_file_flush(file) != 0 ? C_EOF : 0;
    return;
  }
  C_LOCK(c_io_lock);
  if (!f) {
    fflush(stdout);
    fflush(stderr);
    if (c_files_flush() != 0)
      result = C_EOF;
  } else {
    fflush(f);
  }
  C_UNLOCK(c_io_lock);
  cpu->x[0] = result;
}

/* ---- The printf family. The format is parsed here; each argument is taken as AAPCS64 passes variadic arguments on
 * Linux: integers and pointers from the next general register (x0 to x7, after the named arguments), doubles from
 * the next FP register (v0 to v7), and either kind from the next 8-byte stack slot once its registers are used up. */

typedef struct {
  guest_cpu *cpu;
  unsigned gp, fp;
  uint64_t stack, at;
} c_args;

static uint64_t c_arg_gp(c_args *a)
{
  uint64_t v;
  if (a->gp < 8)
    return a->cpu->x[a->gp++];
  v = g_ld64(a->stack, a->at);
  a->stack += 8;
  return v;
}

static uint64_t c_arg_fp(c_args *a)
{
  uint64_t v;
  if (a->fp < 8)
    return a->cpu->v[a->fp++][0];
  v = g_ld64(a->stack, a->at);
  a->stack += 8;
  return v;
}

/* Where the output goes: a host stream, a file with room for it (041), or a guest buffer that keeps at most cap bytes. n
 * counts every byte. */
typedef struct {
  FILE *f;
  c_file *file;
  uint64_t buf, cap, n, at;
} c_out;

static void c_put(c_out *o, const void *s, uint64_t len)
{
  if (!len)
    return;
  if (o->f) {
    c_write(o->f, s, (size_t)len);
  } else if (o->file) {
    c_file_write(o->file, s, len);
  } else if (o->n < o->cap) {
    uint64_t k = o->cap - o->n < len ? o->cap - o->n : len;
    memmove(c_ptr(o->buf + o->n, k, o->at), s, (size_t)k);
  }
  o->n += len;
}

static void c_pad(c_out *o, char c, uint64_t count)
{
  char b[32];
  memset(b, c, sizeof b);
  while (count) {
    uint64_t k = count < sizeof b ? count : sizeof b;
    c_put(o, b, k);
    count -= k;
  }
}

/* Spaces to width (left or right), then prefix, zeros and body. */
static void c_field(c_out *o, const char *pre, uint64_t npre, uint64_t zeros, const void *body, uint64_t nbody,
                    uint64_t width, int left)
{
  uint64_t len = npre + zeros + nbody, pad = width > len ? width - len : 0;
  if (!left)
    c_pad(o, ' ', pad);
  c_put(o, pre, npre);
  c_pad(o, '0', zeros);
  c_put(o, body, nbody);
  if (left)
    c_pad(o, ' ', pad);
}

typedef struct {
  int left, plus, space, alt, zero;
  uint64_t width;
  int64_t prec; /* -1: none */
} c_spec;

_Noreturn static void c_badfmt(uint64_t at)
{
  fprintf(stderr, "recomp: unsupported printf format at 0x%llx\n", (unsigned long long)at);
  rt_fatal();
}

/* An integer conversion (d i u o x X, and p): the digits of mag from the host's snprintf with ll or no length; sign,
 * prefix, precision and width here. */
static void c_int(c_out *o, const c_spec *s, int neg, uint64_t mag, char conv, int sign)
{
  char dig[32], pre[3];
  int nd = 0;
  uint64_t npre = 0, zeros = 0, len;
  if (!(s->prec == 0 && mag == 0)) {
    nd = snprintf(dig, sizeof dig, conv == 'o' ? "%llo" : conv == 'x' ? "%llx" : conv == 'X' ? "%llX" : "%llu",
                  (unsigned long long)mag);
    if (nd < 0 || nd >= (int)sizeof dig)
      c_badfmt(o->at);
  }
  if (s->prec >= 0 && (uint64_t)s->prec > (uint64_t)nd)
    zeros = (uint64_t)s->prec - (uint64_t)nd;
  if (conv == 'o' && s->alt && zeros == 0 && (nd == 0 || dig[0] != '0'))
    zeros = 1;
  if (sign) {
    if (neg)
      pre[npre++] = '-';
    else if (s->plus)
      pre[npre++] = '+';
    else if (s->space)
      pre[npre++] = ' ';
  }
  if ((conv == 'x' || conv == 'X') && s->alt && mag != 0) {
    pre[npre++] = '0';
    pre[npre++] = conv;
  }
  len = npre + zeros + (uint64_t)nd;
  if (s->zero && !s->left && s->prec < 0 && s->width > len)
    zeros += s->width - len;
  c_field(o, pre, npre, zeros, dig, (uint64_t)nd, s->width, s->left);
}

/* f F e E g G: infinities and NaNs written here as glibc spells them ("-nan" for a NaN with its sign bit set);
 * the digits of a finite magnitude from the host's snprintf (%f for %F), the sign and padding here. */
#ifndef RT_THREADS
static char c_fbuf[4096];
#endif

static void c_float(c_out *o, const c_spec *s, uint64_t bits, char conv)
{
#ifdef RT_THREADS
  char c_fbuf[4096]; /* (031) each thread's own */
#endif
  char pre[1], f[8];
  uint64_t npre = 0, zeros = 0;
  int upper = conv == 'F' || conv == 'E' || conv == 'G', k = 0, nd;
  if (bits >> 63)
    pre[npre++] = '-';
  else if (s->plus)
    pre[npre++] = '+';
  else if (s->space)
    pre[npre++] = ' ';
  if ((bits & UINT64_C(0x7ff0000000000000)) == UINT64_C(0x7ff0000000000000)) {
    const char *t = (bits & UINT64_C(0x000fffffffffffff)) ? (upper ? "NAN" : "nan") : (upper ? "INF" : "inf");
    c_field(o, pre, npre, 0, t, 3, s->width, s->left);
    return;
  }
  f[k++] = '%';
  if (s->alt)
    f[k++] = '#';
  f[k++] = '.';
  f[k++] = '*';
  f[k++] = conv == 'F' ? 'f' : conv;
  f[k] = 0;
  nd = snprintf(c_fbuf, sizeof c_fbuf, f, (int)(s->prec < 0 ? 6 : s->prec), h_d(bits & ~(UINT64_C(1) << 63)));
  if (nd < 0 || nd >= (int)sizeof c_fbuf)
    c_badfmt(o->at);
  if (s->zero && !s->left && s->width > npre + (uint64_t)nd)
    zeros = s->width - npre - (uint64_t)nd;
  c_field(o, pre, npre, zeros, c_fbuf, (uint64_t)nd, s->width, s->left);
}

enum { L_NONE, L_HH, L_H, L_L, L_LL, L_Z, L_T, L_J };

static void c_format(c_out *o, uint64_t fmt, c_args *a)
{
  uint64_t n = c_strlen(fmt, a->at), i = 0;
  const char *p = (const char *)c_str(fmt);
  while (i < n) {
    uint64_t j = i, w;
    c_spec s = {0, 0, 0, 0, 0, 0, -1};
    int len = L_NONE;
    char conv;
    while (j < n && p[j] != '%')
      j++;
    c_put(o, p + i, j - i);
    if (j >= n)
      break;
    i = j + 1;
    for (;; i++) { /* flags */
      char c = i < n ? p[i] : 0;
      if (c == '-')
        s.left = 1;
      else if (c == '+')
        s.plus = 1;
      else if (c == ' ')
        s.space = 1;
      else if (c == '#')
        s.alt = 1;
      else if (c == '0')
        s.zero = 1;
      else
        break;
    }
    if (i < n && p[i] == '*') { /* width */
      w = (uint32_t)c_arg_gp(a);
      if (w & 0x80000000u) {
        s.left = 1;
        w = UINT64_C(0x100000000) - w;
      }
      s.width = w;
      i++;
    } else {
      while (i < n && p[i] >= '0' && p[i] <= '9') {
        s.width = s.width * 10 + (uint64_t)(p[i++] - '0');
        if (s.width > C_INT_MAX)
          c_badfmt(a->at);
      }
    }
    if (i < n && p[i] == '$') /* positional arguments */
      c_badfmt(a->at);
    if (i < n && p[i] == '.') { /* precision */
      i++;
      if (i < n && p[i] == '*') {
        w = (uint32_t)c_arg_gp(a);
        s.prec = (w & 0x80000000u) ? -1 : (int64_t)w;
        i++;
      } else {
        s.prec = 0;
        while (i < n && p[i] >= '0' && p[i] <= '9') {
          s.prec = s.prec * 10 + (p[i++] - '0');
          if (s.prec > (int64_t)C_INT_MAX)
            c_badfmt(a->at);
        }
      }
    }
    if (i < n && p[i] == 'h') { /* length */
      i++;
      len = L_H;
      if (i < n && p[i] == 'h') {
        i++;
        len = L_HH;
      }
    } else if (i < n && p[i] == 'l') {
      i++;
      len = L_L;
      if (i < n && p[i] == 'l') {
        i++;
        len = L_LL;
      }
    } else if (i < n && (p[i] == 'z' || p[i] == 't' || p[i] == 'j')) {
      len = p[i] == 'z' ? L_Z : p[i] == 't' ? L_T : L_J;
      i++;
    }
    if (i >= n)
      c_badfmt(a->at);
    conv = p[i++];
    switch (conv) {
    case 'd':
    case 'i': {
      uint64_t v = c_arg_gp(a);
      v = len == L_NONE ? g_sxtw(v) : len == L_HH ? g_sext8(v) : len == L_H ? g_sext16(v) : v;
      c_int(o, &s, (int)(v >> 63), (v >> 63) ? UINT64_C(0) - v : v, 'd', 1);
      break;
    }
    case 'u':
    case 'o':
    case 'x':
    case 'X': {
      uint64_t v = c_arg_gp(a);
      v = len == L_NONE ? v & 0xffffffffu : len == L_HH ? v & 0xffu : len == L_H ? v & 0xffffu : v;
      c_int(o, &s, 0, v, conv, 0);
      break;
    }
    case 'p': {
      uint64_t v;
      if (len != L_NONE)
        c_badfmt(a->at);
      v = c_arg_gp(a);
      if (v == 0) {
        c_field(o, "", 0, 0, "(nil)", 5, s.width, s.left);
      } else {
        s.alt = 1; /* glibc: as %#lx, keeping the + and space flags */
        c_int(o, &s, 0, v, 'x', 1);
      }
      break;
    }
    case 'c': {
      unsigned char ch;
      if (len != L_NONE)
        c_badfmt(a->at);
      ch = (unsigned char)(c_arg_gp(a) & 0xff);
      c_field(o, "", 0, 0, &ch, 1, s.width, s.left);
      break;
    }
    case 's': {
      uint64_t v, sl;
      if (len != L_NONE)
        c_badfmt(a->at);
      v = c_arg_gp(a);
      if (v == 0) { /* glibc: "(null)", or nothing when the precision is below 6 */
        if (s.prec < 0 || s.prec >= 6)
          c_field(o, "", 0, 0, "(null)", 6, s.width, s.left);
        else
          c_field(o, "", 0, 0, "", 0, s.width, s.left);
        break;
      }
      sl = s.prec < 0 ? c_strlen(v, a->at) : c_strnlen(v, (uint64_t)s.prec, a->at);
      c_field(o, "", 0, 0, sl ? (const void *)c_str(v) : "", sl, s.width, s.left);
      break;
    }
    case '%':
      c_put(o, "%", 1);
      break;
    case 'f':
    case 'F':
    case 'e':
    case 'E':
    case 'g':
    case 'G':
      if (len != L_NONE && len != L_L)
        c_badfmt(a->at);
      c_float(o, &s, c_arg_fp(a), conv);
      break;
    default:
      c_badfmt(a->at);
    }
  }
}

static uint64_t c_result(uint64_t n)
{
  return n > C_INT_MAX ? UINT64_C(0xffffffff) : n; /* an int in w0; past INT_MAX glibc returns -1 */
}

static void c_args_init(c_args *a, guest_cpu *cpu, unsigned named, uint64_t at)
{
  a->cpu = cpu;
  a->gp = named;
  a->fp = 0;
  a->stack = cpu->sp;
  a->at = at;
}

static void c_printf_to(guest_cpu *cpu, FILE *f, uint64_t fmt, unsigned named, uint64_t at)
{
  c_args a;
  c_out o = {f, NULL, 0, 0, 0, at};
  c_args_init(&a, cpu, named, at);
  C_LOCK(c_io_lock);
  c_format(&o, fmt, &a);
  C_UNLOCK(c_io_lock);
  cpu->x[0] = c_result(o.n);
}

/* The same to a file (041): counted first, so that it writes all or nothing. As in newlib, the result is the error value
 * also when the file's error flag was set before, by an earlier call. */
static void c_printf_file(guest_cpu *cpu, c_file *file, uint64_t fmt, unsigned named, uint64_t at)
{
  c_args a;
  c_out o = {NULL, NULL, 0, 0, 0, at};
  c_args_init(&a, cpu, named, at);
  c_format(&o, fmt, &a);
  if (c_file_reserve(file, o.n) != 0) {
    cpu->x[0] = C_EOF;
    return;
  }
  o.file = file;
  o.n = 0;
  c_args_init(&a, cpu, named, at);
  c_format(&o, fmt, &a);
  cpu->x[0] = c_file_error(file) ? C_EOF : c_result(o.n);
}

void rt_c_printf(guest_cpu *cpu, uint64_t at)
{
  c_printf_to(cpu, stdout, cpu->x[0], 1, at);
}

void rt_c_fprintf(guest_cpu *cpu, uint64_t at)
{
  c_file *file;
  FILE *f = c_stream(cpu->x[0], &file, at);
  if (file)
    c_printf_file(cpu, file, cpu->x[1], 2, at);
  else
    c_printf_to(cpu, f, cpu->x[1], 2, at);
}

void rt_c_snprintf(guest_cpu *cpu, uint64_t at)
{
  uint64_t buf = cpu->x[0], size = cpu->x[1];
  c_args a;
  c_out o = {NULL, NULL, buf, size ? size - 1 : 0, 0, at};
  c_args_init(&a, cpu, 3, at);
  c_format(&o, cpu->x[2], &a);
  if (size)
    *c_ptr(buf + (o.n < size - 1 ? o.n : size - 1), 1, at) = 0;
  cpu->x[0] = c_result(o.n);
}

/* sprintf: the whole output, and its NUL, must fit in the arena. */
void rt_c_sprintf(guest_cpu *cpu, uint64_t at)
{
  uint64_t buf = cpu->x[0];
  c_args a;
  c_out o = {NULL, NULL, buf, UINT64_MAX, 0, at};
  c_args_init(&a, cpu, 2, at);
  c_format(&o, cpu->x[1], &a);
  *c_ptr(buf + o.n, 1, at) = 0;
  cpu->x[0] = c_result(o.n);
}
