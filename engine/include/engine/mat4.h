/* 4x4 float matrices for 3D (engine/src/mat4.c). Portable C11.
 * Layout: row-major, element (row r, column c) at m[r * 4 + c], for column vectors: v' = M v. Uploaded as is (16
 * floats, row by row) to a Cg float4x4 uniform, it is the matrix of mul(M, v).
 * Conventions: right-handed world, y up; the camera looks along its -z; clip space is OpenGL's (z from -w to w).
 * Byte order: floats in the machine's own order; on the PS3 that is the RSX's big-endian order. */
#ifndef ENGINE_MAT4_H
#define ENGINE_MAT4_H

typedef struct {
  float m[16];
} mat4;

mat4 mat4_identity(void);

/* a * b: the matrix that applies b first, then a. */
mat4 mat4_mul(mat4 a, mat4 b);

mat4 mat4_translate(float x, float y, float z);

/* Rotations by rad radians, counter-clockwise looking from the positive axis towards the origin. */
mat4 mat4_rotate_x(float rad);
mat4 mat4_rotate_y(float rad);

/* OpenGL's perspective projection: vertical field of view fovy_rad, aspect width / height, near and far planes at
 * distances znear and zfar (both > 0) in front of the camera. A point on the axis at -znear maps to NDC z -1, at -zfar
 * to +1. */
mat4 mat4_perspective(float fovy_rad, float aspect, float znear, float zfar);

/* The view matrix of a camera at eye looking at target, with up roughly up: maps eye to the origin and target onto
 * the -z axis, up into the y-z plane (right-handed, x to the right). */
mat4 mat4_look_at(const float eye[3], const float target[3], const float up[3]);

/* out = m * v. out must not alias v. */
void mat4_mul_vec4(const mat4 *m, const float v[4], float out[4]);

#endif
