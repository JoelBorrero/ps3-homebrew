/* Kart Racer's packs on the PS3; see packs.h and docs/packs.md. */
#include "packs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <ppu-types.h>

#include <rsx/rsx.h>
#include <sys/file.h>

#include "video.h" /* engine/ps3/video.h */

#define FOLDERS_MAX 256 /* KPAK folders looked at in one listing */
#define FOLDER_NAME_MAX 15

struct kart_driver packs_drivers[PACKS_DRIVERS_MAX];
int packs_driver_count;
struct kart_pack_info packs_list[PACKS_MAX];
int packs_count;

static int rsx_copy(const void *src, uint32_t size, uint32_t *offset) {
  void *dst = rsxMemalign(128, size);
  if (dst == NULL) return -1;
  memcpy(dst, src, size);
  return rsxAddressToOffset(dst, offset) == 0 ? 0 : -1;
}

static int upload_texture(const asset_tex *t, struct kart_texture *out) {
  out->width = t->width;
  out->height = t->height;
  return rsx_copy(t->texels, t->pitch * t->height, &out->offset);
}

/* Copies a checked pack's drivers into RSX memory and adds the pack to packs_list. Drivers that share a mesh or a
 * texture entry share one copy. Returns 0, or -1 (out of RSX memory; nothing is added). */
static int add_pack(const struct pack *pk, const char *folder) {
  const int first = packs_driver_count;
  if (packs_count >= PACKS_MAX || first + pk->drivers > PACKS_DRIVERS_MAX) return -1;
  for (int n = 0; n < pk->drivers; n++) {
    const struct pack_driver *src = &pk->driver[n];
    struct kart_driver *d = &packs_drivers[first + n];
    int shared_mesh = -1, shared_tex = -1, shared_face = -1;
    for (int k = 0; k < n; k++) {
      if (pk->driver[k].mesh.vertices == src->mesh.vertices) shared_mesh = k;
      if (pk->driver[k].texture.texels == src->texture.texels) shared_tex = k;
      if (pk->driver[k].portrait.texels == src->portrait.texels) shared_face = k;
    }
    memcpy(d->name, src->name, sizeof d->name);
    d->rgb = src->color;
    d->color[0] = (float)((src->color >> 16) & 0xFF) / 255.0f;
    d->color[1] = (float)((src->color >> 8) & 0xFF) / 255.0f;
    d->color[2] = (float)(src->color & 0xFF) / 255.0f;
    d->color[3] = 1.0f;
    d->pack = packs_count;
    if (shared_mesh >= 0) {
      const struct kart_driver *o = &packs_drivers[first + shared_mesh];
      d->vertex_offset = o->vertex_offset;
      d->index_offset = o->index_offset;
      d->index_count = o->index_count;
    } else {
      const uint32_t vbytes = src->mesh.vertex_count * 32, ibytes = src->mesh.index_count * 2;
      u8 *block = (u8 *)rsxMemalign(128, vbytes + ibytes);
      if (block == NULL) return -1;
      memcpy(block, src->mesh.vertices, vbytes);
      memcpy(block + vbytes, src->mesh.indices, ibytes);
      if (rsxAddressToOffset(block, &d->vertex_offset) != 0 || rsxAddressToOffset(block + vbytes, &d->index_offset) != 0)
        return -1;
      d->index_count = src->mesh.index_count;
    }
    if (shared_tex >= 0) d->texture = packs_drivers[first + shared_tex].texture;
    else if (upload_texture(&src->texture, &d->texture) != 0) return -1;
    if (shared_face >= 0) d->portrait = packs_drivers[first + shared_face].portrait;
    else if (upload_texture(&src->portrait, &d->portrait) != 0) return -1;
  }
  struct kart_pack_info *info = &packs_list[packs_count];
  memcpy(info->name, pk->name, sizeof info->name);
  snprintf(info->folder, sizeof info->folder, "%s", folder);
  info->first = first;
  info->count = pk->drivers;
  packs_driver_count += pk->drivers;
  packs_count++;
  return 0;
}

