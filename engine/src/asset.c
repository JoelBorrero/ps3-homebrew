/* Reader for .ptex and .pmsh files (engine/include/engine/asset.h). Portable C11.
 * Byte order: header fields are assembled from single bytes, so the code is the same on every host. */
#include "engine/asset.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

static uint32_t be16(const uint8_t *p) { return ((uint32_t)p[0] << 8) | p[1]; }

static uint32_t be32(const uint8_t *p) {
  return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | ((uint32_t)p[2] << 8) | p[3];
}

static float be_float(const uint8_t *p) {
  uint32_t u = be32(p);
  float f;
  memcpy(&f, &u, sizeof f);
  return f;
}

static int all_zero(const uint8_t *p, size_t n) {
  for (size_t i = 0; i < n; i++)
    if (p[i] != 0) return 0;
  return 1;
}

int asset_tex_open(const void *data, size_t size, asset_tex *out) {
  const uint8_t *p = (const uint8_t *)data;
  uint32_t w, h, pitch;
  if (p == NULL || out == NULL || size < 32) return ASSET_E_SIZE;
  if (memcmp(p, "PTEX", 4) != 0) return ASSET_E_MAGIC;
  if (be16(p + 4) != 1) return ASSET_E_VERSION;
  if (be16(p + 6) != 1) return ASSET_E_FORMAT;
  w = be16(p + 8);
  h = be16(p + 10);
  if (w < 1 || w > 4096 || h < 1 || h > 4096) return ASSET_E_RANGE;
  pitch = be32(p + 12);
  if (pitch != w * 4) return ASSET_E_RANGE;
  if (be32(p + 16) != 32) return ASSET_E_OFFSET;
  if (be32(p + 20) != pitch * h) return ASSET_E_OFFSET;
  if (!all_zero(p + 24, 8)) return ASSET_E_RESERVED;
  if ((uint64_t)32 + (uint64_t)pitch * h > size) return ASSET_E_SIZE;
  out->width = (uint16_t)w;
  out->height = (uint16_t)h;
  out->pitch = pitch;
  out->texels = p + 32;
  return ASSET_OK;
}

int asset_mesh_open(const void *data, size_t size, asset_mesh *out) {
  const uint8_t *p = (const uint8_t *)data;
  uint32_t vc, ic, i;
  uint64_t index_offset, end;
  asset_mesh m;
  if (p == NULL || out == NULL || size < 64) return ASSET_E_SIZE;
  if (memcmp(p, "PMSH", 4) != 0) return ASSET_E_MAGIC;
  if (be16(p + 4) != 1) return ASSET_E_VERSION;
  if (be16(p + 6) != 1) return ASSET_E_FORMAT;
  vc = be32(p + 8);
  ic = be32(p + 12);
  if (vc < 1 || vc > 65535) return ASSET_E_RANGE;
  if (ic < 3 || ic % 3 != 0 || ic > 0x7FFFFFFFu) return ASSET_E_RANGE;
  if (be32(p + 16) != 64) return ASSET_E_OFFSET;
  index_offset = 64 + (uint64_t)vc * 32;
  if (be32(p + 20) != index_offset) return ASSET_E_OFFSET;
  if (!all_zero(p + 48, 16)) return ASSET_E_RESERVED;
  end = index_offset + (((uint64_t)ic * 2 + 3) & ~(uint64_t)3);
  if (end > size) return ASSET_E_SIZE;
  m.vertex_count = vc;
  m.index_count = ic;
  m.vertices = p + 64;
  m.indices = p + index_offset;
  for (i = 0; i < 3; i++) {
    m.bounds_min[i] = be_float(p + 24 + 4 * i);
    m.bounds_max[i] = be_float(p + 36 + 4 * i);
  }
  for (i = 0; i < ic; i++)
    if (be16(m.indices + 2 * (size_t)i) >= vc) return ASSET_E_INDEX;
  *out = m;
  return ASSET_OK;
}

void asset_mesh_vertex(const asset_mesh *m, uint32_t i, float out[8]) {
  const uint8_t *v = m->vertices + 32 * (size_t)i;
  for (int k = 0; k < 8; k++) out[k] = be_float(v + 4 * k);
}

uint16_t asset_mesh_index(const asset_mesh *m, uint32_t i) { return (uint16_t)be16(m->indices + 2 * (size_t)i); }

uint32_t asset_tex_texel(const asset_tex *t, uint32_t x, uint32_t y) {
  const uint8_t *p;
  if (x >= t->width || y >= t->height) return 0;
  p = t->texels + (size_t)y * t->pitch + 4 * (size_t)x;
  return be32(p);
}
