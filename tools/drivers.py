#!/usr/bin/env python3
"""drivers: Kart Racer's four original drivers (ticket 019), built in code. Briefs and pictures: docs/drivers.md.

  drivers.py --check     checks the four drivers (bounds, budgets, normals, UVs, signature parts, widths, colours)

tools/default-pack.py imports this module to write assets/packs/default/; tools/pack-preview.py imports it for its
rasteriser. Each driver is one mesh (kart and driver together) made of a few primitives (boxes, bevelled boxes,
tapered boxes, prisms, low-segment cylinders, cones and UV spheres), flat-shaded, with a 128x128 palette atlas and a
64x64 portrait drawn with filled shapes.

Model space is 018's kart space: +x forward, y up, origin on the ground at the kart's centre, inside x -1.5..1.5,
y 0..1.5, z -1..1. Budget: at most 1,500 vertices and 4,500 indices per driver.

Reproducible on every machine: nothing on an output path calls the maths library. Angles come from a table of
literal cosines (steps of 7.5 degrees), square roots are integer square roots (math.isqrt), positions and UVs are
snapped to a 1/4096 grid, and the rasteriser works in integers (vertices in 1/16 pixel, edge functions with a
top-left rule, integer inverse depth with strict ties, integer shading). Only + - * / and round() touch floats.
Python 3 standard library only.
"""
import math
import sys

TEX = 128          # atlas side
CELL = 8           # flat colour cells: 16 x 8 cells of 8x8 texels in rows 0..63
REGION = 32        # painted regions: 4 x 2 regions of 32x32 texels in rows 64..127
GRID = 4096.0      # positions and UVs are multiples of 1/4096
MAX_VERTICES = 1500
MAX_INDICES = 4500
SPACE = ((-1.5, 1.5), (0.0, 1.5), (-1.0, 1.0))

# The game's light (apps/kart/source/scene.c scene_light: 0.35, 0.9, 0.25 normalized), as literals.
LIGHT = (0.3508782949819598, 0.902258472810754, 0.25062735355854276)
COT30 = 1.7320508075688772  # 1 / tan(30 degrees): the game's field of view is 60 degrees

# cos(k * 7.5 degrees) for k = 0..12, literals; every other angle in steps of 7.5 degrees follows by symmetry.
_CQ = (1.0, 0.9914448613738104, 0.9659258262890683, 0.9238795325112867, 0.8660254037844387, 0.7933533402912352,
       0.7071067811865476, 0.6087614290087207, 0.5, 0.38268343236508984, 0.25881904510252074, 0.1305261922200517,
       0.0)


def cs(k):
    """(cos, sin) of k * 7.5 degrees, exact symmetric values from the literal table."""
    k %= 48
    if k <= 12:
        return _CQ[k], _CQ[12 - k]
    if k <= 24:
        return -_CQ[24 - k], _CQ[k - 12]
    if k <= 36:
        return -_CQ[k - 24], -_CQ[36 - k]
    return _CQ[48 - k], -_CQ[k - 36]


def sqrt(x):
    """A square root from an integer square root: floor(sqrt(x) * 2^52) / 2^52, the same on every machine."""
    if x <= 0.0:
        return 0.0
    return math.isqrt(int(x * 2.0 ** 104)) / 2.0 ** 52


def snap(v):
    return round(v * GRID) / GRID


def sub(a, b):
    return (a[0] - b[0], a[1] - b[1], a[2] - b[2])


