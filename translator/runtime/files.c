/* files.c: a libnx program's files (ticket 041; docs/translator.md, "Files (041)"): newlib's fopen family by symbol, and
 * the layer under it, which SDL's streams (sdl.c) use too. Included by runtime.c right after libc.c, so it shares their
 * includes and static helpers; it has no includes of its own.
 *
 * A file is held whole in host memory while it is open. What a program writes changes that memory; the host hook
 * rt_host_save_store saves the whole file at fclose, at fflush and at the program's end (c_exit_status), never after a stop
 * with an error (rt_fatal). Files are read through rt_host_save_load, and those of romfs:/ (039) through rt_sdl_host_file.
 * Unless RT_HOST_SAVES is defined the three save hooks are defined here: saved files stay in host memory until the program
 * ends.
 *
 * A guest FILE is a zeroed block of newlib's size that holds nothing but its flags: feof, ferror and clearerr are inline in
 * the program and read and write them there, 16 bits, little-endian. Bytes of files are never swapped.
 *
 * Only --nx-map programs call these wrappers, and those have no guest threads here: nothing is locked. */

#define C_FILE_MAX (UINT64_C(64) << 20) /* the largest file */
#define C_FILE_SIZE 184                 /* sizeof(FILE) */
#define C_FILE_FLAGS 16                 /* offset of _flags in it */
#define C_FILE_EOF 0x20u                /* in _flags: end of file */
#define C_FILE_ERROR 0x40u              /* in _flags: an error */
#define C_FILES_REST 64                 /* a closed FILE's block rests until this many more were closed */
#define C_REENT_SIZE 576                /* sizeof(struct _reent) */
#define C_REENT_STDIN 8                 /* offset of _stdin in it; _stdout and _stderr follow */
#define C_PATH_MAX 255                  /* the longest path asked of the host */
#define C_PATH_NEW ".ps3new"            /* what the host's store puts after a name (apps/sdlrender/source/saves.h) */
#define C_PATH_OLD ".ps3old"
#define C_PATH_SUFFIX (sizeof C_PATH_NEW - 1)
#define C_PATH_PART (255 - C_PATH_SUFFIX) /* the longest part of a path */

/* An open file; or (039) one of SDL's streams over the program's memory, which sdl.c makes and which is on no list. */
struct c_file {
  int type;        /* sdl.c's: which kind of stream this is */
  uint8_t *data;   /* a file's bytes, in host memory; NULL for a memory stream, and for an empty file not written yet */
  uint64_t mem;    /* the guest address of a memory stream's; else 0 */
  uint64_t size;
  uint64_t pos;    /* past size only in a file */
  uint64_t room;   /* how many bytes data has room for */
  char *path;      /* in the save folder; NULL for a file of romfs:/ */
  int reads, writes, appends;
  int changed;     /* not saved yet */
  uint64_t guest;  /* its FILE; 0 for one of SDL's streams, whose flags nobody can ask for */
  struct c_file *next;
};

static c_file *c_files; /* the open ones, the first opened first */

_Noreturn static void c_unsupported(const char *name, const char *what, uint64_t at)
{
  fprintf(stderr, "recomp: %s: %s is not supported (call at 0x%llx)\n", name, what, (unsigned long long)at);
  rt_fatal();
}

static void *c_zeroed(size_t n, const char *name, uint64_t at)
{
  void *p = calloc(1, n);
  if (!p) {
    fprintf(stderr, "recomp: %s: out of host memory (call at 0x%llx)\n", name, (unsigned long long)at);
    rt_fatal();
  }
  return p;
}

/* A zeroed guest heap block of n bytes that the guest cannot free. */
static uint64_t c_guest_alloc(uint64_t n, const char *name, uint64_t at)
{
  const uint64_t a = c_alloc(n, at);
  if (!a) {
    fprintf(stderr, "recomp: %s: out of guest heap for %llu bytes (call at 0x%llx)\n", name, (unsigned long long)n,
            (unsigned long long)at);
    rt_fatal();
  }
  c_own(a, at);
  memset(c_ptr(a, n, at), 0, (size_t)n);
  return a;
}

