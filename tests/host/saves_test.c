/* Test for ticket 041's apps/sdlrender/source/saves.h on a real disk, in a folder of its own that it removes: what is saved
 * is read back, and a save or a removal that is stopped, or that fails, at any of its calls leaves the whole old file or the
 * whole new one. Every call of saves.h that changes the disk goes through a function here, which can stop the store there,
 * as a program that ends would, or fail; and rename is the system's in one half of the checks, and in the other one that
 * fails when the target is there, as RPCS3's does. tests/ps3-emulator/saves_disk runs this file on the PS3's side, with the
 * same expected output. Prints what it checks; exits 0 only when every check passes. */
#ifndef __lv2ppu__
#define _XOPEN_SOURCE 700
#endif
#include <errno.h>
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int test_rename(const char *from, const char *to);
static int test_unlink(const char *name);
static int test_mkdir(const char *name, mode_t mode);
static FILE *test_fopen(const char *name, const char *mode);
static size_t test_fwrite(const void *data, size_t size, size_t n, FILE *f);
static int test_fflush(FILE *f);
static int test_fsync(int fd);
static int test_fclose(FILE *f);
#define SAVES_RENAME test_rename
#define SAVES_UNLINK test_unlink
#define SAVES_MKDIR test_mkdir
#define SAVES_FOPEN test_fopen
#define SAVES_FWRITE test_fwrite
#define SAVES_FFLUSH test_fflush
#define SAVES_FSYNC test_fsync
#define SAVES_FCLOSE test_fclose
#include "../../apps/sdlrender/source/saves.h"

static int failures;

static void expect(int ok, const char *what) {
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) failures++;
}

/* ---- The store's calls */

enum { NORMAL, STOP, FAIL, FAIL_ON }; /* stop at a call; fail that one; fail that one and all after it */
static int mode, target; /* which call: 1 is the first */
static int calls;
static int strict; /* whether rename fails when the target is there */
static int quick; /* whether fsync, which is slow, only counts */
static FILE *writing;
static int unwritten; /* whether a call that writes the new file failed */
static jmp_buf stopped;

/* Counts a call; whether it must fail. */
static int fails(void) {
  calls++;
  return calls == target ? mode != NORMAL : calls > target && mode == FAIL_ON;
}

/* The end of a call that must fail: does not return when the store stops here. The bytes written so far are on the disk. */
static void broken(void) {
  if (mode == STOP) {
    if (writing) fclose(writing);
    writing = NULL;
    longjmp(stopped, 1);
  }
  errno = EIO;
}

static int test_rename(const char *from, const char *to) {
  struct stat s;
  if (fails()) {
    broken();
    return -1;
  }
  if (strict && stat(to, &s) == 0) {
    errno = EEXIST;
    return -1;
  }
  return rename(from, to);
}

static int test_unlink(const char *name) {
  if (!fails()) return unlink(name);
  broken();
  return -1;
}

static int test_mkdir(const char *name, mode_t permissions) {
  if (!fails()) return mkdir(name, permissions);
  broken();
  return -1;
}

static FILE *test_fopen(const char *name, const char *how) {
  if (!fails()) return writing = fopen(name, how);
  unwritten = 1;
  broken();
  return NULL;
}

static size_t test_fwrite(const void *data, size_t size, size_t n, FILE *f) {
  if (!fails()) return fwrite(data, size, n, f);
  unwritten = 1;
  fwrite(data, size, n / 2, f);
  broken();
  return n / 2;
}

static int test_fflush(FILE *f) {
  if (!fails()) return fflush(f);
  unwritten = 1;
  broken();
  return EOF;
}

static int test_fsync(int fd) {
  if (!fails()) return quick ? 0 : fsync(fd);
  unwritten = 1;
  broken();
  return -1;
}

static int test_fclose(FILE *f) {
  const int fail = fails(), rc = fclose(f);
  writing = NULL;
  if (!fail) return rc;
  unwritten = 1;
  broken();
  return EOF;
}

/* ---- Files */

static char base[600]; /* this test's folder; the save folder is in it, and is not there at first */
static char root[620];

static const char *at(const char *path) {
  static char full[1200];
  snprintf(full, sizeof full, "%s/%s", root, path);
  return full;
}

static int there(const char *path) {
  struct stat s;
  return stat(at(path), &s) == 0;
}

/* File i's bytes, all of them different; -1 is no file. */
#define FILES 5
static uint32_t length_of(int i) {
  static const uint32_t lengths[FILES] = {3000, 2000, 70001, 0, 1};
  return lengths[i];
}

static const uint8_t *bytes_of(int i) {
  static uint8_t bytes[70001];
  for (uint32_t k = 0; k < length_of(i); k++) bytes[k] = (uint8_t)(k * 7 + (k >> 8) * 13 + (uint32_t)i * 101 + 1);
  return bytes;
}

