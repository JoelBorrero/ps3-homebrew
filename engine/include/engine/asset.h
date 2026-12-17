/* Reader for the converted asset files .ptex (texture) and .pmsh (mesh), made by tools/assetc.py
 * (format tables: docs/asset-converter.md). Portable C11.
 * Byte order: every number in the files is big-endian. The open functions assemble header fields from single bytes,
 * so they work on any host. On the PS3 (big-endian) the vertex floats and the A8R8G8B8 texels are already in the
 * RSX's byte order and can be used in place; on a little-endian host use the accessors below instead.
 * The data pointers point into the caller's buffer (nothing is copied), which must stay alive. The data offsets are
 * aligned to 16 bytes only: a PS3 program copies the data into rsxMemalign memory before the RSX reads it. */
#ifndef ENGINE_ASSET_H
#define ENGINE_ASSET_H

#include <stddef.h>
#include <stdint.h>

#define ASSET_OK 0
#define ASSET_E_SIZE (-1)     /* the buffer is too small for the header or for the data it announces */
#define ASSET_E_MAGIC (-2)    /* wrong magic */
#define ASSET_E_VERSION (-3)  /* version is not 1 */
#define ASSET_E_FORMAT (-4)   /* texture or vertex format is not 1 */
#define ASSET_E_RANGE (-5)    /* a size, pitch or count field is out of range or inconsistent */
#define ASSET_E_OFFSET (-6)   /* an offset or data size is not the one the format requires */
#define ASSET_E_RESERVED (-7) /* a reserved byte is not zero */
#define ASSET_E_INDEX (-8)    /* an index is not below the vertex count */

typedef struct {
  uint16_t width, height;
  uint32_t pitch;       /* bytes per row, width * 4 */
  const uint8_t *texels; /* height rows of pitch bytes, top to bottom; each texel the bytes A, R, G, B */
} asset_tex;

typedef struct {
  uint32_t vertex_count, index_count;
  const uint8_t *vertices; /* vertex_count * 32 bytes: position 3, normal 3, UV 2 big-endian floats */
  const uint8_t *indices;  /* index_count big-endian uint16 values */
  float bounds_min[3], bounds_max[3];
} asset_mesh;

/* Check and open a texture / mesh file held in `size` bytes at `data`. Return ASSET_OK, or a negative ASSET_E_ code
 * and then leave `out` untouched. Every offset must equal the format's value; sizes must fit inside `size`. */
int asset_tex_open(const void *data, size_t size, asset_tex *out);
int asset_mesh_open(const void *data, size_t size, asset_mesh *out);

/* Byte-order-independent accessors (the caller keeps i, x, y in range; out-of-range texels read as 0). */
void asset_mesh_vertex(const asset_mesh *m, uint32_t i, float out[8]); /* x y z, nx ny nz, u v */
uint16_t asset_mesh_index(const asset_mesh *m, uint32_t i);
uint32_t asset_tex_texel(const asset_tex *t, uint32_t x, uint32_t y); /* as 0xAARRGGBB */

#endif