/* ---- The default host: saved files in memory, until the program ends */

#ifndef RT_HOST_SAVES
typedef struct c_saved {
  struct c_saved *next;
  char *path;
  uint8_t *data;
  uint32_t size;
} c_saved;

static c_saved *c_saves;

/* The link that points to the file of that path, or to the list's end. */
static c_saved **c_saved_at(const char *path)
{
  c_saved **s = &c_saves;
  while (*s && strcmp((*s)->path, path) != 0)
    s = &(*s)->next;
  return s;
}

int rt_host_save_load(const char *path, uint8_t **data, uint32_t *size)
{
  const c_saved *s = *c_saved_at(path);
  if (!s)
    return 0;
  *data = malloc(s->size ? s->size : 1);
  if (!*data)
    return -1;
  memcpy(*data, s->data, s->size);
  *size = s->size;
  return 1;
}

int rt_host_save_store(const char *path, const uint8_t *data, uint32_t size)
{
  c_saved **at = c_saved_at(path), *s = *at;
  uint8_t *copy = malloc(size ? size : 1);
  if (!copy)
    return -1;
  memcpy(copy, data, size);
  if (!s) {
    s = calloc(1, sizeof *s);
    if (s)
      s->path = malloc(strlen(path) + 1);
    if (!s || !s->path) {
      free(s);
      free(copy);
      return -1;
    }
    strcpy(s->path, path);
    *at = s;
  }
  free(s->data);
  s->data = copy;
  s->size = size;
  return 0;
}

int rt_host_save_remove(const char *path)
{
  c_saved **at = c_saved_at(path), *s = *at;
  if (!s)
    return -1;
  *at = s->next;
  free(s->path);
  free(s->data);
  free(s);
  return 0;
}
#endif

/* ---- Paths */

static int nx_romfs_mounted; /* (039) whether romfs: can be opened: nx.c's romfsMountSelf and romfsUnmount */

/* Joins the parts of what follows a path's device (docs/translator.md, "Files (041)", "Paths", and "SDL2 files and images
 * (039)", "Paths"). Returns 0 when it names no file. An empty part names none in romfs:/, and is skipped with skip_empty.
 * joined has room for n + 1 bytes. */
static int c_path_join(const uint8_t *path, uint64_t n, int skip_empty, char *joined)
{
  uint64_t i = n && path[0] == '/' ? 1 : 0;
  size_t len = 0;
  while (skip_empty && n && path[n - 1] == '/')
    n--;
  for (;;) {
    uint64_t end = i;
    while (end < n && path[end] != '/')
      end++;
    const size_t part = end > i ? (size_t)(end - i) : 0;
    const int dot = part == 1 && path[i] == '.', up = part == 2 && path[i] == '.' && path[i + 1] == '.';
    const int last = end >= n;
    if ((!part && (last || !skip_empty)) || (last && (dot || up)))
      return 0;
    if (up) { /* drops the part before it, and its slash */
      while (len && joined[len - 1] != '/')
        len--;
      if (len)
        len--;
    } else if (part && !dot) {
      if (len)
        joined[len++] = '/';
      memcpy(joined + len, path + i, part);
      len += part;
    }
    if (last)
      break;
    i = end + 1;
  }
  joined[len] = 0;
  return 1;
}

/* Stops at a part of a joined path that the host's store cannot use: one of its own names, or one too long to put a suffix
 * after. */
