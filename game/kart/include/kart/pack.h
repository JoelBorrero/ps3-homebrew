/* Kart Racer's asset packs (.kpk): a file of named entries holding a manifest (pack.txt) and the drivers' kart
 * meshes (.pmsh), textures and portraits (.ptex), made by tools/make-pack.py. The format is in docs/packs.md.
 * Packs only change how karts and drivers look, never how they drive.
 * Portable C11 with no float operations (the bounds checks compare float bit patterns as integers), no file I/O and
 * no allocation. Byte order: every number in the header and the entry table is big-endian and is read byte by byte;
 * the entries' asset data stays big-endian, as engine/asset.h describes. */
#ifndef KART_PACK_H
#define KART_PACK_H

#include <stddef.h>
#include <stdint.h>

#include "engine/asset.h"

#define PACK_MAX_SIZE (2u * 1024u * 1024u) /* bytes in a whole .kpk */
#define PACK_HEADER_SIZE 32
#define PACK_ENTRY_SIZE 24 /* name 16, offset 4, size 4 */
#define PACK_MAX_ENTRIES 64
#define PACK_ENTRY_NAME 16
#define PACK_MANIFEST_MAX 4096
#define PACK_NAME_MAX 24        /* the pack's name: 1 to 24 printable ASCII characters */
#define PACK_DRIVER_NAME_MAX 16 /* a driver's name: 1 to 16 printable ASCII characters */
#define PACK_MAX_DRIVERS 4
#define PACK_MESH_MAX_VERTICES 4096
#define PACK_MESH_MAX_INDICES 12288
#define PACK_TEX_MIN 16 /* textures: each side a power of two from 16 to 256 */
#define PACK_TEX_MAX 256
#define PACK_PORTRAIT 64 /* portraits are 64 x 64 */

/* The kart space every mesh must fit (docs/packs.md): units as the track's, +x forward, y up, origin on the ground at
 * the kart's centre; bounds inside x -1.5 to 1.5, y 0 to 1.5, z -1 to 1. */

#define PACK_OK 0
#define PACK_E_SIZE (-1)        /* shorter than the header, over 2 MiB, or the header's total size is not the size */
#define PACK_E_MAGIC (-2)       /* not KPAK */
#define PACK_E_VERSION (-3)     /* version is not 1 */
#define PACK_E_COUNT (-4)       /* entry count not 1 to 64, or the table does not fit */
#define PACK_E_RESERVED (-5)    /* a reserved header byte is not zero */
#define PACK_E_NAME (-6)        /* an entry name is empty, has a byte outside [a-z0-9_.] or is not zero-padded */
#define PACK_E_ORDER (-7)       /* entry names are not strictly increasing (this includes duplicates) */
#define PACK_E_ENTRY (-8)       /* an entry's offset is unaligned or inside the table, its size is 0, or it ends past
                                   the file */
#define PACK_E_OVERLAP (-9)     /* two entries overlap */
#define PACK_E_NO_MANIFEST (-10) /* no pack.txt entry */
#define PACK_E_MANIFEST (-11)   /* pack.txt is over 4 KiB, holds a CR or NUL, or a line is not key=value */
#define PACK_E_KEY (-12)        /* an unknown, repeated or missing key, or a driver key above `drivers` */
#define PACK_E_VALUE (-13)      /* a bad name, driver count or colour */
#define PACK_E_MISSING (-14)    /* a driver names an entry the pack does not hold */
#define PACK_E_MESH (-15)       /* a mesh entry is not a valid .pmsh, or is over 4,096 vertices or 12,288 indices */
#define PACK_E_MODEL (-16)      /* a mesh's bounds are not finite or not inside the kart space, or a vertex lies outside
                                   its bounds */
#define PACK_E_TEXTURE (-17)    /* a texture is not a valid .ptex or has a wrong size */

struct pack_driver {
  char name[PACK_DRIVER_NAME_MAX + 1]; /* zero-terminated */
  uint32_t color;                      /* 0xRRGGBB: the HUD colour */
  asset_mesh mesh;                     /* pointers into the pack's bytes */
  asset_tex texture, portrait;
};

struct pack {
  char name[PACK_NAME_MAX + 1]; /* zero-terminated */
  int drivers;                  /* 1 to PACK_MAX_DRIVERS */
  struct pack_driver driver[PACK_MAX_DRIVERS];
};

/* Checks the whole pack in `size` bytes at `data` and fills `out`. Returns PACK_OK, or a negative PACK_E_ code and
 * leaves `out` untouched. Never reads past `size` bytes. The asset pointers in `out` point into `data`. */
int pack_open(const void *data, size_t size, struct pack *out);

/* A short English text for a PACK_E_ code (for the TTY), e.g. "entries overlap". */
const char *pack_error_text(int code);

#endif
