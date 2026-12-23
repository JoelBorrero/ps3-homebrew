/* The files a program saves, in a folder on a disk (ticket 041; docs/sdlrender.md, "Saved files"): what the runtime's save
 * hooks (guest.h, rt_host_save_load, _store and _remove) ask for. Plain C, without PS3 calls: main.c uses it on the PS3,
 * tests/switch-host/xlat_sdlsave and xlat_starfall_boss on the host, and tests/host/saves_test.c tests it on both.
 *
 * Stopping the program at any point of a save leaves the whole old file or the whole new one. PSL1GHT's rename does not
 * replace a file in RPCS3 (EEXIST), so the old file is moved away first, and never deleted before the new one has its name:
 * 1. the new file is written whole as x.ps3new;
 * 2. x, if it is there, becomes x.ps3old (an older x.ps3old is deleted just before);
 * 3. x.ps3new becomes x;
 * 4. x.ps3old is deleted.
 * A read takes x, or x.ps3old when x is missing, which only a stop between 2 and 3 leaves; never x.ps3new. */
#ifndef SDLRENDER_SAVES_H
#define SDLRENDER_SAVES_H

#include <sys/stat.h>
#include <unistd.h>

#include "romfs.h"

#define SAVES_NEW ".ps3new" /* the runtime refuses names that end in these */
#define SAVES_OLD ".ps3old"
#define SAVES_PART (255 - (sizeof SAVES_NEW - 1)) /* the longest part of a path: RPCS3 ends the program at 256 bytes */

/* The calls that change the disk. A test replaces them, to fail or to stop at any one (tests/host/saves_test.c). */
#ifndef SAVES_RENAME
#define SAVES_RENAME rename
#define SAVES_UNLINK unlink /* never remove, which deletes an empty folder on some systems */
#define SAVES_MKDIR mkdir
#define SAVES_FOPEN fopen
#define SAVES_FWRITE fwrite
#define SAVES_FFLUSH fflush
#define SAVES_FSYNC fsync
#define SAVES_FCLOSE fclose
#endif

int fileno(FILE *f); /* the PS3's stdio.h hides it in -std=c11 */

/* The names on the disk of a program's file. */
typedef struct {
  char *x, *new_, *old;
  size_t root; /* the length of the save folder's own name in them */
} saves_names;

/* 0 if a part of the path is too long, or there is no memory. */
static int saves_name(saves_names *n, const char *root, const char *path) {
  size_t part = 0;
  for (const char *p = path; *p; p++) {
    part = *p == '/' ? 0 : part + 1;
    if (part > SAVES_PART) return 0;
  }
  const size_t size = strlen(root) + strlen(path) + 2, longer = size + sizeof SAVES_NEW - 1;
  n->x = malloc(size + 2 * longer);
  if (!n->x) return 0;
  n->new_ = n->x + size;
  n->old = n->new_ + longer;
  n->root = strlen(root);
  snprintf(n->x, size, "%s/%s", root, path);
  snprintf(n->new_, longer, "%s" SAVES_NEW, n->x);
  snprintf(n->old, longer, "%s" SAVES_OLD, n->x);
  return 1;
}

/* What is there under a name. */
enum { SAVES_ERROR = -1, SAVES_NOTHING, SAVES_FILE, SAVES_OTHER };

static int saves_kind(const char *name) {
  struct stat s;
  errno = 0;
  if (stat(name, &s) == 0) return S_ISREG(s.st_mode) ? SAVES_FILE : SAVES_OTHER;
  return errno == ENOENT || errno == ENOTDIR ? SAVES_NOTHING : SAVES_ERROR;
}

/* Deletes a file if it is there. 0, or -1. */
static int saves_delete(const char *name) {
  const int kind = saves_kind(name);
  if (kind == SAVES_NOTHING) return 0;
  return kind == SAVES_ERROR || SAVES_UNLINK(name) != 0 ? -1 : 0;
}

/* Makes the save folder and those of the path, whichever are missing. A failure shows when the file is written. */
static void saves_folders(saves_names *n) {
  for (char *p = n->new_ + n->root; p; p = strchr(p + 1, '/')) {
    *p = 0;
    if (saves_kind(n->new_) == SAVES_NOTHING) SAVES_MKDIR(n->new_, 0777);
    *p = '/';
  }
}

static int saves_write(const char *name, const uint8_t *data, uint32_t size) {
  FILE *f = SAVES_FOPEN(name, "wb");
  if (!f) return -1;
  int ok = !size || SAVES_FWRITE(data, 1, size, f) == size;
  ok = ok && SAVES_FFLUSH(f) == 0;
  ok = ok && SAVES_FSYNC(fileno(f)) == 0;
  return SAVES_FCLOSE(f) == 0 && ok ? 0 : -1;
}

static int saves_replace(saves_names *n, const uint8_t *data, uint32_t size) {
  const int x = saves_kind(n->x), new_ = saves_kind(n->new_), old = saves_kind(n->old);
  if (x < 0 || new_ < 0 || old < 0 || x == SAVES_OTHER || new_ == SAVES_OTHER || old == SAVES_OTHER) return -1;
  saves_folders(n);
  if (saves_delete(n->new_) != 0) return -1;
  int moved = 0;
  if (saves_write(n->new_, data, size) == 0 && (x == SAVES_NOTHING || saves_delete(n->old) == 0)) {
    moved = x == SAVES_FILE && SAVES_RENAME(n->x, n->old) == 0;
    if ((x == SAVES_NOTHING || moved) && SAVES_RENAME(n->new_, n->x) == 0) {
      saves_delete(n->old); /* if this fails the save is good, and the next one deletes it */
      return 0;
    }
  }
  if (moved) SAVES_RENAME(n->old, n->x); /* if this fails too, x.ps3old is what is read */
  saves_delete(n->new_);
  return -1;
}

/* Saves root/path. 0; or -1, and the file is as it was. */
static int saves_store(const char *root, const char *path, const uint8_t *data, uint32_t size) {
  saves_names n;
  if (!saves_name(&n, root, path)) return -1;
  const int rc = saves_replace(&n, data, size);
  free(n.x);
  return rc;
}

/* Reads root/path; romfs_load's results. */
static int saves_load(const char *root, const char *path, uint8_t **data, uint32_t *size) {
  saves_names n;
  if (!saves_name(&n, root, path)) return -1;
  const char *name = saves_kind(n.x) == SAVES_NOTHING ? n.old : n.x;
  const int rc = romfs_load(root, name + n.root + 1, data, size);
  free(n.x);
  return rc;
}

/* Deletes root/path. 0; or -1 when it is not there, or something of it could not be deleted. In this order, so that neither
 * a stop nor a failure brings an older file back. */
static int saves_remove(const char *root, const char *path) {
  saves_names n;
  if (!saves_name(&n, root, path)) return -1;
  const int there = saves_kind(n.x) != SAVES_NOTHING || saves_kind(n.old) != SAVES_NOTHING;
  const int rc = saves_delete(n.new_) || saves_delete(n.old) || saves_delete(n.x) || !there ? -1 : 0;
  free(n.x);
  return rc;
}

#endif
