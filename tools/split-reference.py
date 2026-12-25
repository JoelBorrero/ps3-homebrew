#!/usr/bin/env python3
"""Reference image and screenshot check for Split-Screen (apps/split, ticket 016).

  python3 tools/split-reference.py make [options] <out.png> [<width> <height>]
  python3 tools/split-reference.py check [--viewports N] <screenshot.png>

Options may come anywhere on the line: --viewports N (1 to 4, default 4) for make and check; --swap-cameras and
--no-scissor for make only (test-only images that must fail check).

make writes the expected picture (default 1280x720). The scene is the one apps/split draws (source/scene.c,
docs/split.md): 16 objects on a ring of radius 6 (cubes for even i, pyramids for odd i, at angle 22.5 degrees * i,
position (6 sin a, 0, 6 cos a)) and a cube at the centre, translated only, with the base colours below. Player k
(0 to 3) looks from (9 sin a, 2.5, 9 cos a), a = 90 degrees * k, at the centre; 55 degree vertical field of view,
near 0.5, far 40, aspect of the player's rectangle. The rectangles follow engine/src/viewport.c, written again
below: 1 = the whole screen; 2 = top and bottom halves; 3 and 4 = quadrants (1 top-left, 2 top-right, 3 bottom-left,
4 bottom-right), 4-pixel grey dividers, the extra pixel of an odd size to the right or bottom rectangle; with 3
players the bottom-right quadrant is grey.

The renderer is tools/basics3d-reference.py's, imported (not copied): its matrices, glTF reader (the meshes are
apps/basics3d/models/cube.gltf and pyramid.gltf, the ones apps/split/source/models.h is made from), PNG reader and
triangle rasteriser (pixel centres, edges included). Each player's triangles are projected into its rectangle
(x = rx + (ndc x + 1) / 2 * rw, y = ry + (1 - ndc y) / 2 * rh) and filled only inside it (the scissor), with one
depth buffer for the whole screen (NDC z, GCM_LESS), players in order 1 to 4, objects in drawing order. Each face
has one lit colour: base * (0.2 + 0.8 * max(0, dot(N, L))) rounded to 0..255, as 3D Basics' shader.
--swap-cameras exchanges the cameras of players 1 and 2. --no-scissor maps each player's triangles to its own
rectangle but fills them over the whole screen, so they spill into the neighbours' rectangles.

Samples: on a grid every 16 pixels starting at (8, 8), a point is a sample when the 7x7 square around it lies
inside one player's rectangle, does not touch the counter's box in the top-left corner (the counter changes, so
it is never checked; the box holds 'FRAME 99.9 MS' at scale 2 with a margin), and every pixel of the square shows
the same face, or all show the background. A point of the grid is a grey sample when the 3x3 square around it is all
divider or empty quadrant; for the dividers, which are narrow, so is every such point on the grid's lines.

check renders the reference at the screenshot's size (the frame at 1:1) with N viewports and compares R, G and B
within TOLERANCE at every sample (alpha ignored). It prints FAIL lines for at most the first 20 failures, then
'split-reference: N passed, M failed', and exits 0 when M is 0, 1 when not, and 2 when the file cannot be read
(with a 'split-reference: ' line saying why). Standard library only.
Byte order: PNG integers are big-endian (struct '>'), glTF buffers little-endian (both in basics3d-reference.py).
"""
import importlib.util
import math
import os
import struct
import sys
import zlib

sys.dont_write_bytecode = True  # importing basics3d-reference.py must not write tools/__pycache__

HERE = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location('basics3d_reference', os.path.join(HERE, 'basics3d-reference.py'))
B = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(B)

BACKGROUND = (0x10, 0x20, 0x40)
DIVIDER = (0x40, 0x40, 0x40)
GAP = 4
TOLERANCE = 24
MAX_FAIL_LINES = 20
GRID, GRID_START, SAMPLE_RADIUS = 16, 8, 3
MIN_SAMPLES = 100
# The counter: pen at (8, 8), scale 2, at most 13 characters ('FRAME 99.9 MS') of 16x16 pixels; 8 pixels of margin.
COUNTER_BOX = (0, 0, 8 + 13 * 16 + 8, 8 + 16 + 8)  # x0, y0, x1, y1 (x1 and y1 excluded)

RING, RING_RADIUS = 16, 6.0
EYE_RADIUS, EYE_HEIGHT = 9.0, 2.5
FOVY_DEG, Z_NEAR, Z_FAR = 55.0, 0.5, 40.0
LIGHT = (0.4, 0.9, 0.6)  # direction to the light, normalized below
AMBIENT, DIFFUSE = 0.2, 0.8
# Base colours 0..255: ring objects 0 to 15, then the centre cube (apps/split/source/scene.c).
COLORS = (
    (230, 60, 60), (240, 150, 40), (230, 220, 60), (150, 220, 50), (60, 200, 80), (50, 210, 170),
    (60, 200, 230), (70, 130, 240), (110, 80, 230), (170, 80, 230), (230, 80, 200), (240, 120, 150),
    (160, 100, 60), (120, 150, 120), (200, 170, 130), (130, 130, 200), (235, 235, 235),
)
MODELS_DIR = os.path.join(HERE, '..', 'apps', 'basics3d', 'models')

