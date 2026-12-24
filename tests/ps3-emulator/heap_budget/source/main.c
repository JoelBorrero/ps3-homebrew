/* Whether a translated game's memory fits a PS3 (ticket 044; see the Makefile). It takes what a large game takes at once:
 *   the RSX's host buffer (engine/ps3/video.c);
 *   the arena, with an image of 8 MiB and the runtime's own heap, which the guest fills;
 *   8 threads, each with a host stack and a guest one;
 *   16 MiB of the host's own blocks, for textures and sound;
 * and then reads a file of 24 MiB with romfs.h, whose block doubles, so that the old one and the new one exist together. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <ppu-lv2.h>
#include <sys/process.h>

#define RT_THREADS 1
#include "runtime.c" /* translator/runtime */
#include "video.h"   /* engine/ps3 */

static uint32_t least = UINT32_MAX; /* the least memory the system had left, in bytes */

static void look(const char *when) {
  uint32_t info[2] = {0, 0}; /* total and free: the system call's struct */
  lv2syscall1(352, (u64)info);
  if ((s32)p1 != 0) printf("heap_budget: error sys_memory_get_user_memory_size\n");
  if (info[1] < least) least = info[1];
#ifdef HEAP_BUDGET_REPORT
  printf("heap_budget: %s: %u KiB of %u free\n", when, (unsigned)(info[1] / 1024), (unsigned)(info[0] / 1024));
#else
  (void)when;
#endif
}

/* When the block moves up, the old one lies below it and the system does not get it back: so a look after each call sees the
 * worst moment, with both there. (It does get back what is freed at the end of the host's heap.) */
static void *looking_realloc(void *p, size_t n) {
  void *q = realloc(p, n);
  look("reading the file");
  return q;
}

#define realloc looking_realloc
#include "romfs.h" /* apps/sdlrender/source */
#undef realloc

SYS_PROCESS_PARAM(1001, 0x100000)

#define MIB (1024u * 1024u)
#define FILE_SIZE (24 * MIB)
#define THREADS 8
#define BLOCKS 4
#define MAIN_ADDR UINT64_C(0x10000)

static int failures;
static char folder[1024];

static void expect(int ok, const char *what) {
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) failures++;
}

static uint8_t file_byte(uint32_t i) {
  return (uint8_t)(i ^ i >> 8 ^ i >> 16);
}

static int file_write(const char *name) {
  static uint8_t part[65536];
  FILE *f = fopen(name, "wb");
  int ok = f != NULL;
  for (uint32_t at = 0; ok && at < FILE_SIZE; at += sizeof part) {
    for (uint32_t i = 0; i < sizeof part; i++) part[i] = file_byte(at + i);
    ok = fwrite(part, 1, sizeof part, f) == sizeof part;
  }
  return (f && fclose(f) == 0) && ok;
}

static rt_th_mutex gate = RT_TH_MUTEX_INIT;

static void *waits(void *arg) {
  (void)arg;
  rt_th_lock(&gate);
  rt_th_unlock(&gate);
  return NULL;
}

static uint64_t guest_malloc(guest_cpu *cpu, uint64_t n) {
  cpu->x[0] = n;
  rt_c_malloc(cpu, MAIN_ADDR);
  return cpu->x[0];
}

static void guest_main(guest_cpu *cpu) {
  static uint8_t *blocks[BLOCKS];
  rt_th_thread threads[THREADS];
  char name[1100];
  int ok = 1, started = 0;
  look("after the arena");
  expect(RT_HEAP_SIZE >= 32 * MIB && rt_mem_size > RT_HEAP_SIZE + 8 * MIB, "the arena: an image of 8 MiB and the heap");

  rt_th_lock(&gate);
  for (int i = 0; i < THREADS; i++) {
    ok = ok && guest_malloc(cpu, C_STACK_SIZE);
    if (rt_th_start(&threads[i], waits, NULL) != 0) break;
    started++;
  }
  expect(ok && started == THREADS, "8 threads");
  look("after the threads");

  uint64_t n = RT_HEAP_SIZE, p = 0;
  while (n > MIB && !(p = guest_malloc(cpu, n))) n -= MIB;
  if (p) memset(rt_ptr(p, n), 0x5a, (size_t)n);
  expect(p && n >= RT_HEAP_SIZE / 2, "the guest fills its heap");

  ok = 1;
  for (int i = 0; i < BLOCKS; i++) {
    blocks[i] = malloc(4 * MIB);
    ok = ok && blocks[i];
    if (blocks[i]) memset(blocks[i], i, 4 * MIB);
  }
  expect(ok, "16 MiB of host blocks");
  look("after the host's blocks");

  uint8_t *data = NULL;
  uint32_t size = 0;
  snprintf(name, sizeof name, "%s/heap_budget.bin", folder);
  expect(file_write(name), "a file of 24 MiB written");
  ok = romfs_load(folder, "heap_budget.bin", &data, &size) == 1 && size == FILE_SIZE;
  for (uint32_t i = 0; ok && i < size; i++) ok = data[i] == file_byte(i);
  expect(ok, "a file of 24 MiB read whole, with its own bytes");
  look("after the file");
  remove(name);

  rt_th_unlock(&gate);
  for (int i = 0; i < started; i++) rt_th_join(threads[i]);
#ifdef HEAP_BUDGET_REPORT
  printf("heap_budget: least free %u KiB, heap of %u MiB\n", (unsigned)(least / 1024), (unsigned)(RT_HEAP_SIZE / MIB));
#endif
  printf("heap_budget: %d failed\n", failures);
  cpu->x[0] = (uint64_t)failures;
  cpu->pc = RT_RET_MAIN;
}

static const rt_segment segments[] = {{.addr = MAIN_ADDR, .memsz = 8 * MIB, .flags = 5}};
static const rt_chunk chunks[] = {{MAIN_ADDR, MAIN_ADDR + 4, guest_main}};
static const rt_program program = {segments, 1, NULL, 0, NULL, chunks, 1, MAIN_ADDR, 0, 0};

int main(int argc, char **argv) {
  static guest_cpu cpu;
  const char *slash = argc > 0 && argv[0] ? strrchr(argv[0], '/') : NULL;
  snprintf(folder, sizeof folder, "%.*s", slash ? (int)(slash - argv[0]) : 1, slash ? argv[0] : ".");
  look("at the start");
  expect(video_init("heap_budget") == 0, "video_init");
  look("after video_init");
  rt_start(&cpu, &program);
}
