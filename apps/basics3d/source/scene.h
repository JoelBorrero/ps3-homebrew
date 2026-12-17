/* The fixed scene of 3D Basics: a camera, a pyramid and a cube, and one light; plain C (no PS3 headers).
 * tools/basics3d-reference.py repeats these numbers to draw the expected picture; docs/basics3d.md describes them.
 * Byte order: matrices and colours are floats in the machine's own order, the RSX's on the PS3. */
#ifndef BASICS3D_SCENE_H
#define BASICS3D_SCENE_H

#include "engine/mat4.h"

#define SCENE_BACKGROUND 0xff102040u /* dark blue, as in the other apps */

/* The meshes, in drawing order: the pyramid first, then the cube. */
enum { SCENE_PYRAMID = 0, SCENE_CUBE = 1, SCENE_OBJECTS = 2 };

/* What one object's draw needs: the vertex program's uniforms. */
typedef struct {
  mat4 mvp;       /* projection * view * model */
  mat4 model;     /* model to world: translate * rotate_y * rotate_x */
  float color[4]; /* base colour, alpha 1 */
} scene_object;

/* Fills out[SCENE_PYRAMID] and out[SCENE_CUBE] for a screen of aspect width / height. */
void scene_build(float aspect, scene_object out[SCENE_OBJECTS]);

/* The direction to the light, normalized, in xyz; w 0. */
void scene_light(float out[4]);

#endif
