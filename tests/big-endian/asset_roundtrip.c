/* Big-endian lane test for engine/src/asset.c: the converted files are read back through the accessors and, as the
 * PS3 would use them, in place with memcpy (no pointer casts). Expected values are literals or formulas. */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../../engine/src/asset.c"
#include "../assets/generated/assets.h"

static int passed, failed, group_failed;

static void check(int ok, const char *what) {
  if (ok) {
    passed++;
  } else {
    failed++;
    group_failed++;
    printf("FAIL %s\n", what);
  }
}

static void group(const char *name) {
  printf("%-4s %s\n", group_failed ? "FAIL" : "ok", name);
  group_failed = 0;
}

static uint32_t argb(unsigned r, unsigned g, unsigned b, unsigned a) { return (a << 24) | (r << 16) | (g << 8) | b; }

/* Opens a texture and checks size and every texel (rows top to bottom), given as 0xAARRGGBB. */
static void tex_is(const char *name, const unsigned char *file, unsigned long size, unsigned w, unsigned h,
                   const uint32_t *want) {
  asset_tex t;
  int rc = asset_tex_open(file, size, &t);
  check(rc == ASSET_OK, name);
  if (rc != ASSET_OK) return;
  check(t.width == w && t.height == h && t.pitch == w * 4, name);
  for (unsigned y = 0; y < h; y++)
    for (unsigned x = 0; x < w; x++) check(asset_tex_texel(&t, x, y) == want[y * w + x], name);
}

static int floats_are(const float *got, const float *want) {
  for (int i = 0; i < 8; i++)
    if (got[i] != want[i]) return 0;
  return 1;
}

/* Opens a mesh and checks counts, bounds, every vertex and every index. */
static void mesh_is(const char *name, const unsigned char *file, unsigned long size, uint32_t vc, const float *verts,
                    uint32_t ic, const uint16_t *idx) {
  asset_mesh m;
  float v[8];
  int rc = asset_mesh_open(file, size, &m);
  check(rc == ASSET_OK, name);
  if (rc != ASSET_OK) return;
  check(m.vertex_count == vc && m.index_count == ic, name);
  check(m.bounds_min[0] == -1 && m.bounds_min[1] == -1 && m.bounds_min[2] == 0 && m.bounds_max[0] == 1 &&
            m.bounds_max[1] == 1 && m.bounds_max[2] == 0,
        name);
  for (uint32_t i = 0; i < vc; i++) {
    asset_mesh_vertex(&m, i, v);
    check(floats_are(v, verts + 8 * i), name);
  }
  for (uint32_t i = 0; i < ic; i++) check(asset_mesh_index(&m, i) == idx[i], name);
}

static void put16(unsigned char *b, int off, unsigned v) {
  b[off] = (unsigned char)(v >> 8);
  b[off + 1] = (unsigned char)v;
}

static void put32(unsigned char *b, int off, unsigned long v) {
  put16(b, off, (unsigned)(v >> 16) & 0xFFFF);
  put16(b, off + 2, (unsigned)v & 0xFFFF);
}

/* Every failed open must return the expected code and leave `out` untouched. */
static void tex_fails(const char *name, const unsigned char *buf, size_t size, int code) {
  asset_tex t, before;
  memset(&t, 0xAB, sizeof t);
  before = t;
  check(asset_tex_open(buf, size, &t) == code && memcmp(&t, &before, sizeof t) == 0, name);
}

static void mesh_fails(const char *name, const unsigned char *buf, size_t size, int code) {
  asset_mesh m, before;
  memset(&m, 0xAB, sizeof m);
  before = m;
  check(asset_mesh_open(buf, size, &m) == code && memcmp(&m, &before, sizeof m) == 0, name);
}

static void check_textures(void) {
  const uint32_t rgba[8] = {argb(255, 0, 0, 255), argb(0, 255, 0, 255), argb(0, 0, 255, 255), argb(255, 255, 255, 255),
                            argb(0, 0, 0, 0),     argb(255, 128, 0, 128), argb(1, 2, 3, 4),     argb(250, 251, 252, 253)};
  const uint32_t palette[4] = {argb(255, 0, 0, 255), argb(0, 255, 0, 128), argb(0, 0, 255, 0), argb(255, 255, 255, 255)};
  const uint32_t grey_alpha[2] = {argb(0, 0, 0, 255), argb(200, 200, 200, 100)};
  uint32_t filters[5], filters_rgb[15];
  for (unsigned y = 0; y < 5; y++) {
    unsigned g = 10 + 10 * y;
    filters[y] = argb(g, g, g, 255);
    for (unsigned x = 0; x < 3; x++)
      filters_rgb[y * 3 + x] = argb(200 + 20 * x - 10 * y, 30 * x + 40 * y + 10, 255 - 60 * x - 25 * y, 255);
  }
  tex_is("rgba.png (two IDAT chunks, Sub and Paeth)", rgba_ptex, rgba_ptex_size, 4, 2, rgba);
  tex_is("palette.png (partial tRNS)", palette_ptex, palette_ptex_size, 4, 1, palette);
  tex_is("grey-alpha.png", grey_alpha_ptex, grey_alpha_ptex_size, 2, 1, grey_alpha);
  tex_is("filters.png (filter types 0 to 4)", filters_ptex, filters_ptex_size, 1, 5, filters);
  tex_is("filters-rgb.png (filter types 0 to 4, 3-byte pixels)", filters_rgb_ptex, filters_rgb_ptex_size, 3, 5,
         filters_rgb);
  group("textures: five PNGs round-trip");
}