def dot(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def unit(a):
    n = sqrt(dot(a, a))
    return (a[0] / n, a[1] / n, a[2] / n)


def rgb(hex6):
    return tuple(int(hex6[i:i + 2], 16) for i in (0, 2, 4))


# ---------------------------------------------------------------------------------------------------------------
# Primitives: lists of convex polygons in local space (any cyclic order; the builder orients them outwards)

def prim_box(hx, hy, hz):
    f = []
    for ax in range(3):
        for s in (-1, 1):
            b, c = (ax + 1) % 3, (ax + 2) % 3
            poly = []
            for ub, uc in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                p = [0.0, 0.0, 0.0]
                p[ax], p[b], p[c] = s, ub, uc
                poly.append((p[0] * hx, p[1] * hy, p[2] * hz))
            f.append(poly)
    return f


def prim_bevel(hx, hy, hz, d):
    """A box with every edge chamfered by d: 6 faces, 12 edge strips, 8 corner triangles."""
    h = (hx, hy, hz)
    f = []
    for ax in range(3):
        b, c = (ax + 1) % 3, (ax + 2) % 3
        for s in (-1, 1):
            poly = []
            for ub, uc in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                p = [0.0, 0.0, 0.0]
                p[ax], p[b], p[c] = s * h[ax], ub * (h[b] - d), uc * (h[c] - d)
                poly.append(tuple(p))
            f.append(poly)
    for i in range(3):
        j, k = (i + 1) % 3, (i + 2) % 3
        for si in (-1, 1):
            for sj in (-1, 1):
                poly = []
                for (ei, ej), sk in (((0, d), -1), ((0, d), 1), ((d, 0), 1), ((d, 0), -1)):
                    p = [0.0, 0.0, 0.0]
                    p[i], p[j], p[k] = si * (h[i] - ei), sj * (h[j] - ej), sk * (h[k] - d)
                    poly.append(tuple(p))
                f.append(poly)
    for sx in (-1, 1):
        for sy in (-1, 1):
            for sz in (-1, 1):
                f.append([(sx * (hx - d), sy * (hy - d), sz * hz), (sx * hx, sy * (hy - d), sz * (hz - d)),
                          (sx * (hx - d), sy * hy, sz * (hz - d))])
    return f


def prim_oct(hx, hy, hz, d, axis):
    """A box with only its 4 edges along `axis` ('x', 'y' or 'z') chamfered by d: an octagonal prism."""
    h = (hx, hy, hz)
    ax = 'xyz'.index(axis)
    b, c = (ax + 1) % 3, (ax + 2) % 3
    ring = [(h[b] - d, h[c]), (h[b], h[c] - d), (h[b], -(h[c] - d)), (h[b] - d, -h[c]),
            (-(h[b] - d), -h[c]), (-h[b], -(h[c] - d)), (-h[b], h[c] - d), (-(h[b] - d), h[c])]
    caps = []
    for s in (-1, 1):
        poly = []
        for u, v in ring:
            p = [0.0, 0.0, 0.0]
            p[ax], p[b], p[c] = s * h[ax], u, v
            poly.append(tuple(p))
        caps.append(poly)
    f = list(caps)
    for i in range(8):
        j = (i + 1) % 8
        f.append([caps[0][i], caps[0][j], caps[1][j], caps[1][i]])
    return f


def prim_tbox(bx, bz, tx, tz, hy):
    """A tapered box: bottom half sizes (bx, bz) at -hy, top (tx, tz) at +hy."""
    bot = [(-bx, -hy, -bz), (bx, -hy, -bz), (bx, -hy, bz), (-bx, -hy, bz)]
    top = [(-tx, hy, -tz), (tx, hy, -tz), (tx, hy, tz), (-tx, hy, tz)]
    f = [bot, top]
    for i in range(4):
        j = (i + 1) % 4
        f.append([bot[i], bot[j], top[j], top[i]])
    return f


def prim_cyl(r0, r1, h, n, phase=0):
    """A frustum along local y from -h/2 (radius r0) to +h/2 (radius r1), n sides (n divides 48), the first
    vertex at phase * 7.5 degrees. r1 = 0 makes a cone."""
    step = 48 // n
    ring = [cs(phase + j * step) for j in range(n)]
    bot = [(r0 * c, -h / 2, r0 * s) for c, s in ring]
    top = [(r1 * c, h / 2, r1 * s) for c, s in ring]
    f = []
    if r0 > 0:
        f.append(bot)
    if r1 > 0:
        f.append(top)
    for j in range(n):
        k = (j + 1) % n
        if r1 > 0:
            f.append([bot[j], bot[k], top[k], top[j]])
        else:
            f.append([bot[j], bot[k], (0.0, h / 2, 0.0)])
    return f


def prim_sphere(rx, ry, rz, nlon, nlat):
    """A UV sphere (ellipsoid) with nlon sides (divides 48) and nlat bands (divides 24)."""
    ls, bs = 48 // nlon, 24 // nlat
    rings = []
    for i in range(nlat + 1):
        cy, sy = cs(i * bs)
        rings.append([(rx * sy * cs(j * ls)[0], ry * cy, rz * sy * cs(j * ls)[1]) for j in range(nlon)])
    f = []
    for i in range(nlat):
        for j in range(nlon):
            k = (j + 1) % nlon
            if i == 0:
                f.append([(0.0, ry, 0.0), rings[1][k], rings[1][j]])
            elif i == nlat - 1:
                f.append([rings[i][j], rings[i][k], (0.0, -ry, 0.0)])
            else:
                f.append([rings[i][j], rings[i][k], rings[i + 1][k], rings[i + 1][j]])
    return f


def prim_prism(poly, hz):
    """A convex polygon in local x-y extruded along z from -hz to +hz."""
    back = [(x, y, -hz) for x, y in poly]
    front = [(x, y, hz) for x, y in poly]
    f = [back, front]
    for i in range(len(poly)):
        j = (i + 1) % len(poly)
        f.append([back[i], back[j], front[j], front[i]])
    return f


# ---------------------------------------------------------------------------------------------------------------
# Rotations in steps of 7.5 degrees

def rotate(p, axis, k):
    c, s = cs(k)
    x, y, z = p
    if axis == 'x':
        return (x, y * c - z * s, y * s + z * c)
    if axis == 'y':
        return (x * c + z * s, y, -x * s + z * c)
    return (x * c - y * s, x * s + y * c, z)


def transform(p, rot, at):
    for axis, k in rot:
        p = rotate(p, axis, k)
    return (p[0] + at[0], p[1] + at[1], p[2] + at[2])


# Axis turns for cylinders (whose axis is local y): AX['x'] points it along +x, AX['z'] along +z.
AX = {'y': (), 'x': (('z', -12),), 'z': (('x', 12),)}


# ---------------------------------------------------------------------------------------------------------------
# Canvas: filled shapes at pixel centres (for the atlas, the portraits and the preview)

class Canvas:
    def __init__(self, w, h, fill):
        self.w, self.h = w, h
        self.px = [tuple(fill)] * (w * h)

    def get(self, x, y):
        return self.px[y * self.w + x]

    def put(self, x, y, c):
        if 0 <= x < self.w and 0 <= y < self.h:
            self.px[y * self.w + x] = tuple(c)

    def rect(self, x0, y0, x1, y1, c):
        for y in range(max(0, y0), min(self.h, y1)):
            for x in range(max(0, x0), min(self.w, x1)):
                self.px[y * self.w + x] = tuple(c)

    def shape(self, inside, x0, y0, x1, y1, c):
        for y in range(max(0, int(y0)), min(self.h, int(y1) + 1)):
            for x in range(max(0, int(x0)), min(self.w, int(x1) + 1)):
                if inside(x + 0.5, y + 0.5):
                    self.px[y * self.w + x] = tuple(c)

    def ellipse(self, cx, cy, rx, ry, c):
        def inside(x, y):
            dx, dy = (x - cx) / rx, (y - cy) / ry
            return dx * dx + dy * dy <= 1.0
        self.shape(inside, cx - rx - 1, cy - ry - 1, cx + rx + 1, cy + ry + 1, c)

    def circle(self, cx, cy, r, c):
        self.ellipse(cx, cy, r, r, c)

    def poly(self, pts, c):
        """A simple polygon (any winding), even-odd rule."""
        def inside(x, y):
            odd = False
            n = len(pts)
            for i in range(n):
                ax, ay = pts[i]
                bx, by = pts[(i + 1) % n]
                if (ay > y) != (by > y):
                    xc = ax + (y - ay) * (bx - ax) / (by - ay)
                    if x < xc:
                        odd = not odd
            return odd
        xs, ys = [p[0] for p in pts], [p[1] for p in pts]
        self.shape(inside, min(xs) - 1, min(ys) - 1, max(xs) + 1, max(ys) + 1, c)

    def line(self, ax, ay, bx, by, width, c):
        """A thick segment with round ends."""
        r2 = width * width / 4.0
        dx, dy = bx - ax, by - ay
        l2 = dx * dx + dy * dy

        def inside(x, y):
            t = ((x - ax) * dx + (y - ay) * dy) / l2 if l2 > 0 else 0.0
            t = 0.0 if t < 0.0 else 1.0 if t > 1.0 else t
            ex, ey = x - (ax + t * dx), y - (ay + t * dy)
            return ex * ex + ey * ey <= r2
        r = width / 2 + 1
        self.shape(inside, min(ax, bx) - r, min(ay, by) - r, max(ax, bx) + r, max(ay, by) + r, c)

    def blit(self, other, x0, y0):
        for y in range(other.h):
            for x in range(other.w):
                self.put(x0 + x, y0 + y, other.px[y * other.w + x])

    def rows(self, alpha=True):
        return [[p + (255,) if alpha else p for p in self.px[y * self.w:(y + 1) * self.w]] for y in range(self.h)]


def mix(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t + 0.5) for i in range(3))


# ---------------------------------------------------------------------------------------------------------------
# The mesh builder