static int store(const char *path, int i) {
  return saves_store(root, path, bytes_of(i), length_of(i));
}

/* Which file is read, -1 for none, or -2 when it is no whole file. */
static int found(const char *path) {
  uint8_t *data = NULL;
  uint32_t size = 0;
  const int rc = saves_load(root, path, &data, &size);
  if (rc != 1) return rc == 0 ? -1 : -2;
  int which = -2;
  for (int i = 0; i < FILES; i++)
    if (size == length_of(i) && !memcmp(data, bytes_of(i), size)) which = i;
  free(data);
  return which;
}

/* Puts file i, or only its first half, on the disk by hand. */
static void put(const char *path, int i, int half) {
  FILE *f = fopen(at(path), "wb");
  const uint32_t n = length_of(i) / (half ? 2 : 1);
  if (!f || fwrite(bytes_of(i), 1, n, f) != n || fclose(f)) {
    printf("FAIL cannot write a test file\n");
    failures++;
  }
}

/* ---- What a save and a removal do when nothing goes wrong */

static void plain(void) {
  expect(found("a") == -1, "no save folder yet: no file");
  expect(saves_remove(root, "a") == -1, "and nothing to remove");
  expect(store("a", 0) == 0 && found("a") == 0, "a first save makes the folder");
  expect(store("a", 2) == 0 && found("a") == 2, "a longer file in its place");
  expect(store("a", 1) == 0 && found("a") == 1, "a shorter one");
  expect(store("a", 3) == 0 && found("a") == 3, "an empty one");
  expect(store("b", 4) == 0 && found("b") == 4 && found("a") == 3, "another name is another file");
  expect(found("A") == -1, "letter case counts");
  expect(!there("a.ps3new") && !there("a.ps3old") && !there("b.ps3new"), "nothing else is left on the disk");
  expect(saves_remove(root, "a") == 0 && found("a") == -1 && found("b") == 4, "a removal");
  expect(saves_remove(root, "a") == -1, "a second one gives -1");
  expect(store("d/e/a", 0) == 0 && found("d/e/a") == 0, "the folders of a path are made");
  expect(store("d/b", 1) == 0 && found("d/b") == 1 && found("d/e/a") == 0, "and used");

  expect(found("d") == -1 && found("d/e") == -1, "a folder is not a file");
  expect(store("d", 2) == -1 && store("d/e", 2) == -1, "a save to a folder's name gives -1");
  expect(saves_remove(root, "d") == -1 && saves_remove(root, "d/e") == -1, "and so does a removal");
  expect(found("d/b") == 1 && found("d/e/a") == 0 && !there("d.ps3old") && !there("d.ps3new"), "the folder's files stay");
  put("d.ps3new", 1, 0);
  put("d.ps3old", 0, 0);
  expect(store("d", 2) == -1 && there("d.ps3new") && there("d.ps3old"), "nor does a save there touch files beside it");
  unlink(at("d.ps3new"));
  unlink(at("d.ps3old"));
  mkdir(at("b.ps3new"), 0777);
  expect(store("b", 2) == -1 && found("b") == 4 && there("b.ps3new"), "a folder where the new file goes: -1, the old stays");
  rmdir(at("b.ps3new"));
  mkdir(at("b.ps3old"), 0777);
  expect(store("b", 2) == -1 && found("b") == 4 && !there("b.ps3new"), "a folder where the old file goes: the same");
  rmdir(at("b.ps3old"));
  expect(store("b/c", 2) == -1 && found("b/c") == -1 && found("b") == 4, "a file used as a folder: -1, and it stays");
  expect(saves_remove(root, "b/c") == -1 && found("b") == 4, "a removal there: the same");

  char name[260];
  memset(name, 'n', sizeof name);
  name[248] = 0;
  expect(store(name, 0) == 0 && store(name, 1) == 0 && found(name) == 1 && saves_remove(root, name) == 0,
         "a name of 248 bytes");
  memcpy(name, "d/", 2);
  name[248] = 'n';
  name[250] = 0;
  expect(store(name, 0) == 0 && store(name, 1) == 0 && found(name) == 1 && saves_remove(root, name) == 0,
         "one of 248 in a folder");
  name[250] = 'n';
  name[251] = 0;
  expect(store(name, 0) == -1 && found(name) == -2 && saves_remove(root, name) == -1, "one of 249: refused");
  expect(saves_remove(root, "b") == 0 && saves_remove(root, "d/b") == 0 && saves_remove(root, "d/e/a") == 0,
         "removals in folders");
  rmdir(at("d/e"));
  rmdir(at("d"));
}

/* ---- Stopped and failing at every call */

enum { SAVED = 2, LATER = 0, IN_X = 1, IN_OLD = 4 }; /* the files: the one being saved, the next save's, x and x.ps3old */

