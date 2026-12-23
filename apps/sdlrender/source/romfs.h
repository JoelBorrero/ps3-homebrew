/* A program's romfs:/ as a folder on a disk (ticket 039; docs/sdlrender.md, "Files"): what the runtime's file hook
 * (guest.h, rt_sdl_host_file) asks for, read whole. Plain C, without PS3 calls: main.c uses it on the PS3,
 * tests/switch-host/xlat_sdlfiles on the host, and tests/host/romfs_test.c tests it. */
#ifndef SDLRENDER_ROMFS_H
#define SDLRENDER_ROMFS_H

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef ROMFS_MAX
#define ROMFS_MAX (64u << 20) /* the largest file read */
#endif
#define ROMFS_READ (64u << 10) /* the first read's size; the block doubles from there */

/* Whether errno says that there is no such file: nothing there, a file used as a folder, or a folder. */
static int romfs_missing(int error) {
  return error == ENOENT || error == ENOTDIR || error == EISDIR;
}

/* Reads root/path. 1: *data is a malloced block with its *size bytes. 0: there is no such file. -1: another error, or
 * more than ROMFS_MAX bytes. */
static int romfs_load(const char *root, const char *path, uint8_t **data, uint32_t *size) {
  const size_t n = strlen(root) + strlen(path) + 2;
  char *name = malloc(n);
  if (!name) return -1;
  snprintf(name, n, "%s/%s", root, path);
  errno = 0;
  FILE *f = fopen(name, "rb");
  int error = errno;
  free(name);
  if (!f) return romfs_missing(error) ? 0 : -1;
  size_t used = 0, room = ROMFS_READ;
  uint8_t *block = malloc(room);
  while (block) {
    errno = 0;
    const size_t got = fread(block + used, 1, room - used, f);
    error = errno;
    used += got;
    if (used > ROMFS_MAX) break;
    if (!got) {
      if (ferror(f)) { /* a folder opens on some systems, and fails here */
        fclose(f);
        free(block);
        return romfs_missing(error) ? 0 : -1;
      }
      fclose(f);
      uint8_t *whole = realloc(block, used ? used : 1); /* gives back what doubling took too much */
      *data = whole ? whole : block;
      *size = (uint32_t)used;
      return 1;
    }
    if (used < room) continue;
    room = room < ROMFS_MAX ? room * 2 : (size_t)ROMFS_MAX + ROMFS_READ; /* past the limit: is there more? */
    uint8_t *more = realloc(block, room);
    if (!more) break;
    block = more;
  }
  fclose(f);
  free(block);
  return -1;
}

#endif