class Model:
    """Collects faces for one driver. palette: name -> (r, g, b) in flat cells; paints: name -> function drawing a
    32x32 Canvas, in painted regions."""

    def __init__(self, palette, paints):
        if len(palette) > 128 or len(paints) > 8:
            raise ValueError('too many colours or paints')
        self.palette = dict(palette)
        self.paints = dict(paints)
        self.cell = {name: i for i, name in enumerate(self.palette)}
        self.region = {name: i for i, name in enumerate(self.paints)}
        self.verts, self.idx, self.tri_part, self.tri_rect = [], [], [], []

    def rect_of(self, mat):
        if mat in self.cell:
            i = self.cell[mat]
            return ('flat', (i % 16) * CELL, (i // 16) * CELL, CELL, CELL)
        if mat in self.region:
            i = self.region[mat]
            return ('paint', (i % 4) * REGION, 64 + (i // 4) * REGION, REGION, REGION)
        raise KeyError(mat)

    def add(self, faces, mat, part='body', rot=(), at=(0.0, 0.0, 0.0)):
        pts = [p for f in faces for p in f]
        lc = tuple(sum(p[k] for p in pts) / len(pts) for k in range(3))
        lo = tuple(min(p[k] for p in pts) for k in range(3))
        hi = tuple(max(p[k] for p in pts) for k in range(3))
        wc = transform(lc, rot, at)
        for face in faces:
            world = []
            for p in face:
                q = transform(p, rot, at)
                world.append((snap(q[0]), max(0.0, snap(q[1])), snap(q[2])))
            n = newell(world)
            if dot(n, n) == 0.0:
                continue
            fc = tuple(sum(p[k] for p in world) / len(world) for k in range(3))
            local = list(face)
            if dot(n, sub(fc, wc)) < 0.0:
                world.reverse()
                local.reverse()
                n = (-n[0], -n[1], -n[2])
            n = unit(n)
            ln = newell(local)
            lfc = tuple(sum(p[k] for p in local) / len(local) for k in range(3))
            if dot(ln, sub(lfc, lc)) < 0.0:
                ln = (-ln[0], -ln[1], -ln[2])
            m = mat.get(face_key(ln), mat['default']) if isinstance(mat, dict) else mat
            kind, rx, ry, rw, rh = rect = self.rect_of(m)
            uvs = []
            for p in local:
                if kind == 'flat':
                    uvs.append(((rx + rw / 2) / TEX, (ry + rh / 2) / TEX))
                else:
                    s, t = paint_st(face_key(ln), p, lo, hi)
                    uvs.append((snap((rx + 0.5 + s * (rw - 1)) / TEX), snap((ry + 0.5 + t * (rh - 1)) / TEX)))
            base = len(self.verts)
            for p, uv in zip(world, uvs):
                self.verts.append(p + n + uv)
            for i in range(1, len(world) - 1):
                c = cross(sub(world[i], world[0]), sub(world[i + 1], world[0]))
                if dot(c, c) == 0.0:
                    continue
                self.idx += [base, base + i, base + i + 1]
                self.tri_part.append(part)
                self.tri_rect.append(rect)

    def texture(self):
        c = Canvas(TEX, TEX, (24, 24, 28))
        for name, i in self.cell.items():
            c.rect((i % 16) * CELL, (i // 16) * CELL, (i % 16 + 1) * CELL, (i // 16 + 1) * CELL, self.palette[name])
        for name, i in self.region.items():
            r = Canvas(REGION, REGION, (0, 0, 0))
            self.paints[name](r)
            c.blit(r, (i % 4) * REGION, 64 + (i // 4) * REGION)
        return c


def newell(poly):
    nx = ny = nz = 0.0
    for i in range(len(poly)):
        a, b = poly[i], poly[(i + 1) % len(poly)]
        nx += (a[1] - b[1]) * (a[2] + b[2])
        ny += (a[2] - b[2]) * (a[0] + b[0])
        nz += (a[0] - b[0]) * (a[1] + b[1])
    return (nx, ny, nz)


def face_key(n):
    """'+x', '-y', ... for a face whose local normal is within about 25 degrees of an axis, else 'default'."""
    l = sqrt(dot(n, n))
    for k, axis in enumerate('xyz'):
        if n[k] >= 0.9 * l:
            return '+' + axis
        if n[k] <= -0.9 * l:
            return '-' + axis
    return 'default'


def paint_st(key, p, lo, hi):
    """Where local point p falls on a painted face, (s, t) in 0..1: s across to the right, t down, as seen from
    outside the face (the top face is seen from above with the front, +x, at the top)."""
    def f(k, v, flip):
        r = (v - lo[k]) / (hi[k] - lo[k]) if hi[k] > lo[k] else 0.5
        r = 0.0 if r < 0.0 else 1.0 if r > 1.0 else r
        return 1.0 - r if flip else r
    x, y, z = p
    table = {
        '+x': (f(2, z, True), f(1, y, True)), '-x': (f(2, z, False), f(1, y, True)),
        '+z': (f(0, x, False), f(1, y, True)), '-z': (f(0, x, True), f(1, y, True)),
        '+y': (f(2, z, False), f(0, x, True)), '-y': (f(2, z, False), f(0, x, False)),
    }
    return table[key]


# Shorthands used by the driver builders
def box(m, mat, at, half, part='body', rot=()):
    m.add(prim_box(*half), mat, part, rot, at)


def bevel(m, mat, at, half, d, part='body', rot=()):
    m.add(prim_bevel(half[0], half[1], half[2], d), mat, part, rot, at)


def octo(m, mat, at, half, d, axis, part='body', rot=()):
    m.add(prim_oct(half[0], half[1], half[2], d, axis), mat, part, rot, at)


def cyl(m, mat, at, r0, r1, h, n, axis='y', part='body', phase=0, rot=()):
    m.add(prim_cyl(r0, r1, h, n, phase), mat, part, tuple(AX[axis]) + tuple(rot), at)


def ball(m, mat, at, r, nlon=8, nlat=6, part='body', rot=()):
    rx, ry, rz = r if isinstance(r, tuple) else (r, r, r)
    m.add(prim_sphere(rx, ry, rz, nlon, nlat), mat, part, rot, at)


def wheel(m, tire, hub, x, z, r, w, n=12, hub_n=6, hub_r=None, part='body'):
    """A wheel along z with a flat face on the ground (y = 0) and a hub cap on its outer side."""
    cy = r * cs(48 // n // 2)[0]
    cyl(m, tire, (x, cy, z), r, r, w, n, 'z', part, phase=48 // n // 2)
    side = 1 if z > 0 else -1
    hr = hub_r if hub_r is not None else r * 0.45
    cyl(m, hub, (x, cy, z + side * (w / 2 + 0.025)), hr, hr, 0.05, hub_n, 'z', part)


# ---------------------------------------------------------------------------------------------------------------
# Painted details (32x32 regions)

def paint_fill(color):
    return lambda c: c.rect(0, 0, 32, 32, color)


# Bolt
B_TEAL, B_TEAL_D, B_BRASS, B_BRASS_D = (31, 165, 160), (18, 112, 110), (255, 212, 92), (186, 136, 44)


def p_rivets(c):
    c.rect(0, 0, 32, 32, B_TEAL)
    c.rect(0, 0, 32, 3, B_BRASS)
    c.rect(0, 29, 32, 32, B_BRASS)
    for x in (4, 12, 20, 28):
        c.circle(x, 8, 1.8, B_BRASS)
        c.circle(x, 23, 1.8, B_BRASS)
    c.rect(15, 5, 17, 27, B_TEAL_D)


def p_eye(c):
    c.rect(0, 0, 32, 32, (30, 32, 36))
    c.circle(16, 16, 13, (255, 168, 24))
    c.circle(16, 16, 8, (255, 214, 96))
    c.circle(16, 16, 4.5, (60, 36, 10))
    c.circle(20.5, 11.5, 2.8, (255, 255, 240))


def p_keylobe(c):
    c.rect(0, 0, 32, 32, B_BRASS)
    c.circle(16, 16, 9, B_BRASS_D)
    c.circle(16, 16, 6, (255, 226, 130))


def p_grille(c):
    c.rect(0, 0, 32, 32, B_TEAL)
    c.rect(3, 6, 29, 26, (30, 34, 38))
    for y in (9, 13, 17, 21):
        c.rect(4, y, 28, y + 2, (150, 158, 166))
    for x in (2, 29):
        c.circle(x + 0.5, 4, 1.6, B_BRASS)
        c.circle(x + 0.5, 28, 1.6, B_BRASS)


# Dulce
D_FUR, D_FUR_D, D_TUB = (178, 108, 58), (124, 72, 38), (124, 198, 238)


def p_dulce_eye(c):
    c.rect(0, 0, 32, 32, D_FUR)
    c.ellipse(16, 15, 9, 6, (40, 26, 18))         # the eye
    c.rect(4, 6, 28, 15, D_FUR_D)                 # the heavy lid over its top half
    c.ellipse(16, 15, 10, 1.6, (70, 42, 24))      # the lid's edge
    c.circle(19, 17, 1.6, (240, 230, 210))        # a small shine


def p_snout(c):
    c.rect(0, 0, 32, 32, D_FUR_D)
    c.ellipse(16, 12, 13, 9, (96, 58, 34))
    c.ellipse(10, 11, 3, 2.2, (36, 22, 16))
    c.ellipse(22, 11, 3, 2.2, (36, 22, 16))
    c.line(16, 17, 16, 22, 1.6, (52, 32, 20))
    c.line(11, 24, 16, 22, 1.6, (52, 32, 20))
    c.line(21, 24, 16, 22, 1.6, (52, 32, 20))


def p_bubbles(c):
    c.rect(0, 0, 32, 32, D_TUB)
    c.rect(0, 0, 32, 4, (236, 246, 252))
    for x, y, r in ((7, 12, 3), (15, 20, 2), (24, 13, 3.5), (27, 25, 2), (8, 26, 1.6)):
        c.circle(x, y, r, (236, 246, 252))
        c.circle(x - r * 0.3, y - r * 0.3, r * 0.4, (255, 255, 255))


def p_tub_front(c):
    p_bubbles(c)
    c.ellipse(16, 18, 7, 5, (226, 186, 90))       # a brass plug plate


# Vera
V_YEL, V_NAVY, V_CARD = (242, 199, 24), (30, 44, 96), (198, 152, 98)


def p_stripe(c):
    c.rect(0, 0, 32, 32, V_YEL)
    c.rect(0, 13, 32, 20, V_NAVY)
    c.rect(0, 0, 32, 2, V_NAVY)


def p_mailslot(c):
    c.rect(0, 0, 32, 32, V_YEL)
    c.rect(4, 8, 28, 24, V_NAVY)
    c.rect(7, 14, 25, 18, (12, 14, 20))
    c.rect(7, 13, 25, 14, (200, 205, 215))
    c.circle(2.5, 5, 2.2, (255, 250, 220))
    c.circle(29.5, 5, 2.2, (255, 250, 220))


def p_parcel(c):
    c.rect(0, 0, 32, 32, V_CARD)
    c.rect(13, 0, 19, 32, (228, 206, 150))
    c.rect(0, 13, 32, 19, (228, 206, 150))
    c.rect(3, 3, 11, 9, (245, 245, 240))
    c.rect(4, 5, 10, 6, (60, 60, 70))
    c.rect(0, 0, 32, 1, (150, 110, 66))
    c.rect(0, 31, 32, 32, (150, 110, 66))


def p_jacket(c):
    c.rect(0, 0, 32, 32, V_NAVY)
    c.rect(0, 12, 32, 17, (230, 236, 240))
    c.rect(0, 13, 32, 16, V_YEL)


def p_pennant(c):
    c.rect(0, 0, 32, 32, (244, 244, 248))
    c.rect(0, 11, 32, 21, V_NAVY)


def p_helmet_back(c):
    c.rect(0, 0, 32, 32, (244, 244, 248))
    c.rect(0, 12, 32, 19, V_YEL)


# Basalt
S_STONE, S_STONE_D, S_WOOD = (196, 200, 212), (146, 152, 166), (176, 122, 74)


def p_planks(c):
    c.rect(0, 0, 32, 32, S_WOOD)
    for y in (7, 15, 23):
        c.rect(0, y, 32, y + 1, (92, 60, 34))
    c.rect(0, 0, 32, 3, (72, 74, 82))
    c.rect(0, 29, 32, 32, (72, 74, 82))
    c.rect(3, 0, 6, 32, (72, 74, 82))
    c.rect(26, 0, 29, 32, (72, 74, 82))
    for y in (11, 19):
        c.circle(4.5, y, 1.2, (160, 162, 170))
        c.circle(27.5, y, 1.2, (160, 162, 170))


def p_lantern(c):
    c.rect(0, 0, 32, 32, (255, 206, 96))
    c.ellipse(16, 17, 8, 11, (255, 236, 160))
    c.ellipse(16, 19, 3.5, 6, (255, 255, 236))
    c.rect(0, 0, 32, 3, (50, 50, 56))
    c.rect(0, 29, 32, 32, (50, 50, 56))
    c.rect(0, 0, 3, 32, (50, 50, 56))
    c.rect(29, 0, 32, 32, (50, 50, 56))
    c.rect(15, 0, 17, 32, (50, 50, 56))


def p_basalt_face(c):
    c.rect(0, 0, 32, 32, S_STONE)
    c.rect(0, 0, 32, 7, (88, 150, 64))           # moss on the brow
    c.circle(6, 7, 3, (88, 150, 64))
    c.circle(19, 7.5, 3.5, (88, 150, 64))
    c.rect(4, 10, 28, 12, S_STONE_D)             # the brow ridge
    c.ellipse(10, 16, 4, 3.2, (60, 30, 110))
    c.ellipse(22, 16, 4, 3.2, (60, 30, 110))
    c.ellipse(10, 16, 3, 2.3, (200, 150, 255))
    c.ellipse(22, 16, 3, 2.3, (200, 150, 255))
    c.circle(10, 16, 1.1, (250, 240, 255))
    c.circle(22, 16, 1.1, (250, 240, 255))
    c.line(11, 25, 21, 25, 1.8, S_STONE_D)        # a small calm mouth


def p_stone(c):
    c.rect(0, 0, 32, 32, S_STONE)
    for x, y, r in ((6, 7, 2), (20, 5, 1.5), (26, 18, 2.5), (10, 22, 1.8), (17, 14, 1.2), (4, 28, 1.4)):
        c.circle(x, y, r, S_STONE_D)
    for x, y in ((14, 26), (28, 8), (9, 13)):
        c.circle(x, y, 1.0, (150, 156, 168))


# ---------------------------------------------------------------------------------------------------------------
# The four drivers

TIRE, HUB_DARK = (34, 34, 40), (60, 62, 70)


def lobe(m, mat, at, s, tilt, part):
    """One lobe of a windup key's bow: a flat rounded plate reaching outwards (s = +1 towards +z, -1 towards -z),
    its face turned back and tilted up by tilt * 7.5 degrees."""
    pts = [(-0.1, -0.06), (-0.05, -0.15), (0.1, -0.19), (0.23, -0.1), (0.23, 0.1), (0.1, 0.19), (-0.05, 0.15),
           (-0.1, 0.06)]
    m.add(prim_prism([(s * x, y) for x, y in pts], 0.035), mat, part, (('y', -12), ('z', -tilt)), at)


def build_bolt():
    """Bolt, a windup tin robot: a tin-can body, a rounded tin head with one round amber eye, a big brass windup key
    on its back, in a riveted tin box kart with bolt-head wheels and a small exhaust."""
    m = Model({'teal': B_TEAL, 'teal_d': B_TEAL_D, 'brass': B_BRASS, 'brass_d': B_BRASS_D, 'steel': (176, 184, 192),
               'dark': (40, 42, 48), 'tire': TIRE, 'pipe': (130, 132, 140), 'soot': (28, 28, 30),
               'amber': (255, 168, 24), 'teal_l': (56, 196, 190)},
              {'rivets': p_rivets, 'eye': p_eye, 'keylobe': p_keylobe, 'grille': p_grille})
    tin = {'default': 'teal', '+z': 'rivets', '-z': 'rivets', '-x': 'rivets', '+x': 'grille'}
    # Kart: a rounded tin box, a darker deck, brass bumpers, the seat back, four wheels, the exhaust.
    bevel(m, tin, (0.0, 0.42, 0.0), (1.08, 0.22, 0.56), 0.1)
    box(m, 'teal_d', (0.62, 0.66, 0.0), (0.34, 0.03, 0.4))
    box(m, 'brass', (1.13, 0.34, 0.0), (0.05, 0.07, 0.42))
    box(m, 'brass', (-1.13, 0.34, 0.0), (0.05, 0.07, 0.42))
    box(m, 'teal_d', (-0.64, 0.8, 0.0), (0.06, 0.18, 0.34))
    for x in (-0.68, 0.68):
        for z in (-0.7, 0.7):
            wheel(m, 'tire', 'brass', x, z, 0.28, 0.24, hub_n=6, hub_r=0.12)
    cyl(m, 'pipe', (-1.12, 0.62, -0.36), 0.075, 0.075, 0.26, 6, 'x', rot=(('z', 4),))
    cyl(m, 'soot', (-1.24, 0.69, -0.36), 0.05, 0.05, 0.02, 6, 'x', rot=(('z', 4),))
    # Steering wheel and arms.
    cyl(m, 'dark', (0.3, 0.86, 0.0), 0.16, 0.16, 0.05, 8, 'x', rot=(('z', -4),))
    for s in (-1, 1):
        box(m, 'steel', (0.0, 0.86, s * 0.24), (0.28, 0.035, 0.035), rot=(('y', s * 3),))
        box(m, 'brass', (0.26, 0.86, s * 0.14), (0.05, 0.05, 0.05))
    # Body: a tin can with a brass band, a neck.
    cyl(m, 'teal', (-0.28, 0.84, 0.0), 0.3, 0.3, 0.44, 12)
    cyl(m, 'brass', (-0.28, 1.04, 0.0), 0.315, 0.315, 0.05, 12)
    cyl(m, 'steel', (-0.28, 1.09, 0.0), 0.11, 0.11, 0.06, 6)
    # Head: a rounded tin box, ear bolts, the one eye.
    octo(m, 'teal_l', (-0.27, 1.25, 0.0), (0.2, 0.15, 0.25), 0.07, 'x')
    for s in (-1, 1):
        cyl(m, 'steel', (-0.27, 1.25, s * 0.27), 0.065, 0.065, 0.06, 6, 'z')
    cyl(m, {'default': 'dark', '+y': 'eye', '-y': 'eye'}, (-0.05, 1.25, 0.0), 0.12, 0.12, 0.05, 12, 'x')
    # The windup key: a shaft out of the back, a two-lobed bow turned back and tilted up so the light catches it.
    cyl(m, 'brass_d', (-0.71, 1.0, 0.0), 0.045, 0.045, 0.32, 6, 'x', part='key')
    lob = {'default': 'brass', '+z': 'keylobe', '-z': 'keylobe'}
    for s in (-1, 1):
        lobe(m, lob, (-0.88, 1.02, s * 0.08), s, 7, 'key')
    cyl(m, 'brass', (-0.88, 1.02, 0.0), 0.09, 0.09, 0.09, 6, part='key', rot=(('z', 7),))
    return m


def build_dulce():
    """Dulce, a relaxed capybara: a wide loaf body, a floppy bucket hat with a small orange fruit on top, in a
    sky-blue bathtub on wheels with clawed feet over the wheels and a shower-head antenna."""
    m = Model({'fur': D_FUR, 'fur_d': D_FUR_D, 'tub': D_TUB, 'rim': (240, 248, 252), 'water': (150, 214, 246),
               'hat': (244, 232, 196), 'band': (214, 120, 60), 'fruit': (252, 150, 30), 'leaf': (84, 184, 70),
               'claw': (232, 192, 96), 'chrome': (206, 212, 220), 'tire': TIRE},
              {'eye': p_dulce_eye, 'snout': p_snout, 'bubbles': p_bubbles, 'tubfront': p_tub_front})
    tub = {'default': 'tub', '+z': 'bubbles', '-z': 'bubbles', '-x': 'bubbles', '+x': 'tubfront'}
    # Kart: the tub, its white rim, the water, four wheels with clawed feet above them, the shower head.
    bevel(m, tub, (0.0, 0.46, 0.0), (1.06, 0.26, 0.56), 0.16)
    box(m, 'rim', (0.0, 0.74, 0.0), (1.08, 0.035, 0.58))
    box(m, 'water', (0.0, 0.78, 0.0), (0.94, 0.01, 0.46))
    for x in (-0.7, 0.7):
        for z in (-0.68, 0.68):
            s = 1 if z > 0 else -1
            wheel(m, 'tire', 'chrome', x, z, 0.25, 0.2, hub_n=6)
            box(m, 'claw', (x, 0.5, z - s * 0.02), (0.2, 0.05, 0.12))
            for dx in (-0.1, 0.1):
                cyl(m, 'claw', (x + dx + 0.04, 0.42, z + s * 0.06), 0.05, 0.0, 0.14, 3, rot=(('x', 24),))
    cyl(m, 'chrome', (-0.95, 0.98, 0.38), 0.04, 0.04, 0.46, 6)
    cyl(m, 'chrome', (-0.9, 1.2, 0.38), 0.035, 0.035, 0.14, 6, 'x')
    cyl(m, 'chrome', (-0.8, 1.15, 0.38), 0.06, 0.16, 0.08, 8, rot=(('z', -16),))
    # Body: a wide loaf, short arms on the rim.
    bevel(m, 'fur', (-0.22, 0.9, 0.0), (0.32, 0.25, 0.4), 0.14)
    for s in (-1, 1):
        box(m, 'fur_d', (0.1, 0.8, s * 0.34), (0.16, 0.06, 0.07))
    # Head: a boxy snout forward, sleepy eyes on its sides, small ears.
    head = {'default': 'fur', '+z': 'eye', '-z': 'eye', '+x': 'snout'}
    bevel(m, head, (0.04, 1.06, 0.0), (0.27, 0.14, 0.2), 0.06)
    for s in (-1, 1):
        box(m, 'fur_d', (-0.12, 1.15, s * 0.2), (0.04, 0.05, 0.035))
    # Hat: a drooping brim and a crown, and the fruit with a leaf on top.
    cyl(m, 'hat', (-0.02, 1.165, 0.0), 0.36, 0.25, 0.07, 12, part='hat')
    cyl(m, {'default': 'band', '+y': 'hat'}, (-0.02, 1.245, 0.0), 0.22, 0.18, 0.1, 12, part='hat')
    ball(m, 'fruit', (-0.02, 1.35, 0.0), 0.11, 8, 4, part='fruit')
    m.add(prim_prism([(0.0, 0.0), (0.09, 0.03), (0.14, 0.07), (0.06, 0.06)], 0.025), 'leaf', 'fruit',
          (('x', 6),), (-0.04, 1.43, 0.02))
    return m


def build_vera():
    """Vera Post, a mail courier: a white helmet with a dark visor, a long braid, parcels strapped behind the seat
    and a tall whip antenna with a pennant, in a stubby delivery van cut down to a kart with a mail slot in its nose."""
    m = Model({'yellow': V_YEL, 'navy': V_NAVY, 'white': (248, 248, 252), 'visor': (26, 30, 40),
               'hair': (150, 72, 34), 'card': V_CARD, 'rack': (70, 74, 84), 'tire': TIRE, 'skin': (206, 146, 106),
               'red': (232, 70, 52)},
              {'stripe': p_stripe, 'mailslot': p_mailslot, 'parcel': p_parcel, 'jacket': p_jacket,
               'pennant': p_pennant, 'helmet': p_helmet_back})
    van = {'default': 'yellow', '+z': 'stripe', '-z': 'stripe'}
    # Kart: the chassis, the van's cut-down front with the mail slot, bumpers, the rack, four wheels.
    bevel(m, van, (0.0, 0.4, 0.0), (1.06, 0.2, 0.55), 0.06)
    front = [(0.0, 0.0), (0.66, 0.0), (0.66, 0.24), (0.46, 0.4), (0.0, 0.4)]
    m.add(prim_prism(front, 0.5), {'default': 'yellow', '+x': 'mailslot', '+z': 'stripe', '-z': 'stripe'},
          at=(0.44, 0.56, 0.0))
    box(m, 'visor', (0.88, 0.97, 0.0), (0.05, 0.01, 0.4))
    box(m, 'navy', (1.13, 0.3, 0.0), (0.04, 0.08, 0.5))
    box(m, 'navy', (-1.1, 0.3, 0.0), (0.04, 0.08, 0.5))
    for x in (-0.7, 0.7):
        for z in (-0.68, 0.68):
            wheel(m, 'tire', 'white', x, z, 0.26, 0.22, hub_n=6)
    box(m, 'rack', (-0.8, 0.62, 0.0), (0.26, 0.025, 0.46))
    # Parcels behind the seat, strapped down.
    pc = {'default': 'card', '-x': 'parcel', '+y': 'parcel'}
    box(m, pc, (-0.84, 0.77, -0.2), (0.18, 0.13, 0.21), part='parcels')
    box(m, pc, (-0.86, 0.74, 0.24), (0.16, 0.1, 0.17), part='parcels', rot=(('y', 2),))
    box(m, pc, (-0.86, 0.98, -0.16), (0.13, 0.08, 0.15), part='parcels', rot=(('y', -3),))
    for z in (-0.28, 0.22):
        box(m, 'navy', (-0.84, 0.78, z), (0.21, 0.17, 0.03))
    # The whip antenna and its pennant.
    cyl(m, 'navy', (-1.0, 1.04, 0.44), 0.035, 0.03, 0.84, 6, part='antenna')
    m.add(prim_prism([(0.0, 0.0), (0.0, 0.2), (-0.36, 0.08)], 0.03),
          {'default': 'red', '+z': 'pennant', '-z': 'pennant'}, 'antenna', (('y', -6),), (-1.0, 1.26, 0.44))
    # Driver: jacket, arms, helmet with the visor down, the braid.
    octo(m, {'default': 'navy', '-x': 'jacket'}, (-0.28, 0.86, 0.0), (0.19, 0.25, 0.27), 0.08, 'y')
    for s in (-1, 1):
        box(m, 'navy', (0.02, 0.88, s * 0.22), (0.26, 0.05, 0.05), rot=(('y', s * 2),))
        box(m, 'white', (0.28, 0.88, s * 0.17), (0.05, 0.05, 0.05))
    cyl(m, 'visor', (0.36, 0.9, 0.0), 0.15, 0.15, 0.05, 8, 'x', rot=(('z', -4),))
    cyl(m, 'skin', (-0.27, 1.12, 0.0), 0.08, 0.08, 0.08, 6)
    ball(m, {'default': 'white', '-x': 'helmet'}, (-0.26, 1.28, 0.0), (0.22, 0.2, 0.21), 12, 6)
    octo(m, 'visor', (-0.08, 1.27, 0.0), (0.06, 0.08, 0.17), 0.03, 'y')
    for x, y, z, r in ((-0.5, 1.22, 0.1, 0.06), (-0.6, 1.17, 0.13, 0.055), (-0.7, 1.13, 0.15, 0.05),
                       (-0.79, 1.1, 0.16, 0.045)):
        box(m, 'hair', (x, y, z), (r, r, r), rot=(('x', 6),))
    box(m, 'yellow', (-0.85, 1.09, 0.16), (0.03, 0.035, 0.035))
    return m


def build_basalt():
    """Basalt, a rounded boulder with violet crystals on its shoulders, a small face with crystal-glow eyes and moss
    on the brow; the widest driver from behind. In a creaky mine cart on fat stone wheels with a lantern in front."""
    m = Model({'stone': S_STONE, 'stone_d': S_STONE_D, 'stone_l': (186, 190, 202), 'crystal': (210, 156, 255),
               'crystal_l': (236, 214, 255), 'moss': (96, 170, 70), 'wood': S_WOOD, 'iron': (84, 86, 96),
               'frame': (50, 50, 56), 'tire': (150, 154, 164)},
              {'planks': p_planks, 'lantern': p_lantern, 'face': p_basalt_face, 'rock': p_stone})
    cart = {'default': 'wood', '+z': 'planks', '-z': 'planks', '-x': 'planks', '+x': 'planks'}
    # Kart: a tapered mine cart with an iron rim, fat stone wheels, the lantern on a bracket.
    m.add(prim_tbox(0.86, 0.46, 1.0, 0.58, 0.24), cart, at=(0.0, 0.52, 0.0))
    box(m, 'iron', (0.0, 0.78, 0.0), (1.03, 0.03, 0.61))
    box(m, 'wood', (0.0, 0.79, 0.0), (0.9, 0.02, 0.48))
    for x in (-0.62, 0.62):
        for z in (-0.66, 0.66):
            wheel(m, 'tire', 'stone_d', x, z, 0.3, 0.24, n=8, hub_n=6, hub_r=0.13)
    box(m, 'iron', (1.1, 0.8, 0.0), (0.1, 0.02, 0.025))
    box(m, {'default': 'frame', '+x': 'lantern', '-z': 'lantern', '+z': 'lantern', '-x': 'lantern'},
        (1.18, 0.92, 0.0), (0.08, 0.1, 0.08))
    cyl(m, 'frame', (1.18, 1.06, 0.0), 0.11, 0.0, 0.08, 4, phase=6)
    # The boulder body, its arms (the elbows reach past the cart's sides), fists on the rim.
    ball(m, 'stone', (-0.18, 1.0, 0.0), (0.4, 0.36, 0.48), 12, 6)
    for s in (-1, 1):
        octo(m, 'stone', (-0.08, 0.92, s * 0.74), (0.2, 0.17, 0.22), 0.08, 'x')
        octo(m, 'stone_d', (0.2, 0.84, s * 0.74), (0.2, 0.1, 0.11), 0.04, 'x')
        octo(m, 'stone_l', (0.44, 0.84, s * 0.64), (0.1, 0.1, 0.11), 0.04, 'x')
    # A small head with the painted face, on top of the boulder, forward.
    bevel(m, {'default': 'stone', '+x': 'face'}, (0.0, 1.33, 0.0), (0.12, 0.13, 0.16), 0.05)
    box(m, 'moss', (-0.02, 1.47, 0.0), (0.1, 0.02, 0.12))
    # Crystals on both shoulders: chunky hexagonal prisms with short points, growing up and out (not spikes).
    for s in (-1, 1):
        for (dx, y, dz, h, r, lean, turn) in ((-0.2, 1.22, 0.36, 0.32, 0.13, 3, 2), (-0.02, 1.16, 0.48, 0.24, 0.1, 5, -2)):
            rot = (('z', turn), ('x', -s * lean))
            base = (dx, y, s * dz)
            cyl(m, 'crystal', base, r, r, h, 6, part='crystals', rot=rot)
            tip = transform((0.0, h / 2 + 0.045, 0.0), rot, base)
            cyl(m, 'crystal_l', tip, r, 0.0, 0.09, 6, part='crystals', rot=rot)
    return m


# name, HUD colour, builder, signature parts (each must show at least SIGNATURE_PIXELS from the chase camera)
DRIVERS = [
    ('Bolt', '1fa5a0', build_bolt, ('key',)),
    ('Dulce', 'e0782a', build_dulce, ('hat', 'fruit')),
    ('Vera Post', 'f2c718', build_vera, ('antenna', 'parcels')),
    ('Basalt', '8a4fd8', build_basalt, ('crystals',)),
]
SIGNATURE_PIXELS = 40


def stem(name):
    return name.lower().replace(' ', '-')


# ---------------------------------------------------------------------------------------------------------------
# Portraits (64x64)

DARK_BG = (32, 36, 48)


def badge(color):
    c = Canvas(64, 64, DARK_BG)
    c.circle(32, 32, 27, color)
    c.rect(0, 0, 64, 2, color)
    c.rect(0, 62, 64, 64, color)
    c.rect(0, 0, 2, 64, color)
    c.rect(62, 0, 64, 64, color)
    return c


def face_bolt(col):
    c = badge(col)
    # the key poking up behind the head
    c.rect(29, 6, 35, 16, B_BRASS_D)
    c.circle(22, 9, 7, B_BRASS)
    c.circle(42, 9, 7, B_BRASS)
    c.circle(22, 9, 3, B_BRASS_D)
    c.circle(42, 9, 3, B_BRASS_D)
    c.circle(32, 10, 3.5, B_BRASS)
    # the body's shoulders and the head, a rounded tin can
    c.poly([(10, 64), (14, 50), (50, 50), (54, 64)], B_TEAL_D)
    c.rect(14, 50, 50, 53, B_BRASS)
    c.rect(28, 44, 36, 50, (176, 184, 192))
    c.poly([(16, 18), (48, 18), (52, 22), (52, 42), (48, 46), (16, 46), (12, 42), (12, 22)], (36, 186, 180))
    c.rect(12, 18, 52, 21, B_BRASS)
    c.rect(12, 43, 52, 46, B_BRASS)
    c.circle(10, 32, 3, (176, 184, 192))
    c.circle(54, 32, 3, (176, 184, 192))
    for x in (17, 47):
        c.circle(x, 39, 1.3, B_BRASS)
    # the eye
    c.circle(32, 31, 10, (30, 32, 36))
    c.circle(32, 31, 8, (255, 168, 24))
    c.circle(32, 31, 5, (255, 214, 96))
    c.circle(32, 31, 2.5, (60, 36, 10))
    c.circle(35, 28, 1.6, (255, 255, 240))
    return c


def face_dulce(col):
    c = badge(col)
    fur, fur_d = D_FUR, D_FUR_D
    # body and head
    c.ellipse(32, 62, 24, 12, fur)
    c.poly([(14, 26), (50, 26), (54, 34), (52, 50), (44, 56), (20, 56), (12, 50), (10, 34)], fur)
    c.circle(12, 28, 4, fur_d)
    c.circle(52, 28, 4, fur_d)
    # snout
    c.ellipse(32, 47, 14, 9, (96, 58, 34))
    c.ellipse(26, 45, 2.6, 2, (36, 22, 16))
    c.ellipse(38, 45, 2.6, 2, (36, 22, 16))
    c.line(32, 49, 32, 52, 1.4, (52, 32, 20))
    c.line(28, 51, 32, 53, 1.4, (52, 32, 20))
    c.line(36, 51, 32, 53, 1.4, (52, 32, 20))
    # sleepy half-lidded eyes
    for x in (21, 43):
        c.ellipse(x, 36, 5, 3.4, (40, 26, 18))
        c.rect(x - 6, 31, x + 6, 36, fur_d)
        c.line(x - 5, 36, x + 5, 36, 1.4, (70, 42, 24))
    # the bucket hat and the fruit
    c.poly([(6, 28), (58, 28), (50, 21), (14, 21)], (240, 226, 186))
    c.poly([(17, 22), (47, 22), (44, 13), (20, 13)], (240, 226, 186))
    c.rect(18, 18, 46, 21, (214, 120, 60))
    c.circle(32, 9, 6, (250, 146, 28))
    c.circle(30, 7, 1.6, (255, 200, 120))
    c.poly([(33, 4), (41, 1), (43, 4), (36, 6)], (74, 170, 64))
    return c


def face_vera(col):
    c = badge(col)
    navy, white = V_NAVY, (244, 244, 248)
    # jacket and collar
    c.poly([(8, 64), (14, 52), (50, 52), (56, 64)], navy)
    c.rect(14, 56, 50, 58, V_YEL)
    # braid over one shoulder
    for i, (x, y) in enumerate(((46, 40), (48, 46), (49, 52), (49, 58))):
        c.ellipse(x, y, 4.2, 3.6, (126, 58, 28))
        c.line(x - 3, y + 1, x + 3, y - 1, 1, (96, 42, 20))
    c.rect(46, 60, 52, 62, V_YEL)
    # helmet with the face opening, visor up
    c.circle(32, 30, 20, white)
    c.ellipse(32, 36, 13, 13, (206, 146, 106))
    c.rect(12, 30, 19, 46, white)
    c.rect(45, 30, 52, 46, white)
    c.poly([(14, 20), (50, 20), (48, 12), (16, 12)], (26, 30, 40))
    c.rect(16, 21, 48, 23, V_YEL)
    # determined eyes and brows, a small set mouth
    for x, d in ((26, 1), (38, -1)):
        c.ellipse(x, 34, 2.6, 2.8, (255, 255, 255))
        c.circle(x, 34.5, 1.7, (40, 30, 30))
        c.line(x - 4, 28.5 - d * 0.8, x + 4, 28.5 + d * 0.8, 1.8, (90, 40, 20))  # brows down towards the middle
    c.line(29, 42, 35, 42, 1.4, (140, 70, 60))
    return c


def face_basalt(col):
    c = badge(col)
    # shoulders with crystals
    c.ellipse(32, 64, 30, 14, S_STONE_D)
    for x, s in ((12, -1), (52, 1)):
        c.poly([(x - 4, 56), (x + 4, 56), (x + 4 + s * 4, 44), (x + s * 4, 38), (x - 4 + s * 4, 44)],
               (176, 112, 244))
        c.poly([(x + s * 4, 38), (x + 4 + s * 4, 44), (x + s * 4, 46)], (214, 176, 255))
    # a craggy boulder head
    c.poly([(18, 18), (28, 12), (42, 13), (50, 22), (52, 36), (47, 50), (34, 55), (20, 51), (13, 38), (13, 26)],
           S_STONE)
    c.poly([(40, 30), (52, 36), (47, 50), (38, 46)], S_STONE_D)
    c.poly([(16, 42), (22, 50), (28, 48)], S_STONE_D)
    # moss on the brow
    c.poly([(18, 20), (28, 14), (42, 15), (48, 22), (44, 24), (34, 20), (22, 24)], (88, 150, 64))
    c.circle(24, 21, 2.5, (110, 176, 80))
    c.circle(40, 19, 2, (110, 176, 80))
    c.rect(19, 26, 46, 28, S_STONE_D)
    # crystal-glow eyes
    for x in (25, 39):
        c.ellipse(x, 33, 4.4, 3.6, (60, 30, 110))
        c.ellipse(x, 33, 3.2, 2.6, (200, 150, 255))
        c.circle(x, 33, 1.2, (250, 240, 255))
    c.line(28, 45, 37, 45, 1.8, S_STONE_D)
    return c


PORTRAITS = {'Bolt': face_bolt, 'Dulce': face_dulce, 'Vera Post': face_vera, 'Basalt': face_basalt}


def build(name):
    """(Model, texture Canvas, portrait Canvas) for one driver."""
    for n, color, make, _ in DRIVERS:
        if n == name:
            m = make()
            return m, m.texture(), PORTRAITS[n](rgb(color))
    raise KeyError(name)


# ---------------------------------------------------------------------------------------------------------------
# The rasteriser (integer): shared by --check and tools/pack-preview.py

class Camera:
    """A look-at camera (y up) with a focal length in pixels and the screen centre at (cx, cy)."""

    def __init__(self, eye, target, focal, width, height, cx=None, cy=None):
        self.eye, self.focal, self.w, self.h = eye, focal, width, height
        self.f = unit(sub(target, eye))
        self.r = unit(cross(self.f, (0.0, 1.0, 0.0)))
        self.u = cross(self.r, self.f)
        self.cx = width / 2.0 if cx is None else cx
        self.cy = height / 2.0 if cy is None else cy

    def project(self, p):
        """(x, y) in 1/16 pixel and an inverse depth (bigger is nearer), all integers."""
        d = sub(p, self.eye)
        zc = dot(d, self.f)
        sx = self.cx + self.focal * dot(d, self.r) / zc
        sy = self.cy - self.focal * dot(d, self.u) / zc
        return round(sx * 16.0), round(sy * 16.0), round(1073741824.0 / zc)


def chase_camera(width=639, height=359):
    """The game's chase camera (apps/kart/source/scene.c: 7 back, 3 up, looking 4 ahead at height 0.8, field of view
    60 degrees) for a kart at the origin, heading +x, in a 4-player quadrant (1280x720 split in four)."""
    return Camera((-7.0, 3.0, 0.0), (4.0, 0.8, 0.0), (height / 2.0) * COT30, width, height)


def shade_of(n):
    """The game's light factor 0.2 + 0.8 * max(0, n.l) in 1/4096."""
    d = dot(n, LIGHT)
    l4096 = round(d * 4096.0) if d > 0.0 else 0
    return 819 + (3277 * l4096) // 4096


def raster(cam, tris, color=None, ids=None, depth=None):
    """Draws triangles into flat lists of cam.w * cam.h entries. tris: (p0, p1, p2, payload) with world positions;
    payload is an id (into ids) or a function (x16, y16 weights...) -> colour; see draw_mesh. Triangles facing away
    are culled; depth is an integer inverse depth with strict ties (the first triangle drawn keeps a tie)."""
    W, H = cam.w, cam.h
    if depth is None:
        depth = [0] * (W * H)
    for p0, p1, p2, payload in tris:
        a, b, c = cam.project(p0), cam.project(p1), cam.project(p2)
        area = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
        if area >= 0:
            continue  # y is down: a front face (counter-clockwise from outside) has a negative area
        b, c = c, b
        area = -area
        vs = (a, b, c)
        xs, ys = (a[0], b[0], c[0]), (a[1], b[1], c[1])
        px0 = max(0, -((-(min(xs) - 8)) // 16))
        px1 = min(W - 1, (max(xs) - 8) // 16)
        py0 = max(0, -((-(min(ys) - 8)) // 16))
        py1 = min(H - 1, (max(ys) - 8) // 16)
        if px0 > px1 or py0 > py1:
            continue
        edges = []
        for i in range(3):
            s, e = vs[(i + 1) % 3], vs[(i + 2) % 3]
            ex, ey = e[0] - s[0], e[1] - s[1]
            bias = 0 if (ey < 0 or (ey == 0 and ex > 0)) else 1
            edges.append((s[0], s[1], ex, ey, bias))
        X0, Y0 = px0 * 16 + 8, py0 * 16 + 8
        w_row = [ex * (Y0 - sy) - ey * (X0 - sx) - bias for sx, sy, ex, ey, bias in edges]
        dxs = [-ey * 16 for _, _, ex, ey, _ in edges]
        dys = [ex * 16 for _, _, ex, ey, _ in edges]
        za, zb, zc = a[2], b[2], c[2]
        biases = [e[4] for e in edges]
        for py in range(py0, py1 + 1):
            w0, w1, w2 = w_row
            row = py * W
            for px in range(px0, px1 + 1):
                if w0 >= 0 and w1 >= 0 and w2 >= 0:
                    u0, u1, u2 = w0 + biases[0], w1 + biases[1], w2 + biases[2]
                    z = (u0 * za + u1 * zb + u2 * zc) // area
                    k = row + px
                    if z > depth[k]:
                        depth[k] = z
                        if ids is not None:
                            ids[k] = payload
                        else:
                            color[k] = payload(u0, u1, u2, area)
                w0 += dxs[0]
                w1 += dxs[1]
                w2 += dxs[2]
            w_row = [w_row[0] + dys[0], w_row[1] + dys[1], w_row[2] + dys[2]]
    return depth


def f32(x):
    import struct
    return struct.unpack('<f', struct.pack('<f', x))[0]


def mesh_tris(verts, idx, payloads):
    """Triangles for raster() from a vertex list (x, y, z, nx, ny, nz, u, v) and indices."""
    out = []
    for t in range(len(idx) // 3):
        i0, i1, i2 = idx[3 * t:3 * t + 3]
        out.append((verts[i0][0:3], verts[i1][0:3], verts[i2][0:3], payloads[t]))
    return out


def textured(verts, idx, tex_w, tex_h, texels):
    """Colour payloads for each triangle: the texel at the interpolated UV (nearest, clamped) times the game's light
    factor for the face's normal. texels: a flat list of (r, g, b), row by row."""
    pays = []
    for t in range(len(idx) // 3):
        i0, i1, i2 = idx[3 * t:3 * t + 3]
        s = shade_of(verts[i0][3:6])
        uv = [(round(verts[i][6] * tex_w * 16.0), round(verts[i][7] * tex_h * 16.0)) for i in (i0, i2, i1)]

        def lit(c, s=s):
            return (min(255, c[0] * s // 4096), min(255, c[1] * s // 4096), min(255, c[2] * s // 4096))

        if uv[0] == uv[1] == uv[2]:
            tx = min(tex_w - 1, max(0, uv[0][0] >> 4))
            ty = min(tex_h - 1, max(0, uv[0][1] >> 4))
            col = lit(texels[ty * tex_w + tx])
            pays.append(lambda u0, u1, u2, area, col=col: col)
        else:
            def pay(u0, u1, u2, area, uv=uv, lit=lit):
                U = (u0 * uv[0][0] + u1 * uv[1][0] + u2 * uv[2][0]) // area
                V = (u0 * uv[0][1] + u1 * uv[1][1] + u2 * uv[2][1]) // area
                tx = min(tex_w - 1, max(0, U >> 4))
                ty = min(tex_h - 1, max(0, V >> 4))
                return lit(texels[ty * tex_w + tx])
            pays.append(pay)
    return pays


# ---------------------------------------------------------------------------------------------------------------
# --check

def hue(c):
    r, g, b = c
    mx, mn = max(c), min(c)
    if mx == mn:
        return 0.0
    d = float(mx - mn)
    if mx == r:
        h = 60.0 * ((g - b) / d)
    elif mx == g:
        h = 60.0 * ((b - r) / d + 2.0)
    else:
        h = 60.0 * ((r - g) / d + 4.0)
    return h % 360.0


def check():
    problems = []
    widths = {}
    for name, color, _, parts in DRIVERS:
        m, tex, face = build(name)
        verts = [tuple(f32(v) for v in p) for p in m.verts]
        nv, ni = len(verts), len(m.idx)
        print('%s: %d vertices, %d indices, %d triangles' % (name, nv, ni, ni // 3))
        if nv > MAX_VERTICES or ni > MAX_INDICES:
            problems.append('%s: %d vertices and %d indices; at most %d and %d' % (name, nv, ni, MAX_VERTICES,
                                                                                  MAX_INDICES))
        for k in range(3):
            lo, hi = min(v[k] for v in verts), max(v[k] for v in verts)
            if lo < SPACE[k][0] or hi > SPACE[k][1]:
                problems.append('%s: %s from %g to %g, outside the kart space %g to %g'
                                % (name, 'xyz'[k], lo, hi, SPACE[k][0], SPACE[k][1]))
        widths[name] = max(abs(v[2]) for v in verts)
        for t in range(ni // 3):
            a, b, c = (verts[i] for i in m.idx[3 * t:3 * t + 3])
            n = a[3:6]
            if abs(dot(n, n) - 1.0) > 2e-6:
                problems.append('%s: triangle %d: the normal is not unit length' % (name, t))
            if not all(v[3:6] == n for v in (b, c)):
                problems.append('%s: triangle %d: the face is not flat-shaded' % (name, t))
            if dot(cross(sub(b[0:3], a[0:3]), sub(c[0:3], a[0:3])), n) <= 0.0:
                problems.append('%s: triangle %d (%s): the winding disagrees with the normal' % (name, t,
                                                                                           m.tri_part[t]))
            _, rx, ry, rw, rh = m.tri_rect[t]
            for v in (a, b, c):
                tu, tv = v[6] * TEX, v[7] * TEX
                if not (rx + 0.5 <= tu <= rx + rw - 0.5 and ry + 0.5 <= tv <= ry + rh - 0.5):
                    problems.append('%s: triangle %d: UV (%g, %g) is not half a texel inside its cell' % (
                        name, t, tu, tv))
                    break
        cam = chase_camera()
        ids = [None] * (cam.w * cam.h)
        raster(cam, mesh_tris(verts, m.idx, m.tri_part), ids=ids)
        for part in parts:
            count = sum(1 for v in ids if v == part)
            print('%s: %s shows %d pixels from the chase camera (639x359)' % (name, part, count))
            if count < SIGNATURE_PIXELS:
                problems.append('%s: %s shows %d pixels from the chase camera; at least %d' % (
                    name, part, count, SIGNATURE_PIXELS))
        if tex.w != TEX or face.w != 64 or face.h != 64:
            problems.append('%s: texture or portrait size' % name)
    for name in widths:
        print('%s: half width (max |z|) %.4f' % (name, widths[name]))
        if name != 'Basalt' and widths['Basalt'] < widths[name] + 0.05:
            problems.append('Basalt is not at least 0.05 wider than %s (%.4f and %.4f)' % (name, widths['Basalt'],
                                                                                         widths[name]))
    for i in range(len(DRIVERS)):
        for j in range(i + 1, len(DRIVERS)):
            (na, ca, _, _), (nb, cb, _, _) = DRIVERS[i], DRIVERS[j]
            a, b = rgb(ca), rgb(cb)
            d = sqrt(float(sum((a[k] - b[k]) ** 2 for k in range(3))))
            h = abs(hue(a) - hue(b))
            h = min(h, 360.0 - h)
            print('%s and %s: RGB distance %.1f, hue %.1f degrees apart' % (na, nb, d, h))
            if d < 100.0 and h < 20.0:
                problems.append('%s and %s: colours too close (RGB distance %.1f and hue %.1f degrees; at least 100 '
                                'or at least 20 degrees)' % (na, nb, d, h))
    for p in problems:
        print('FAIL: ' + p)
    print('drivers: %s' % ('ok' if not problems else '%d problem%s' % (len(problems), 's' * (len(problems) > 1))))
    return 1 if problems else 0


def main(argv):
    if argv[1:] == ['--check']:
        return check()
    print('usage: drivers.py --check', file=sys.stderr)
    return 2


if __name__ == '__main__':
    sys.exit(main(sys.argv))
