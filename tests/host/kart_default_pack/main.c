/* Host test for the built-in default pack (ticket 019): opens assets/packs/default, built by generate.sh with
 * tools/make-pack.py --c-array (default_pack.h in the lane's temporary folder, never committed), with the game's pack
 * reader (game/kart/src/pack.c) and checks the four drivers: names, HUD colours, mesh budgets (at most 1,500 vertices
 * and 4,500 indices each), every vertex inside kart space (x -1.5..1.5, y 0..1.5, z -1..1) with a unit normal and a UV
 * inside the texture, 128x128 textures and 64x64 portraits. The pack is opened from an exact-size malloc copy.
 * Prints what it checks; exits 0 only when all pass. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../../engine/src/asset.c"
#include "../../../game/kart/src/pack.c"

#include "default_pack.h"

static int failures;

static void check(int ok, const char *what) {
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) failures++;
}

static const char *const names[4] = {"Bolt", "Dulce", "Vera Post", "Basalt"};
static const uint32_t colors[4] = {0x1fa5a0u, 0xe0782au, 0xf2c718u, 0x8a4fd8u};

/* Every vertex of a mesh is inside kart space, its normal is unit length and its UV inside 0..1. */
static int mesh_ok(const asset_mesh *m) {
  float v[8];
  for (uint32_t i = 0; i < m->vertex_count; i++) {
    asset_mesh_vertex(m, i, v);
    if (!(v[0] >= -1.5f && v[0] <= 1.5f && v[1] >= 0.0f && v[1] <= 1.5f && v[2] >= -1.0f && v[2] <= 1.0f)) return 0;
    const float n2 = v[3] * v[3] + v[4] * v[4] + v[5] * v[5];
    if (!(n2 > 0.9999f && n2 < 1.0001f)) return 0;
    if (!(v[6] > 0.0f && v[6] < 1.0f && v[7] > 0.0f && v[7] < 1.0f)) return 0;
  }
  for (uint32_t i = 0; i < m->index_count; i++)
    if (asset_mesh_index(m, i) >= m->vertex_count) return 0;
  return 1;
}

int main(void) {
  char line[160];
  uint8_t *copy = (uint8_t *)malloc(default_kpk_size);
  if (copy == NULL) return 1;
  memcpy(copy, default_kpk, default_kpk_size);
  struct pack pk;
  const int rc = pack_open(copy, default_kpk_size, &pk);
  snprintf(line, sizeof line, "the default pack (%lu bytes) opens: %s", default_kpk_size,
           rc == PACK_OK ? "ok" : pack_error_text(rc));
  check(rc == PACK_OK, line);
  if (rc == PACK_OK) {
    check(strcmp(pk.name, "Default Karts") == 0, "pack name is Default Karts");
    check(pk.drivers == 4, "4 drivers");
    for (int d = 0; d < 4 && d < pk.drivers; d++) {
      const struct pack_driver *dr = &pk.driver[d];
      snprintf(line, sizeof line, "driver %d is %s, colour %06x", d + 1, names[d], (unsigned)colors[d]);
      check(strcmp(dr->name, names[d]) == 0 && dr->color == colors[d], line);
      snprintf(line, sizeof line, "%s: %u vertices and %u indices, at most 1500 and 4500", names[d],
               (unsigned)dr->mesh.vertex_count, (unsigned)dr->mesh.index_count);
      check(dr->mesh.vertex_count <= 1500 && dr->mesh.index_count <= 4500 && dr->mesh.index_count % 3 == 0, line);
      snprintf(line, sizeof line, "%s: every vertex in kart space, unit normals, UVs inside the texture", names[d]);
      check(mesh_ok(&dr->mesh), line);
      snprintf(line, sizeof line, "%s: texture 128x128, portrait 64x64", names[d]);
      check(dr->texture.width == 128 && dr->texture.height == 128 && dr->portrait.width == 64 &&
                dr->portrait.height == 64,
            line);
      snprintf(line, sizeof line, "%s: the portrait's border is the driver's colour", names[d]);
      check(asset_tex_texel(&dr->portrait, 0, 0) == (0xFF000000u | colors[d]), line);
      for (int e = 0; e < d; e++) {
        snprintf(line, sizeof line, "%s has its own mesh and texture (not %s's)", names[d], names[e]);
        check(dr->mesh.vertices != pk.driver[e].mesh.vertices && dr->texture.texels != pk.driver[e].texture.texels,
              line);
      }
    }
  }
  free(copy);
  printf("%s: %d failure%s\n", failures ? "FAIL" : "ok  ", failures, failures == 1 ? "" : "s");
  return failures ? 1 : 0;
}