static const struct {
  const char *what;
  int x, old;
} states[] = {{"no file", -1, -1},
              {"a file", IN_X, -1},
              {"a file and an older one", IN_X, IN_OLD}, /* a save was stopped before its last step */
              {"only an older one", -1, IN_OLD}};        /* before its third */

static const char *path;
static char path_new[40], path_old[40];

/* Makes the disk as a state says; new_ is whether a stopped save left half a new file. */
static void set(int state, int new_) {
  mode = NORMAL;
  if (there(path)) unlink(at(path));
  if (there(path_old)) unlink(at(path_old));
  if (there(path_new)) unlink(at(path_new));
  rmdir(at("d/e"));
  rmdir(at("d"));
  if (states[state].x < 0 && states[state].old < 0 && !new_) return; /* not even the folders */
  mkdir(at("d"), 0777);
  mkdir(at("d/e"), 0777);
  if (states[state].x >= 0) put(path, states[state].x, 0);
  if (states[state].old >= 0) put(path_old, states[state].old, 0);
  if (new_) put(path_new, SAVED, 1);
}

static int result; /* what the store gave, or 1 when it was stopped */

static void run(int removal, int how, int call) {
  mode = how;
  target = call;
  calls = 0;
  unwritten = 0;
  result = 1;
  if (!setjmp(stopped)) result = removal ? saves_remove(root, path) : store(path, SAVED);
  mode = NORMAL;
}

/* Whether the disk is right after run: the old file or the new one, as the result says, and never the new one if a call that
 * writes it failed, even with all its bytes there; and whether the next save works. */
static int right(int state, int removal) {
  const int before = states[state].x >= 0 ? states[state].x : states[state].old, after = removal ? -1 : SAVED;
  const int now = found(path);
  if (unwritten && (result == 0 || now != before)) return 0;
  if (result == 0 ? now != after : result == -1 ? now != before : now != before && now != after) return 0;
  if (store(path, LATER) != 0 || found(path) != LATER || there(path_new) || there(path_old)) return 0;
  return saves_remove(root, path) == 0 && found(path) == -1 && !there(path);
}

static void broken_at_every_call(const char *name) {
  static const char *const hows[] = {"", "stopped", "failing", "failing from there on"};
  path = name;
  snprintf(path_new, sizeof path_new, "%s.ps3new", name);
  snprintf(path_old, sizeof path_old, "%s.ps3old", name);
  for (int removal = 0; removal < 2; removal++)
    for (int state = 0; state < (int)(sizeof states / sizeof states[0]); state++)
      for (int new_ = 0; new_ < 2; new_++) {
        set(state, new_);
        run(removal, NORMAL, 0);
        const int all = calls;
        int ok = result == (removal && states[state].x < 0 && states[state].old < 0 ? -1 : 0) && right(state, removal);
        for (int how = STOP; how <= FAIL_ON; how++)
          for (int call = 1; call <= all; call++) {
            set(state, new_);
            run(removal, how, call);
            /* After one failure x also has its own name again, not only x.ps3old's. */
            const int kept = how != FAIL || removal || result == 0 || states[state].x < 0 || there(path);
            if (right(state, removal) && kept && (how != STOP || result == 1)) continue;
            printf("     %s at call %d\n", hows[how], call);
            ok = 0;
          }
        printf("%s %s, %s: %s%s, broken at each of %d calls\n", ok ? "ok  " : "FAIL", name,
               removal ? "a removal" : "a save", states[state].what, new_ ? ", half a new one" : "", all);
        if (!ok) failures++;
      }
  set(0, 0);
}

/* The folder to work in, in base. */
static int make_base(const char *program) {
#ifdef __lv2ppu__
  const char *slash = program ? strrchr(program, '/') : NULL;
  if (!slash || (size_t)(slash - program) + 20 > sizeof base) return 0;
  snprintf(base, sizeof base, "%.*s/saves_disk", (int)(slash - program), program);
  return mkdir(base, 0777) == 0;
#else
  const char *tmp = getenv("TMPDIR");
  (void)program;
  if (!tmp || !tmp[0] || strlen(tmp) > 500) tmp = "/tmp";
  snprintf(base, sizeof base, "%s/saves_test.XXXXXX", tmp);
  return mkdtemp(base) != NULL;
#endif
}

int main(int argc, char **argv) {
  if (!make_base(argc > 0 ? argv[0] : NULL)) {
    printf("FAIL cannot make a folder\n");
    return 1;
  }
  snprintf(root, sizeof root, "%s/save", base);
  for (strict = 0; strict < 2; strict++) {
    printf("%s\n", strict ? "a rename that never replaces a file:" : "the system's rename:");
    quick = 0;
    plain();
    quick = 1;
    broken_at_every_call("a");
    broken_at_every_call("d/e/a");
    rmdir(root);
  }
  expect(rmdir(base) == 0, "nothing is left behind");
  return failures != 0;
}
