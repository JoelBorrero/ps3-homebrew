/* The drawing calls of libdragon, the open library for the Nintendo 64, that the games in ports/ make, on SDL2 (ticket 060).
 * Written for this project from the games' calls and from what their pictures must show. Nothing is copied from libdragon, its
 * code or its headers, and there is only what a game calls: README.md. The rest is in n64.c.
 *
 * A picture's palette, its place in the texture memory and the drawing modes mean nothing here: a sprite is one RGBA texture,
 * and what is clear in it stays clear. Those calls are empty. */
#ifndef PORTS_LIBDRAGON_H
#define PORTS_LIBDRAGON_H

#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL.h>

#define assertf(condition, ...) assert(condition)

/* ---- The game's own part: what n64.c needs from it, and what it gives */

/* The renderer, set before the first sprite is loaded. Everything is drawn to its present target, 320x240. */
extern SDL_Renderer *n64_renderer;
/* The bytes of sprite <name>, "RGBA", width and height as two big-endian 16-bit numbers, then the pixels. The size is checked by
 * sprite_load, which frees them with SDL_free. Never NULL: the program ends with a message instead. */
uint8_t *n64_read_sprite(const char *name, size_t *size);
/* Ends the program with a message about the sprite. */
void n64_bad_sprite(const char *name);

/* ---- Pictures */

typedef struct { uint8_t r, g, b, a; } color_t;
#define RGBA32(red, green, blue, alpha) ((color_t){(red), (green), (blue), (alpha)})

typedef struct {
    int width, height;
    SDL_Texture *texture;
    uint8_t *solid;             /* for each row, whether nothing shows through it */
    uint8_t *data;              /* the pixels from byte 8 on */
} sprite_t;

typedef struct { sprite_t *sprite; } surface_t;

/* <path> is "rom:/<folder>/<name>.<format>.sprite". */
sprite_t *sprite_load(const char *path);
void sprite_free(sprite_t *sprite);

static inline surface_t sprite_get_pixels(sprite_t *sprite)
{
    return (surface_t){sprite};
}

#define sprite_get_palette(sprite) 0
#define surface_free(surface) ((void)0)

/* ---- Drawing, in the order of the calls */

static inline int display_get_width(void)
{
    return 320;
}

static inline int display_get_height(void)
{
    return 240;
}

typedef enum { TILE0, TILE1, TILE2, TILE3, TILE4, TILE5, TILE6, TILES } rdpq_tile_t;

typedef struct {
    struct {
        int repeats;            /* not read: a tile always repeats */
        bool mirror;            /* every second one is mirrored */
    } s, t;
    int tmem_addr, palette;     /* not read */
} rdpq_texparms_t;

typedef struct {
    int s0, t0, width, height;  /* the part; a width or height of 0 is the rest of the picture */
    int cx, cy;                 /* the point of the part that comes to x, y, and that it turns around */
    float scale_x, scale_y;     /* 0 is 1 */
    float theta;                /* radians */
} rdpq_blitparms_t;

/* Makes the part [s0, s1) x [t0, t1) of a picture a tile. Returns 0, the texture memory it takes. */
int rdpq_tex_upload_sub(rdpq_tile_t tile, const surface_t *surface, const rdpq_texparms_t *parms, int s0, int t0, int s1, int t1);
int rdpq_tex_upload(rdpq_tile_t tile, const surface_t *surface, const rdpq_texparms_t *parms);
int rdpq_sprite_upload(rdpq_tile_t tile, sprite_t *sprite, const rdpq_texparms_t *parms);

/* Fills the rectangle with a tile that repeats; s, t is the texel at x0, y0. */
void rdpq_texture_rectangle(rdpq_tile_t tile, float x0, float y0, float x1, float y1, float s, float t);
/* Draws a sprite or a part of it. */
void rdpq_sprite_blit(sprite_t *sprite, float x, float y, const rdpq_blitparms_t *parms);

void rdpq_set_mode_fill(color_t color);
void rdpq_fill_rectangle(float x0, float y0, float x1, float y1);

/* A textured triangle: x, y, s, t and 1/w of each corner. No general one is here: a game that needs it brings its own. */
extern const int TRIFMT_TEX;
void rdpq_triangle(const int *format, const float *v1, const float *v2, const float *v3);
/* The sprite of a tile, for such a function. */
const sprite_t *n64_tile_sprite(rdpq_tile_t tile);

#define rdpq_tex_upload_tlut(...) ((void)0)
#define rdpq_tex_multi_begin() ((void)0)
#define rdpq_tex_multi_end() ((void)0)
#define rdpq_mode_tlut(mode) ((void)0)
#define rdpq_mode_blender(blender) ((void)0)
#define rdpq_set_mode_copy(transparency) ((void)0)
#define rdpq_set_mode_standard() ((void)0)

#endif
