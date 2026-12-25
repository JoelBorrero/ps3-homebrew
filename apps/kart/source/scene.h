/* Kart Racer's track pictures, built in code, with each track's colours: the ground, the track ribbon with kerb stripes
 * and a chequered finish line, built once from the track's centre line; the small map of the select; the karts' model
 * matrix, the chase camera and the light. The karts themselves are the drivers' meshes from packs (packs.h).
 * Plain C (no PS3 headers); floats only here, for drawing: the race itself (game/kart) is integers only.
 * Byte order: vertices and matrices are floats in the machine's own order, the RSX's on the PS3. */
#ifndef KART_SCENE_H
#define KART_SCENE_H

#include "engine/mat4.h"

#include "../../../game/kart/include/kart/track.h" /* relative, so that the host lane builds scene.c */

#define SCENE_DIVIDER 0xff404040u /* the dividers and, with 3 players, the empty quadrant */
#define SCENE_GAP 4               /* divider width in pixels */

/* One lit vertex: position and normal, 24 bytes (the stride). */
typedef struct {
  float x, y, z, nx, ny, nz;
} scene_vertex;

/* The flat layers, drawn in this order with no depth test (they lie on the ground, each over the one before). */
enum {
  SCENE_GROUND,
  SCENE_ASPHALT,
  SCENE_KERB_RED,
  SCENE_KERB_WHITE,
  SCENE_FINISH_WHITE,
  SCENE_FINISH_BLACK,
  SCENE_LAYERS
};

typedef struct {
  int first, count; /* vertices */
} scene_range;

#define SCENE_TRACK_VERTICES 8192 /* room for every layer */

/* Each track's colours: the sky behind the horizon (0xAARRGGBB) and the layers. */
extern const uint32_t scene_sky[TRACKS];
extern const float scene_layer_colors[TRACKS][SCENE_LAYERS][4];

/* Writes every layer into out (at most max vertices) and each layer's range; returns the vertices written, or -1
 * when they do not fit. */
int scene_build_track(const struct track *t, scene_vertex *out, int max, scene_range ranges[SCENE_LAYERS]);

/* The small map: where dot i of n lies in a square of size pixels, x right and y down. The dots are evenly spaced along
 * the centre line, dot 0 on the finish line. The track keeps its shape and fills the square's longer side. */
void scene_map_dot(const struct track *t, int i, int n, int size, int *x, int *y);

/* A kart at (x, z) facing heading (radians, 0 along +x, growing towards +z): translate * rotate. */
mat4 scene_kart_model(float x, float z, float heading);

/* The chase camera of a kart at (x, z) facing heading: projection * view for a view of aspect width / height. */
mat4 scene_camera(float x, float z, float heading, float aspect);

/* The direction to the light, normalized, in xyz; w 0. */
void scene_light(float out[4]);

#endif