static void check_meshes(void) {
  const float tri[24] = {0, 1, 0, 0, 0, 1, 0.5f, 0, -1, -1, 0, 0, 0, 1, 0, 1, 1, -1, 0, 0, 0, 1, 1, 1};
  const uint16_t tri_idx[3] = {0, 1, 2};
  const float quad[48] = {-1, -1, 0, 0, 0, 1, 0, 0, 1, -1, 0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 0, 1, 0, 0,
                          -1, -1, 0, 0, 0, 1, 0, 0, 1, 1, 0, 0, 0, 1, 0, 0, -1, 1, 0, 0, 0, 1, 0, 0};
  const uint16_t quad_idx[6] = {0, 1, 2, 3, 4, 5};
  mesh_is("triangle.gltf (data: URI, uint16 indices, UVs)", triangle_pmsh, triangle_pmsh_size, 3, tri, 3, tri_idx);
  mesh_is("quad.glb (two primitives, interleaved, uint8 and uint32 indices)", quad_pmsh, quad_pmsh_size, 6, quad, 6,
          quad_idx);
  group("meshes: triangle.gltf and quad.glb round-trip");
}

static void check_errors(void) {
  unsigned char buf[512];
  size_t n;
  /* textures: start from the valid rgba file */
  memcpy(buf, rgba_ptex, rgba_ptex_size);
  for (n = 0; n < 32; n++) tex_fails("texture: size below the header", buf, n, ASSET_E_SIZE);
  tex_fails("texture: data cut short", buf, rgba_ptex_size - 1, ASSET_E_SIZE);
  tex_fails("texture: NULL data", NULL, 64, ASSET_E_SIZE);
  buf[0] = 'X';
  tex_fails("texture: wrong magic", buf, rgba_ptex_size, ASSET_E_MAGIC);
  memcpy(buf, rgba_ptex, rgba_ptex_size);
  put16(buf, 4, 2);
  tex_fails("texture: version 2", buf, rgba_ptex_size, ASSET_E_VERSION);
  memcpy(buf, rgba_ptex, rgba_ptex_size);
  put16(buf, 6, 2);
  tex_fails("texture: format 2", buf, rgba_ptex_size, ASSET_E_FORMAT);
  memcpy(buf, rgba_ptex, rgba_ptex_size);
  put16(buf, 8, 0);
  tex_fails("texture: width 0", buf, rgba_ptex_size, ASSET_E_RANGE);
  memcpy(buf, rgba_ptex, rgba_ptex_size);
  put16(buf, 10, 4097);
  tex_fails("texture: height 4097", buf, rgba_ptex_size, ASSET_E_RANGE);
  memcpy(buf, rgba_ptex, rgba_ptex_size);
  put32(buf, 12, 15);
  tex_fails("texture: pitch not width * 4", buf, rgba_ptex_size, ASSET_E_RANGE);
  memcpy(buf, rgba_ptex, rgba_ptex_size);
  put32(buf, 16, 36);
  tex_fails("texture: data offset 36", buf, rgba_ptex_size, ASSET_E_OFFSET);
  memcpy(buf, rgba_ptex, rgba_ptex_size);
  put32(buf, 20, 36);
  tex_fails("texture: data size not pitch * height", buf, rgba_ptex_size, ASSET_E_OFFSET);
  memcpy(buf, rgba_ptex, rgba_ptex_size);
  put32(buf, 20, 0xFFFFFFF0u);
  tex_fails("texture: data size past the end", buf, rgba_ptex_size, ASSET_E_OFFSET);
  memcpy(buf, rgba_ptex, rgba_ptex_size);
  buf[31] = 1;
  tex_fails("texture: reserved byte set", buf, rgba_ptex_size, ASSET_E_RESERVED);
  group("errors: textures");

  /* meshes: start from the valid triangle file */
  memcpy(buf, triangle_pmsh, triangle_pmsh_size);
  for (n = 0; n < 64; n++) mesh_fails("mesh: size below the header", buf, n, ASSET_E_SIZE);
  mesh_fails("mesh: data cut short", buf, triangle_pmsh_size - 1, ASSET_E_SIZE);
  mesh_fails("mesh: NULL data", NULL, 168, ASSET_E_SIZE);
  buf[3] = 'X';
  mesh_fails("mesh: wrong magic", buf, triangle_pmsh_size, ASSET_E_MAGIC);
  memcpy(buf, triangle_pmsh, triangle_pmsh_size);
  put16(buf, 4, 2);
  mesh_fails("mesh: version 2", buf, triangle_pmsh_size, ASSET_E_VERSION);
  memcpy(buf, triangle_pmsh, triangle_pmsh_size);
  put16(buf, 6, 2);
  mesh_fails("mesh: vertex format 2", buf, triangle_pmsh_size, ASSET_E_FORMAT);
  memcpy(buf, triangle_pmsh, triangle_pmsh_size);
  put32(buf, 8, 0);
  mesh_fails("mesh: no vertices", buf, triangle_pmsh_size, ASSET_E_RANGE);
  memcpy(buf, triangle_pmsh, triangle_pmsh_size);
  put32(buf, 8, 65536);
  mesh_fails("mesh: 65536 vertices", buf, triangle_pmsh_size, ASSET_E_RANGE);
  memcpy(buf, triangle_pmsh, triangle_pmsh_size);
  put32(buf, 12, 4);
  mesh_fails("mesh: index count 4, not a multiple of 3", buf, triangle_pmsh_size, ASSET_E_RANGE);
  put32(buf, 12, 0);
  mesh_fails("mesh: index count 0", buf, triangle_pmsh_size, ASSET_E_RANGE);
  memcpy(buf, triangle_pmsh, triangle_pmsh_size);
  put32(buf, 16, 68);
  mesh_fails("mesh: vertex offset 68", buf, triangle_pmsh_size, ASSET_E_OFFSET);
  memcpy(buf, triangle_pmsh, triangle_pmsh_size);
  put32(buf, 20, 164);
  mesh_fails("mesh: index offset 164", buf, triangle_pmsh_size, ASSET_E_OFFSET);
  memcpy(buf, triangle_pmsh, triangle_pmsh_size);
  put32(buf, 12, 300);
  mesh_fails("mesh: index data past the end", buf, triangle_pmsh_size, ASSET_E_SIZE);
  memcpy(buf, triangle_pmsh, triangle_pmsh_size);
  buf[48] = 1;
  mesh_fails("mesh: reserved byte 48 set", buf, triangle_pmsh_size, ASSET_E_RESERVED);
  memcpy(buf, triangle_pmsh, triangle_pmsh_size);
  buf[63] = 1;
  mesh_fails("mesh: reserved byte 63 set", buf, triangle_pmsh_size, ASSET_E_RESERVED);
  memcpy(buf, triangle_pmsh, triangle_pmsh_size);
  put16(buf, 160 + 4, 3); /* the third index equals the vertex count */
  mesh_fails("mesh: index equal to the vertex count", buf, triangle_pmsh_size, ASSET_E_INDEX);
  group("errors: meshes");
}

