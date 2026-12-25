/* The race tracks (game/kart/src/track.c): each a closed centre line of 24 hand-placed control points, written for this
 * project, and a width. Everything per segment (direction, length, cumulative distance) is derived in fixed point at
 * start-up. A new track is one more number here, a name and a row of points in track.c, and a row of colours in
 * apps/kart/source/scene.c. Portable C11, integers only.
 * Coordinates: x and z in the ground plane (world y is up), Q16.16 units. A heading of 0 points along +x; it grows
 * towards +z, which is a right turn for a driver with y up.
 * Byte order: plain integers in the machine's own order. */
#ifndef KART_TRACK_H
#define KART_TRACK_H

#include <stdint.h>

#define TRACK_POINTS 24
#define TRACK_WIDTH 12   /* units, the asphalt from edge to edge */
#define TRACK_MARGIN 4   /* non-adjacent segments are more than TRACK_WIDTH + TRACK_MARGIN apart */
#define TRACK_WORLD_MARGIN 40 /* the world rectangle: the points' bounds plus this, in units */

enum { TRACK_HAYFIELD = 0, TRACK_COPPER_QUARRY = 1, TRACKS = 2 };

/* For the screen: capitals, at most 13 characters. */
extern const char *const track_names[TRACKS];

/* Each track's control points in whole units, segment i runs from point i to point i + 1 (the last back to point 0).
 * The finish line is at point 0, across segment 0's start. */
extern const int16_t track_points[TRACKS][TRACK_POINTS][2];

struct track {
  int32_t px[TRACK_POINTS], pz[TRACK_POINTS];     /* point i, Q16.16 */
  int32_t dirx[TRACK_POINTS], dirz[TRACK_POINTS]; /* segment i's unit direction, Q16.16 */
  int32_t len[TRACK_POINTS];                      /* segment i's length, Q16.16 */
  int32_t cum[TRACK_POINTS];                      /* distance along the lap at point i, Q16.16 (cum[0] = 0) */
  int32_t length;                                 /* the lap, Q16.16 */
  int32_t half_width;                             /* Q16.16 */
  int32_t min_x, max_x, min_z, max_z;             /* the world rectangle, Q16.16 */
};

/* Where a position is relative to the centre line. */
struct track_pos {
  int32_t seg;     /* the nearest segment in the search window */
  int32_t along;   /* distance along that segment, clamped to 0 .. len */
  int32_t dist;    /* distance along the lap: cum[seg] + along, 0 .. length */
  int64_t dist2;   /* squared distance to the segment, Q32.32 */
  int32_t on_track; /* 1 when that distance is at most half_width */
};

/* Derives t from the points of track which. Returns 0, or -1 when there is no such track, two segments that do not
 * share a point are no more than TRACK_WIDTH + TRACK_MARGIN apart (or cross), or a segment has no length. */
int track_init(struct track *t, int which);

/* The squared distance (Q32.32) between segments i and j (0 when they cross). */
int64_t track_segment_gap2(const struct track *t, int i, int j);

/* Finds the segment nearest to (x, z) among hint - 2 .. hint + 2 (modulo TRACK_POINTS), never the whole track, so
 * the answer cannot jump across the infield. Ties go to the first in that order. */
void track_locate(const struct track *t, int32_t x, int32_t z, int32_t hint, struct track_pos *out);

/* The whole track, for the physics: the segment nearest to (x, z) among all of them (ties go to the lower index)
 * in *seg, and 1 when (x, z) is on its asphalt (within half_width), else 0. Never used to count laps. */
int track_on_asphalt(const struct track *t, int32_t x, int32_t z, int32_t *seg);

/* The point on the centre line at distance d along the lap (taken modulo the lap), offset sideways by side units
 * (Q16.16, positive to the right of the direction of travel). */
void track_point_at(const struct track *t, int32_t d, int32_t side, int32_t *x, int32_t *z);

#endif