int packs_load_default(const void *data, uint32_t size) {
  struct pack pk;
  const int rc = pack_open(data, size, &pk);
  if (rc != PACK_OK) {
    printf("kart: error the built-in pack does not open: %s\n", pack_error_text(rc));
    return -1;
  }
  if (add_pack(&pk, "built-in") != 0) {
    printf("kart: error out of RSX memory for the built-in pack\n");
    return -1;
  }
  rsxInvalidateTextureCache(video_context(), GCM_INVALIDATE_TEXTURE);
  return 0;
}

static void skipped(const char *folder, const char *why) {
  printf("kart: pack %s skipped: %s\n", folder, why);
}

/* Reads PACKS_ROOT/<folder>/USRDIR/pack.kpk into a malloc buffer (the size checked before reading). Returns the
 * buffer, or NULL with *why set. */
static uint8_t *read_pack(const char *folder, uint32_t *size, const char **why) {
  char path[96];
  sysFSStat st;
  s32 fd;
  snprintf(path, sizeof path, "%s/%.15s/USRDIR/pack.kpk", PACKS_ROOT, folder);
  if (sysLv2FsStat(path, &st) != 0) {
    *why = "no pack.kpk";
    return NULL;
  }
  if (st.st_size == 0) {
    *why = "empty file";
    return NULL;
  }
  if (st.st_size > PACK_MAX_SIZE) {
    *why = "over 2 MiB";
    return NULL;
  }
  if (sysLv2FsOpen(path, SYS_O_RDONLY, &fd, 0, NULL, 0) != 0) {
    *why = "cannot open pack.kpk";
    return NULL;
  }
  uint8_t *buf = (uint8_t *)malloc((size_t)st.st_size);
  uint64_t done = 0;
  while (buf != NULL && done < st.st_size) {
    u64 got = 0;
    if (sysLv2FsRead(fd, buf + done, st.st_size - done, &got) != 0 || got == 0) break;
    done += got;
  }
  sysLv2FsClose(fd);
  if (buf == NULL) {
    *why = "out of memory";
    return NULL;
  }
  if (done != st.st_size) {
    free(buf);
    *why = "read error";
    return NULL;
  }
  *size = (uint32_t)st.st_size;
  return buf;
}

static int by_name(const void *a, const void *b) { return strcmp((const char *)a, (const char *)b); }

void packs_scan(void) {
  static char folders[FOLDERS_MAX][FOLDER_NAME_MAX + 1];
  int count = 0;
  s32 dir;
  const s32 rc = sysLv2FsOpenDir(PACKS_ROOT, &dir);
  if (rc != 0) {
    printf("kart: cannot list %s (%08x)\n", PACKS_ROOT, (unsigned)rc);
    return;
  }
  for (;;) {
    sysFSDirent e;
    u64 got = 0;
    if (sysLv2FsReadDir(dir, &e, &got) != 0 || got == 0) break;
    /* The listing may return "." twice; only names starting with KPAK are packs. */
    if (strncmp(e.d_name, "KPAK", 4) != 0) continue;
    if (strlen(e.d_name) > FOLDER_NAME_MAX) {
      printf("kart: pack %.15s... skipped: folder name over %d characters\n", e.d_name, FOLDER_NAME_MAX);
      continue;
    }
    if (count < FOLDERS_MAX) snprintf(folders[count++], FOLDER_NAME_MAX + 1, "%s", e.d_name);
  }
  sysLv2FsCloseDir(dir);
  qsort(folders, (size_t)count, sizeof folders[0], by_name);

  int tried = 0;
  for (int i = 0; i < count; i++) {
    const char *folder = folders[i];
    const char *why = NULL;
    uint32_t size = 0;
    if (i > 0 && strcmp(folder, folders[i - 1]) == 0) continue;
    if (tried == PACKS_INSTALLED_MAX) {
      skipped(folder, "over 16 packs");
      continue;
    }
    tried++;
    uint8_t *buf = read_pack(folder, &size, &why);
    if (buf == NULL) {
      skipped(folder, why);
      continue;
    }
    struct pack pk;
    const int prc = pack_open(buf, size, &pk);
    if (prc != PACK_OK) skipped(folder, pack_error_text(prc));
    else if (add_pack(&pk, folder) != 0) skipped(folder, "out of RSX memory");
    free(buf); /* the data is in RSX memory now, the names copied out */
  }
  rsxInvalidateTextureCache(video_context(), GCM_INVALIDATE_TEXTURE);
  fflush(stdout);
}

