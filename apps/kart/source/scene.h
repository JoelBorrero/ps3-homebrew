/* Kart Racer's picture, built in code (no models or textures): the ground, the track ribbon with kerb stripes and
 * a chequered finish line, built once from the race's centre line; the karts' boxes; the chase camera and the light.
 * Plain C (no PS3 headers); floats only here, for drawing: the race itself (game/kart) is integers only.
 * Byte order: vertices and matrices are floats in the machine's own order, the RSX's on the PS3. */
#ifndef KART_SCENE_H
#define KART_SCENE_H

#include "engine/mat4.h"
#include "kart/track.h"

#define SCENE_SKY 0xff7aa8d8u     /* behind the horizon */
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
#define SCENE_BOX_VERTICES 36

extern const float scene_layer_colors[SCENE_LAYERS][4];
/* The karts' colours: red, blue, yellow, green; the top of each a darker shade. */
extern const float scene_kart_colors[4][4];
extern const float scene_kart_top_colors[4][4];

/* Writes every layer into out (at most max vertices) and each layer's range; returns the vertices written, or -1
 * when they do not fit. */
int scene_build_track(const struct track *t, scene_vertex *out, int max, scene_range ranges[SCENE_LAYERS]);

/* A kart's body and its darker top, in model space at their real size (2 units long along +x, 1.2 wide). */
void scene_kart_body(scene_vertex out[SCENE_BOX_VERTICES]);
void scene_kart_top(scene_vertex out[SCENE_BOX_VERTICES]);

/* A kart at (x, z) facing heading (radians, 0 along +x, growing towards +z): translate * rotate. */
mat4 scene_kart_model(float x, float z, float heading);

/* The chase camera of a kart at (x, z) facing heading: projection * view for a view of aspect width / height. */
mat4 scene_camera(float x, float z, float heading, float aspect);

/* The direction to the light, normalized, in xyz; w 0. */
void scene_light(float out[4]);

#endif