/* The data in its native representation, read with memcpy: on the PS3's byte order the file's bytes are the floats
 * and texels the RSX reads, with no conversion. */
static void check_native(void) {
  const float want[8] = {0, 1, 0, 0, 0, 1, 0.5f, 0};
  const uint16_t want_idx[3] = {0, 1, 2};
  asset_tex t;
  asset_mesh m;
  float f[8];
  uint16_t idx[3];
  uint32_t texel, probe = 1;
  unsigned char first;
  memcpy(&first, &probe, 1);
  check(first == 0, "this machine is big-endian");
  check(asset_mesh_open(triangle_pmsh, triangle_pmsh_size, &m) == ASSET_OK, "native: triangle opens");
  check(asset_tex_open(rgba_ptex, rgba_ptex_size, &t) == ASSET_OK, "native: rgba opens");
  memcpy(f, m.vertices, sizeof f);
  check(memcmp(f, want, sizeof f) == 0, "native: first vertex bytes are the floats 0 1 0, 0 0 1, 0.5 0");
  memcpy(idx, m.indices, sizeof idx);
  check(memcmp(idx, want_idx, sizeof idx) == 0, "native: index bytes are the uint16 values");
  memcpy(&texel, t.texels + 4, 4);
  check(texel == 0xFF00FF00u, "native: texel 1 bytes are the uint32 0xFF00FF00");
  check(((uintptr_t)m.vertices & 15) == 0 && ((uintptr_t)t.texels & 15) == 0, "native: data pointers are 16-byte aligned");
  group("native: data is usable in place");
}

int main(void) {
  check_textures();
  check_meshes();
  check_errors();
  check_native();
  printf("asset_roundtrip: %d passed, %d failed\n", passed, failed);
  return failed ? 1 : 0;
}