static void c_path_check(const char *joined, const char *name, uint64_t at)
{
  for (const char *p = joined;;) {
    const size_t part = strcspn(p, "/");
    if (part >= C_PATH_SUFFIX && (!strncmp(p + part - C_PATH_SUFFIX, C_PATH_NEW, C_PATH_SUFFIX) ||
                                  !strncmp(p + part - C_PATH_SUFFIX, C_PATH_OLD, C_PATH_SUFFIX)))
      c_unsupported(name, "a name that ends in " C_PATH_NEW " or " C_PATH_OLD, at);
    if (part > C_PATH_PART)
      c_unsupported(name, "a name over 248 bytes", at);
    if (!p[part])
      return;
    p += part + 1;
  }
}

/* What a guest path names, a file of the save folder or of romfs:/ (which cannot be written), and its joined path, in host
 * memory that the caller frees; or C_PATH_NONE and nothing to free. */
enum { C_PATH_NONE, C_PATH_SAVE, C_PATH_ROMFS };

static int c_path(uint64_t file, int writes, char **joined, const char *name, uint64_t at)
{
  const uint64_t n = c_strlen(file, at);
  const uint8_t *path = c_str(file), *colon = n ? memchr(path, ':', (size_t)n) : NULL;
  const uint64_t skip = colon ? (uint64_t)(colon - path) + 1 : 0;
  const int romfs = skip == 6 && !memcmp(path, "romfs", 5);
  if (romfs ? writes || !nx_romfs_mounted : colon && (skip != 5 || memcmp(path, "sdmc", 4) != 0))
    return C_PATH_NONE;
  *joined = c_zeroed((size_t)(n - skip) + 1, name, at);
  if (!c_path_join(path + skip, n - skip, !romfs, *joined)) {
    free(*joined);
    return C_PATH_NONE;
  }
  if (strlen(*joined) > C_PATH_MAX)
    c_unsupported(name, "a path over 255 bytes", at);
  if (!romfs)
    c_path_check(*joined, name, at);
  return romfs ? C_PATH_ROMFS : C_PATH_SAVE;
}

/* The open file of a path in the save folder, or NULL. */
static c_file *c_file_named(const char *path)
{
  c_file *f = c_files;
  while (f && (!f->path || strcmp(f->path, path) != 0))
    f = f->next;
  return f;
}

/* ---- The files, for FILEs and SDL's streams alike */

static void c_file_set(const c_file *f, unsigned flags, unsigned mask)
{
  if (f->guest)
    g_st16(f->guest + C_FILE_FLAGS, (g_ld16(f->guest + C_FILE_FLAGS, 0) & ~mask) | flags, 0);
}

static int c_file_error(const c_file *f)
{
  return f->guest && (g_ld16(f->guest + C_FILE_FLAGS, 0) & C_FILE_ERROR);
}

/* The file at a guest path, opened as newlib's __sflags reads the mode, or NULL. */
static c_file *c_file_open(uint64_t file, const char *mode, const char *name, uint64_t at)
{
  const char how = mode[0];
  if (how != 'r' && how != 'w' && how != 'a')
    return NULL;
  const int plus = strchr(mode, '+') != NULL, writes = how != 'r' || plus;
  const int fresh = how != 'r' && strchr(mode, 'x'); /* only if the file is not there */
  char *path;
  uint8_t *data = NULL;
  uint32_t size = 0;
  int got = 0;
  const int kind = c_path(file, writes, &path, name, at);
  if (kind == C_PATH_NONE)
    return NULL;
  if (kind == C_PATH_ROMFS) {
    got = rt_sdl_host_file(path, &data, &size);
  } else {
    const c_file *open = c_file_named(path);
    if (open && (writes || open->writes)) {
      fprintf(stderr, "recomp: %s: %s is open already, and only files that are read can be opened twice (call at 0x%llx)\n",
              name, path, (unsigned long long)at);
      rt_fatal();
    }
    if (how != 'w' || fresh)
      got = rt_host_save_load(path, &data, &size);
  }
  if ((fresh && got) || (how == 'r' && !got)) {
    if (!got)
      c_set_errno(GUEST_ENOENT); /* (051) */
    if (got > 0)
      free(data);
    free(path);
    return NULL;
  }
  if (got < 0) {
    fprintf(stderr, "recomp: %s: %s%s cannot be read, is over 64 MiB or does not fit in memory (call at 0x%llx)\n", name,
            kind == C_PATH_ROMFS ? "romfs:/" : "", path, (unsigned long long)at);
    rt_fatal();
  }
  c_file *f = c_zeroed(sizeof *f, name, at), **end = &c_files;
  f->data = data;
  f->size = f->room = size;
  f->pos = how == 'a' ? size : 0;
  f->reads = how == 'r' || plus;
  f->writes = writes;
  f->appends = how == 'a';
  f->changed = how == 'w' || !got; /* cut or created */
  if (kind == C_PATH_SAVE)
    f->path = path;
  else
    free(path);
  while (*end)
    end = &(*end)->next;
  *end = f;
  return f;
}

