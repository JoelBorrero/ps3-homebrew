/* Host test for ticket 039's apps/sdlrender/source/romfs.h on real files, in a temporary folder that it removes. The
 * limit is lowered to 256 KiB, so that a file at it, and one over it, are small; the first read is 64 KiB. Prints what it
 * checks; exits 0 only when every check passes. */
#define _POSIX_C_SOURCE 200809L
#define ROMFS_MAX (256u << 10)
#include "../../apps/sdlrender/source/romfs.h"

#include <sys/stat.h>
#include <unistd.h>

static int failures;
static char root[] = "/tmp/romfs_test.XXXXXX";

static void expect(int ok, const char *what) {
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) failures++;
}

/* The bytes of the files: no two reads of 64 KiB are the same. */
static uint8_t byte_at(size_t i) {
  return (uint8_t)(i * 7 + (i >> 8) * 13 + (i >> 16));
}

static const char *at(const char *path) {
  static char full[300];
  snprintf(full, sizeof full, "%s/%s", root, path);
  return full;
}

static void make(const char *path, size_t n) {
  FILE *f = fopen(at(path), "wb");
  for (size_t i = 0; f && i < n; i++) fputc(byte_at(i), f);
  if (!f || fclose(f)) {
    printf("FAIL cannot write a test file\n");
    failures++;
  }
}

/* Whether a file of n bytes is read whole. */
static int whole(const char *path, size_t n) {
  uint8_t *data = NULL;
  uint32_t size = 12345;
  if (romfs_load(root, path, &data, &size) != 1 || !data || size != n) return 0;
  int ok = 1;
  for (size_t i = 0; i < n; i++) ok = ok && data[i] == byte_at(i);
  free(data);
  return ok;
}

/* What romfs_load gives for a file it cannot read: nothing is written. */
static int refused(const char *path) {
  uint8_t *data = NULL;
  uint32_t size = 12345;
  const int rc = romfs_load(root, path, &data, &size);
  return data || size != 12345 ? 99 : rc;
}

int main(void) {
  if (!mkdtemp(root) || mkdir(at("img"), 0700)) {
    printf("FAIL cannot make a temporary folder\n");
    return 1;
  }
  static const struct {
    const char *path, *what;
    size_t n;
  } files[] = {{"empty", "an empty file", 0},
               {"one", "1 byte", 1},
               {"img/some", "1,000 bytes, in a folder", 1000},
               {"read", "one read's size", 65536},
               {"more", "one read's size and 1", 65537},
               {"long", "several reads", 200001},
               {"limit", "the limit", 262144}};
  for (size_t i = 0; i < sizeof files / sizeof files[0]; i++) {
    make(files[i].path, files[i].n);
    expect(whole(files[i].path, files[i].n), files[i].what);
    unlink(at(files[i].path));
  }
  make("over", 262145);
  expect(refused("over") == -1, "the limit and 1: -1");
  make("over", 400000);
  expect(refused("over") == -1, "far over the limit: -1");
  unlink(at("over"));
  make("one", 1);
  expect(refused("none") == 0, "a missing file: 0");
  expect(refused("none/one") == 0, "a missing folder: 0");
  expect(refused("One") == 0, "another letter case: 0");
  expect(refused("img") == 0, "a folder: 0");
  expect(refused("one/a") == 0, "a file used as a folder: 0");
  if (symlink("loop", at("loop"))) failures++;
  expect(refused("loop") == -1, "another error (a link to itself): -1");
  unlink(at("loop"));
  unlink(at("one"));
  rmdir(at("img"));
  expect(rmdir(root) == 0, "nothing is left behind");
  return failures != 0;
}