void packs_print(void) {
  printf("kart: packs %d\n", packs_count);
  for (int p = 0; p < packs_count; p++) {
    const struct kart_pack_info *info = &packs_list[p];
    printf("kart: pack %d %s: %s:", p + 1, info->folder, info->name);
    for (int d = 0; d < info->count; d++)
      printf("%s %s", d == 0 ? "" : ",", packs_drivers[info->first + d].name);
    printf("\n");
  }
  fflush(stdout);
}

#ifdef KART_PACKS_TEST
static const char *const test_folders[] = {"KPAK90001", "KPAK90002", "KPAK90003", "KPAK90004", "KPAK90005",
                                           "KPKX90006"};
#define TEST_FOLDERS (int)(sizeof test_folders / sizeof test_folders[0])

static void test_path(char *out, size_t n, int i, const char *rest) {
  snprintf(out, n, "%s/%s%s", PACKS_ROOT, test_folders[i], rest);
}

/* Creates <folder>/USRDIR/pack.kpk with `size` bytes of data, or with no data and its size set by writing one byte
 * at offset size - 1 (no buffer that big). */
static void test_file(int i, const void *data, uint32_t size, int seek) {
  char path[96];
  s32 fd;
  u64 done;
  test_path(path, sizeof path, i, "/USRDIR/pack.kpk");
  if (sysLv2FsOpen(path, SYS_O_WRONLY | SYS_O_CREAT | SYS_O_TRUNC, &fd, 0644, NULL, 0) != 0) {
    printf("kart: test cannot create %s\n", path);
    return;
  }
  if (seek && size > 0) {
    const u8 zero = 0;
    sysLv2FsLSeek64(fd, size - 1, 0, &done);
    sysLv2FsWrite(fd, &zero, 1, &done);
  } else if (size > 0) {
    sysLv2FsWrite(fd, data, size, &done);
  }
  sysLv2FsClose(fd);
}

void packs_test_setup(const void *good, uint32_t size) {
  char path[96];
  packs_test_cleanup();
  for (int i = 0; i < TEST_FOLDERS; i++) {
    test_path(path, sizeof path, i, "");
    sysLv2FsMkdir(path, 0755);
    test_path(path, sizeof path, i, "/USRDIR");
    sysLv2FsMkdir(path, 0755);
  }
  test_file(0, good, size, 0);
  test_file(1, NULL, 0, 0);
  /* KPAK90003: USRDIR only. KPAK90004: the good pack with its magic broken. */
  uint8_t *bad = (uint8_t *)malloc(size);
  if (bad != NULL) {
    memcpy(bad, good, size);
    bad[0] = 'X';
    test_file(3, bad, size, 0);
    free(bad);
  }
  test_file(4, NULL, PACK_MAX_SIZE + 1, 1);
  test_file(5, good, size, 0);
}

void packs_test_cleanup(void) {
  char path[96];
  for (int i = 0; i < TEST_FOLDERS; i++) {
    test_path(path, sizeof path, i, "/USRDIR/pack.kpk");
    sysLv2FsUnlink(path);
    test_path(path, sizeof path, i, "/USRDIR");
    sysLv2FsRmdir(path);
    test_path(path, sizeof path, i, "");
    sysLv2FsRmdir(path);
  }
}

int packs_test_left(void) {
  char path[96];
  sysFSStat st;
  int left = 0;
  for (int i = 0; i < TEST_FOLDERS; i++) {
    test_path(path, sizeof path, i, "");
    if (sysLv2FsStat(path, &st) == 0) left++;
  }
  return left;
}
#endif