/* Saves a changed file. 0, or -1 with the error flag: it stays changed, and the next flush or the close tries again. */
static int c_file_flush(c_file *f)
{
  if (!f->changed)
    return 0;
  if (rt_host_save_store(f->path, f->data ? f->data : (const uint8_t *)"", (uint32_t)f->size) != 0) {
    c_file_set(f, C_FILE_ERROR, 0);
    return -1;
  }
  f->changed = 0;
  return 0;
}

/* Saves every changed file; -1 if one of them could not be. */
static int c_files_flush(void)
{
  int result = 0;
  for (c_file *f = c_files; f; f = f->next)
    if (c_file_flush(f) != 0)
      result = -1;
  return result;
}

/* Saves and closes a file; it is closed too when the save fails. */
static int c_file_close(c_file *f)
{
  const int result = c_file_flush(f);
  c_file **at = &c_files;
  while (*at != f)
    at = &(*at)->next;
  *at = f->next;
  free(f->path);
  free(f->data);
  free(f);
  return result;
}

/* Whether a read can start: not at a known end of file, and not in a file open for writing only, which sets the error
 * flag. */
static int c_file_readable(const c_file *f)
{
  if (f->guest && (g_ld16(f->guest + C_FILE_FLAGS, 0) & C_FILE_EOF))
    return 0;
  if (!f->reads)
    c_file_set(f, C_FILE_ERROR, 0);
  return f->reads;
}

/* Copies the next n bytes to guest memory, or as many as there are, and moves on; returns how many. Fewer than n is the end
 * of the file. */
static uint64_t c_file_read(c_file *f, uint64_t to, uint64_t n, uint64_t at)
{
  if (!n || !c_file_readable(f))
    return 0;
  const uint64_t left = f->pos < f->size ? f->size - f->pos : 0, k = n < left ? n : left;
  if (k)
    memcpy(c_ptr(to, k, at), f->data + f->pos, (size_t)k);
  if (k < n)
    c_file_set(f, C_FILE_EOF, 0);
  f->pos += k;
  return k;
}

/* Starts a write of n bytes: makes room for them. -1, with the error flag, in a file open for reading only, past the
 * largest file's size or without host memory. */
static int c_file_reserve(c_file *f, uint64_t n)
{
  const uint64_t to = f->appends ? f->size : f->pos;
  if (f->writes) {
    c_file_set(f, 0, C_FILE_EOF);
    if (!n)
      return 0;
    if (to <= C_FILE_MAX && n <= C_FILE_MAX - to) {
      const uint64_t need = to + n;
      if (need <= f->room)
        return 0;
      uint64_t room = f->room < 2048 ? 4096 : f->room * 2; /* doubles, so many small writes stay cheap */
      if (room > C_FILE_MAX)
        room = C_FILE_MAX;
      if (room < need)
        room = need;
      uint8_t *data = realloc(f->data, (size_t)room);
      if (!data)
        data = realloc(f->data, (size_t)(room = need));
      if (data) {
        f->data = data;
        f->room = room;
        return 0;
      }
    }
  }
  c_file_set(f, C_FILE_ERROR, 0);
  return -1;
}

