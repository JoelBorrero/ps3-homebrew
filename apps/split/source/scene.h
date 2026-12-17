/* The fixed scene of Split-Screen: 17 objects (a ring of 16 cubes and pyramids around one cube), one light, and the
 * cameras of the 4 players; plain C (no PS3 headers). tools/split-reference.py repeats these numbers to draw the
 * expected picture; docs/split.md describes them.
 * Byte order: matrices and colours are floats in the machine's own order, the RSX's on the PS3. */
#ifndef SPLIT_SCENE_H
#define SPLIT_SCENE_H

#include "engine/mat4.h"

#define SCENE_BACKGROUND 0xff102040u /* dark blue, as in the other apps */
#define SCENE_DIVIDER 0xff404040u    /* grey: the dividers and, with 3 players, the empty quadrant */
#define SCENE_GAP 4                  /* divider width in pixels */

/* The counter: white text at scale 2 with its pen at the top-left of the whole screen. */
#define SCENE_COUNTER_X 8
#define SCENE_COUNTER_Y 8
#define SCENE_COUNTER_SCALE 2

/* The meshes of source/models.h. */
enum { SCENE_MESH_CUBE = 0, SCENE_MESH_PYRAMID = 1, SCENE_MESHES = 2 };

#define SCENE_RING 16                   /* objects on the ring */
#define SCENE_OBJECTS (SCENE_RING + 1) /* the ring, then the centre cube */
#define SCENE_PLAYERS 4

/* One object: its mesh, model matrix (a translation only: the meshes keep their own size and orientation) and base
 * colour (alpha 1). */
typedef struct {
  int mesh;
  mat4 model;
  float color[4];
} scene_object;

/* Fills out[0] to out[SCENE_OBJECTS - 1] in drawing order: ring object i (0 to 15) at angle 22.5 degrees * i, at
 * (6 sin a, 0, 6 cos a), a cube for even i and a pyramid for odd i; then the cube at the centre. */
void scene_build(scene_object out[SCENE_OBJECTS]);

/* Player k's (0 to 3) projection * view for a rectangle of aspect width / height: the eye at angle 90 degrees * k,
 * (9 sin a, 2.5, 9 cos a), looking at the centre, y up; 55 degree vertical field of view, near 0.5, far 40. */
mat4 scene_camera(int player, float aspect);

/* The direction to the light, normalized, in xyz; w 0. */
void scene_light(float out[4]);

#endif
