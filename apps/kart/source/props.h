/* What stands beside Kart Racer's roads and in the distance: trees, hay and fences on HAYFIELD, rocks, ore heaps and
 * lamps in COPPER QUARRY, boards with arrows before sharp bends, four landmarks and a skyline on each track. All of it is
 * made in code, for this project, and is only seen: the race (game/kart) knows nothing of it, and karts pass through.
 * Near objects are placed by rules from the track's centre line, so they follow the road when a track changes: never near
 * the road, and never between a driver and the next PROPS_SIGHT units of road. Integers choose the places, so every
 * machine places the same objects; floats only make shapes. Plain C (no PS3 headers), so that the host tests it.
 * Byte order: vertices and palette texels are in the machine's own order, the RSX's on the PS3. */
#ifndef KART_PROPS_H
#define KART_PROPS_H

#include <stdint.h>

#include "../../../game/kart/include/kart/track.h" /* relative, so that the host lane builds props.c */

#define PROPS_VERTICES 8192 /* room for one track */
#define PROPS_MAX 160       /* objects of one track */
#define PROPS_LAP 1024      /* the longest lap, in units */
#define PROPS_SIGHT 90      /* units of road ahead that nothing hides: 3 s at top speed */

/* The palette: a texture of PROPS_COLORS x 1 texels, 0xAARRGGBB, one for each track. */
enum {
  PROPS_TRUNK,
  PROPS_LEAF, /* the rocks' sides in the quarry */
  PROPS_LEAF_LIGHT,
  PROPS_HAY,
  PROPS_HAY_DARK, /* the ore in the quarry */
  PROPS_WOOD,
  PROPS_WHITE,
  PROPS_YELLOW, /* the boards */
  PROPS_ARROW,
  PROPS_HILL,
  PROPS_HILL_LIGHT,
  PROPS_RED,
  PROPS_ROOF,
  PROPS_GREY,
  PROPS_LIGHT, /* the lamps' */
  PROPS_DARK,
  PROPS_COLORS
};
extern const uint32_t props_palette[TRACKS][PROPS_COLORS];

/* One vertex as in a .pmsh, 32 bytes: position, normal, UV (the middle of a palette texel). */
typedef struct {
  float x, y, z, nx, ny, nz, u, v;
} prop_vertex;

/* Near objects first, then what lies out of every kart's reach. */
enum {
  PROP_TREE,
  PROP_BALE,
  PROP_FENCE,
  PROP_ROCK,
  PROP_HEAP,
  PROP_LAMP,
  PROP_BOARD,
  PROP_LANDMARK,
  PROP_SKYLINE
};

/* One object: its triangles, and the circle round (x, z) and the height that hold a near one. */
struct prop {
  int kind, first, count; /* vertices */
  float x, z, r, h;
};

/* Makes the objects of track which, whose centre line is t: their vertices into out (at most max), the objects into list
 * (at most list_max, and PROPS_MAX), one after the other, near ones first. Returns the vertices written and sets *n to
 * the objects, or returns -1 when either does not fit or the lap is longer than PROPS_LAP. */
int props_build(const struct track *t, int which, prop_vertex *out, int max, struct prop *list, int list_max, int *n);

/* 1 when near object p touches the strip from a chase camera to its kart at (x, z), which faces the direction (dx, dz) of
 * length 1: that view leaves p out, or the camera would be inside it. */
int props_in_the_way(const struct prop *p, float x, float z, float dx, float dz);

/* What a view draws of the n objects in list (at most PROPS_MAX): all but those in the way of its camera, as runs of
 * vertices that follow each other. Writes them into runs, which has room for PROPS_MAX, and returns their number. */
struct prop_run {
  int first, count; /* vertices */
};
int props_runs(const struct prop *list, int n, float x, float z, float dx, float dz, struct prop_run *runs);

/* A hash of the near objects' kinds and places, for the tests: the same on every machine. */
uint32_t props_hash(const struct prop *list, int n);

#endif