/* Writes n bytes (1 or more) at the position, or at the end of a file open for appending. All, or none and -1. */
static int c_file_write(c_file *f, const void *s, uint64_t n)
{
  if (c_file_reserve(f, n) != 0)
    return -1;
  const uint64_t to = f->appends ? f->size : f->pos;
  if (to > f->size) /* a seek went past the end */
    memset(f->data + f->size, 0, (size_t)(to - f->size));
  memcpy(f->data + to, s, (size_t)n);
  f->pos = to + n;
  if (f->pos > f->size)
    f->size = f->pos;
  f->changed = 1;
  return 0;
}

/* Moves a file; returns the new position, which may be past the end, or -1 and stays: before the start, beyond 63 bits,
 * another whence. */
static int64_t c_file_seek(c_file *f, int64_t offset, int32_t whence)
{
  if (whence < 0 || whence > 2)
    return -1;
  const int64_t base = whence == 0 ? 0 : (int64_t)(whence == 1 ? f->pos : f->size);
  if (offset > INT64_MAX - base || base + offset < 0) /* base is 0 or more */
    return -1;
  c_file_set(f, 0, C_FILE_EOF);
  f->pos = (uint64_t)(base + offset);
  return base + offset;
}

/* ---- The FILEs */

static c_file *c_file_find(uint64_t guest)
{
  c_file *f = c_files;
  while (f && (!guest || f->guest != guest))
    f = f->next;
  return f;
}

/* The file behind a FILE pointer; the other streams stop. */
static c_file *c_file_get(uint64_t guest, const char *name, uint64_t at)
{
  c_file *f;
  if (c_stream(guest, &f, at))
    c_unsupported(name, "stdout or stderr", at);
  return f;
}

/* struct _reent *__getreent(void): a zeroed block with the three streams' addresses, which stdin, stdout and stderr read.
 * Nothing works on stdin. */
void rt_c_getreent(guest_cpu *cpu, uint64_t at)
{
  static uint64_t reent;
  if (!reent) {
    const uint64_t streams = (C_REENT_SIZE + 15) / 16 * 16, size = (C_FILE_SIZE + 15) / 16 * 16;
    reent = c_guest_alloc(streams + 3 * size, "__getreent", at);
    for (unsigned i = 0; i < 3; i++)
      g_st64(reent + C_REENT_STDIN + 8 * i, reent + streams + size * i, at);
    c_reent_stdout = reent + streams + size;
    c_reent_stderr = c_reent_stdout + size;
  }
  cpu->x[0] = reent;
}

/* FILE *fopen(const char *file, const char *mode) */
void rt_c_fopen(guest_cpu *cpu, uint64_t at)
{
  c_strlen(cpu->x[1], at);
  c_file *f = c_file_open(cpu->x[0], (const char *)c_str(cpu->x[1]), "fopen", at);
  if (f)
    f->guest = c_guest_alloc(C_FILE_SIZE, "fopen", at);
  cpu->x[0] = f ? f->guest : 0;
}

/* int fclose(FILE *fp) */
void rt_c_fclose(guest_cpu *cpu, uint64_t at)
{
  static uint64_t resting[C_FILES_REST]; /* the last closed FILEs' blocks: using one stops, as it is not a new file's */
  static unsigned closed;
  const uint64_t guest = cpu->x[0];
  cpu->x[0] = 0;
  if (!guest)
    return;
  if (c_file_close(c_file_get(guest, "fclose", at)) != 0)
    cpu->x[0] = C_EOF;
  uint64_t *rest = &resting[closed++ % C_FILES_REST];
  if (*rest)
    c_release_owned(*rest, at);
  *rest = guest;
}