InputError = B.InputError


def layout(n, w, h, gap=GAP):
    """The players' rectangles (x, y, w, h), as engine/src/viewport.c lays them out."""
    if n == 1:
        return [(0, 0, w, h)]
    top_h = (h - gap) // 2
    bottom_h, bottom_y = h - gap - top_h, top_h + gap
    if n == 2:
        return [(0, 0, w, top_h), (0, bottom_y, w, bottom_h)]
    left_w = (w - gap) // 2
    right_w, right_x = w - gap - left_w, left_w + gap
    rects = [(0, 0, left_w, top_h), (right_x, 0, right_w, top_h), (0, bottom_y, left_w, bottom_h),
             (right_x, bottom_y, right_w, bottom_h)]
    return rects[:n]


def objects():
    """[(mesh name, translation, base colour 0..1)] in drawing order."""
    out = []
    for i in range(RING):
        a = math.radians(22.5 * i)
        out.append(('cube' if i % 2 == 0 else 'pyramid', (RING_RADIUS * math.sin(a), 0.0, RING_RADIUS * math.cos(a)),
                    tuple(c / 255 for c in COLORS[i])))
    out.append(('cube', (0.0, 0.0, 0.0), tuple(c / 255 for c in COLORS[RING])))
    return out


def check_colours():
    for i in range(len(COLORS)):
        for j in range(i):
            if max(abs(COLORS[i][k] - COLORS[j][k]) for k in range(3)) <= TOLERANCE:
                raise InputError(f'base colours {j} and {i} differ by no more than {TOLERANCE}')


def camera(player, aspect):
    a = math.radians(90.0 * player)
    eye = (EYE_RADIUS * math.sin(a), EYE_HEIGHT, EYE_RADIUS * math.cos(a))
    return B.mul(B.perspective(math.radians(FOVY_DEG), aspect, Z_NEAR, Z_FAR),
                 B.look_at(eye, (0.0, 0.0, 0.0), (0.0, 1.0, 0.0)))


