/* Kart Racer's packs on the PS3 (packs.c): the default pack built into the program and the packs installed under
 * /dev_hdd0/game/KPAK*, checked by game/kart/src/pack.c and copied into RSX memory once at start-up (the file buffers
 * are freed after the copy). Packs only change how karts and drivers look (docs/packs.md).
 * Byte order: the meshes' floats and 16-bit indices and the textures' A8R8G8B8 texels are big-endian in the files,
 * the order the RSX reads on the PS3; they are copied as they are. */
#ifndef KART_PACKS_H
#define KART_PACKS_H

#include <stdint.h>

#include "kart/pack.h"

#define PACKS_INSTALLED_MAX 16 /* the first 16 KPAK folders by name are read */
#define PACKS_MAX (1 + PACKS_INSTALLED_MAX)
#define PACKS_DRIVERS_MAX (PACKS_MAX * PACK_MAX_DRIVERS)
#define PACKS_ROOT "/dev_hdd0/game"

/* A texture in RSX memory: A8R8G8B8, linear, pitch width * 4. */
struct kart_texture {
  uint32_t offset;
  uint16_t width, height;
};

/* A driver ready to draw: a 32-byte-vertex mesh (position, normal, UV) and its 16-bit indices in RSX memory. */
struct kart_driver {
  char name[PACK_DRIVER_NAME_MAX + 1];
  uint32_t rgb;   /* 0xRRGGBB */
  float color[4]; /* the same, as floats from 0 to 1, alpha 1 */
  int pack;       /* index in packs_list */
  uint32_t vertex_offset, index_offset, index_count;
  struct kart_texture texture, portrait;
};

struct kart_pack_info {
  char name[PACK_NAME_MAX + 1];
  char folder[16]; /* "built-in" or the KPAK folder's name */
  int first, count; /* its drivers in packs_drivers */
};

extern struct kart_driver packs_drivers[PACKS_DRIVERS_MAX];
extern int packs_driver_count;
extern struct kart_pack_info packs_list[PACKS_MAX];
extern int packs_count;

/* Opens and uploads the built-in default pack; returns 0, or -1 after printing an error line. */
int packs_load_default(const void *data, uint32_t size);

/* Lists PACKS_ROOT, reads and uploads every KPAK folder's USRDIR/pack.kpk (the first 16 by name), and prints one
 * "kart: pack <folder> skipped: <rule>" line for each one that fails. */
void packs_scan(void);

/* Prints "kart: packs <n>" and one line per pack: its number, folder, name and drivers. */
void packs_print(void);

#ifdef KART_PACKS_TEST
/* The emulator test's fixtures under PACKS_ROOT: KPAK90001 (good: the test pack), KPAK90002 (empty file),
 * KPAK90003 (no file), KPAK90004 (damaged), KPAK90005 (over 2 MiB), KPKX90006 (not a pack folder). */
void packs_test_setup(const void *good, uint32_t size);
void packs_test_cleanup(void);
int packs_test_left(void); /* how many of the test folders still exist */
#endif

#endif