/* size_t fread(void *ptr, size_t size, size_t n, FILE *fp): the whole items read; the bytes of a last one cut short are
 * copied too. */
void rt_c_fread(guest_cpu *cpu, uint64_t at)
{
  const uint64_t to = cpu->x[0], size = cpu->x[1], n = cpu->x[2];
  c_file *f = c_file_get(cpu->x[3], "fread", at);
  if (size && n > UINT64_MAX / size)
    rt_bad_address(to, at);
  cpu->x[0] = size ? c_file_read(f, to, size * n, at) / size : 0;
}

/* char *fgets(char *s, int n, FILE *fp) */
void rt_c_fgets(guest_cpu *cpu, uint64_t at)
{
  const uint64_t to = cpu->x[0];
  const int32_t n = (int32_t)(uint32_t)cpu->x[1];
  c_file *f = c_file_get(cpu->x[2], "fgets", at);
  cpu->x[0] = 0;
  if (n < 2 || !c_file_readable(f))
    return;
  const uint64_t most = (uint64_t)n - 1, left = f->pos < f->size ? f->size - f->pos : 0;
  uint64_t k = most < left ? most : left;
  const uint8_t *from = f->data + (k ? f->pos : 0), *newline = k ? memchr(from, '\n', (size_t)k) : NULL;
  if (newline)
    k = (uint64_t)(newline - from) + 1;
  else if (k < most)
    c_file_set(f, C_FILE_EOF, 0);
  if (!k)
    return;
  uint8_t *line = c_ptr(to, k + 1, at);
  memcpy(line, from, (size_t)k);
  line[k] = 0;
  f->pos += k;
  cpu->x[0] = to;
}

static void c_getc(guest_cpu *cpu, const char *name, uint64_t at)
{
  c_file *f = c_file_get(cpu->x[0], name, at);
  cpu->x[0] = C_EOF;
  if (!c_file_readable(f))
    return;
  if (f->pos < f->size)
    cpu->x[0] = f->data[f->pos++];
  else
    c_file_set(f, C_FILE_EOF, 0);
}

/* int fgetc(FILE *fp), and getc, a function too in newlib's C interface. */
void rt_c_fgetc(guest_cpu *cpu, uint64_t at)
{
  c_getc(cpu, "fgetc", at);
}

void rt_c_getc(guest_cpu *cpu, uint64_t at)
{
  c_getc(cpu, "getc", at);
}

/* int fseek(FILE *fp, long offset, int whence) */
void rt_c_fseek(guest_cpu *cpu, uint64_t at)
{
  c_file *f = c_file_get(cpu->x[0], "fseek", at);
  cpu->x[0] = c_file_seek(f, (int64_t)cpu->x[1], (int32_t)(uint32_t)cpu->x[2]) < 0 ? C_EOF : 0;
}

/* long ftell(FILE *fp) */
void rt_c_ftell(guest_cpu *cpu, uint64_t at)
{
  cpu->x[0] = c_file_get(cpu->x[0], "ftell", at)->pos;
}

/* void rewind(FILE *fp): the start, and no flags. */
void rt_c_rewind(guest_cpu *cpu, uint64_t at)
{
  c_file *f = c_file_get(cpu->x[0], "rewind", at);
  c_file_seek(f, 0, 0);
  c_file_set(f, 0, C_FILE_ERROR);
}

/* int remove(const char *file): a saved file, which is not open. */
void rt_c_remove(guest_cpu *cpu, uint64_t at)
{
  char *path;
  const int kind = c_path(cpu->x[0], 1, &path, "remove", at);
  cpu->x[0] = C_EOF;
  if (kind == C_PATH_NONE)
    return;
  if (c_file_named(path)) {
    fprintf(stderr, "recomp: remove: %s is open (call at 0x%llx)\n", path, (unsigned long long)at);
    rt_fatal();
  }
  if (rt_host_save_remove(path) == 0)
    cpu->x[0] = 0;
  free(path);
}