def render(w, h, n, mode='ok'):
    """Returns (rects, colours, face index per pixel): -1 background, -2 divider or empty quadrant."""
    rects = layout(n, w, h)
    meshes = {name: B.read_gltf(os.path.join(MODELS_DIR, name + '.gltf')) for name in ('cube', 'pyramid')}
    light = B.norm3(LIGHT)
    face_at = [-2] * (w * h)
    for rx, ry, rw, rh in rects:
        for y in range(ry, ry + rh):
            face_at[y * w + rx:y * w + rx + rw] = [-1] * rw
    depth = [math.inf] * (w * h)
    colours = []
    for k, (rx, ry, rw, rh) in enumerate(rects):
        cam = 1 - k if mode == 'swap-cameras' and k in (0, 1) else k
        view_proj = camera(cam, rw / rh)
        for name, t, base in objects():
            pos, nrm, idx = meshes[name]
            model = B.translate(*t)
            mvp = B.mul(view_proj, model)
            screen = []
            for p in pos:
                c = B.mul_vec(mvp, [p[0], p[1], p[2], 1.0])
                if c[3] <= Z_NEAR * 0.5:
                    raise InputError(f'a vertex of a {name} is behind player {k + 1}\'s camera')
                screen.append(((c[0] / c[3] + 1) / 2 * rw, (1 - c[1] / c[3]) / 2 * rh, c[2] / c[3]))
            by_normal = {}
            for j in range(0, len(idx), 3):
                nv = tuple(nrm[idx[j]])
                if nv not in by_normal:
                    world = [sum(model[r * 4 + q] * nv[q] for q in range(3)) for r in range(3)]
                    lit = AMBIENT + DIFFUSE * max(0.0, B.dot3(world, light))
                    by_normal[nv] = len(colours)
                    colours.append(tuple(min(255, max(0, B.rnd(base[i] * lit * 255))) for i in range(3)))
                fi = by_normal[nv]
                tri = [screen[idx[j + q]] for q in range(3)]
                if mode == 'no-scissor':  # the rectangle's mapping, filled over the whole screen
                    pixels = B.raster([(x + rx, y + ry, z) for x, y, z in tri], w, h)
                else:  # filled inside the rectangle only
                    pixels = ((((i // rw) + ry) * w + rx + i % rw, z) for i, z in B.raster(tri, rw, rh))
                for i, z in pixels:
                    if z < depth[i]:
                        depth[i] = z
                        face_at[i] = fi
    return rects, colours, face_at


def on_counter(x, y, r):
    x0, y0, x1, y1 = COUNTER_BOX
    return x - r < x1 and x + r >= x0 and y - r < y1 and y + r >= y0


def samples(w, h, rects, face_at):
    """(x, y, face index) of every sample point in the players' rectangles."""
    r = SAMPLE_RADIUS
    out = []
    for y in range(GRID_START, h - r, GRID):
        for x in range(GRID_START, w - r, GRID):
            if on_counter(x, y, r):
                continue
            if not any(rx <= x - r and x + r < rx + rw and ry <= y - r and y + r < ry + rh for rx, ry, rw, rh in rects):
                continue
            f = face_at[y * w + x]
            if all(face_at[(y + dy) * w + x + dx] == f for dy in range(-r, r + 1) for dx in range(-r, r + 1)):
                out.append((x, y, f))
    return out


def grey_samples(w, h, face_at):
    """(x, y, -2) of every sample point on the dividers and in the empty quadrant."""
    def grey(x, y, r):
        return all(face_at[j * w + i] == -2 for j in range(max(0, y - r), min(h, y + r + 1))
                   for i in range(max(0, x - r), min(w, x + r + 1)))
    out = []
    for y in range(h):
        row = y % GRID == GRID_START
        for x in range(0 if row else GRID_START, w, 1 if row else GRID):
            if face_at[y * w + x] != -2 or on_counter(x, y, 1) or not grey(x, y, 1):
                continue
            if (row and x % GRID == GRID_START) or not grey(x, y, SAMPLE_RADIUS):  # off the grid: next to a player only
                out.append((x, y, -2))
    return out


def colour_of(colours, f):
    if f == -1:
        return BACKGROUND
    if f == -2:
        return DIVIDER
    return colours[f]


def make(path, w, h, n, mode):
    check_colours()
    _, colours, face_at = render(w, h, n, mode)
    if mode == 'ok':
        rects = layout(n, w, h)
        got = len(samples(w, h, rects, face_at))
        if got < MIN_SAMPLES:
            raise InputError(f'only {got} samples at {w}x{h} with {n} viewports, need {MIN_SAMPLES}')
    palette = {f: bytes(colour_of(colours, f)) for f in set(face_at)}
    raw = b''.join(b'\x00' + b''.join(palette[face_at[y * w + x]] for x in range(w)) for y in range(h))
    ihdr = struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)  # 8 bits, RGB, deflate, filter method 0, no interlace
    data = B.PNG_SIGNATURE + B.chunk(b'IHDR', ihdr) + B.chunk(b'IDAT', zlib.compress(raw, 9)) + B.chunk(b'IEND', b'')
    with open(path, 'wb') as f:
        f.write(data)


def check(path, n):
    try:
        w, h, bpp, rows = B.read_png(path)
        rects, colours, face_at = render(w, h, n)
    except InputError as e:
        print(f'split-reference: {e}')
        return 2
    passed = failed = 0
    for x, y, f in samples(w, h, rects, face_at) + grey_samples(w, h, face_at):
        got = tuple(rows[y][x * bpp:x * bpp + 3])
        want = colour_of(colours, f)
        if all(abs(got[i] - want[i]) <= TOLERANCE for i in range(3)):
            passed += 1
        else:
            failed += 1
            if failed <= MAX_FAIL_LINES:
                print('FAIL %d %d got (%d,%d,%d) want (%d,%d,%d)' % ((x, y) + got + want))
    print(f'split-reference: {passed} passed, {failed} failed')
    return 0 if failed == 0 else 1


def usage():
    print('usage: split-reference.py make [--viewports N] [--swap-cameras | --no-scissor] <out.png> '
          '[<width> <height>] | check [--viewports N] <screenshot.png>', file=sys.stderr)
    return 2


def main(argv):
    if not argv or argv[0] not in ('make', 'check'):
        return usage()
    cmd, rest, args, n, mode = argv[0], argv[1:], [], 4, 'ok'
    i = 0
    while i < len(rest):
        a = rest[i]
        if a == '--viewports':
            if i + 1 >= len(rest) or rest[i + 1] not in ('1', '2', '3', '4'):
                return usage()
            n, i = int(rest[i + 1]), i + 2
            continue
        if a in ('--swap-cameras', '--no-scissor') and cmd == 'make' and mode == 'ok':
            mode = a[2:]
        elif a.startswith('--'):
            return usage()
        else:
            args.append(a)
        i += 1
    if mode == 'swap-cameras' and n < 2:
        print('split-reference: --swap-cameras needs 2 or more viewports', file=sys.stderr)
        return 2
    if cmd == 'check':
        return check(args[0], n) if len(args) == 1 else usage()
    if len(args) not in (1, 3):
        return usage()
    w, h = 1280, 720
    if len(args) == 3:
        try:
            w, h = int(args[1]), int(args[2])
        except ValueError:
            return usage()
        if w < B.MIN_W or h < B.MIN_H:
            print(f'split-reference: the size must be at least {B.MIN_W}x{B.MIN_H}', file=sys.stderr)
            return 2
    try:
        make(args[0], w, h, n, mode)
    except InputError as e:
        print(f'split-reference: {e}', file=sys.stderr)
        return 2
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
