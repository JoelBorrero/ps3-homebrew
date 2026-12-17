#!/usr/bin/env python3
"""Reference image and screenshot check for 3D Basics (apps/basics3d, ticket 015).

  python3 tools/basics3d-reference.py make [--no-depth | --cube-over] <out.png> [<width> <height>]
  python3 tools/basics3d-reference.py check <screenshot.png>

make writes the expected picture (default 1280x720). The scene is the one apps/basics3d draws (source/scene.c,
docs/basics3d.md): the meshes are read from apps/basics3d/models/cube.gltf and pyramid.gltf (found from this
script's own folder) with a small glTF reader of its own; the camera, model matrices, colours and light are
repeated below. The matrices follow engine/include/engine/mat4.h (row-major, column vectors, OpenGL clip space),
computed here in double precision with this script's own code.

Rasterising: every triangle is projected (clip to NDC to pixels: x = (ndc x + 1) / 2 * W, y = (1 - ndc y) / 2 * H)
and filled at pixel centres, in drawing order (pyramid, then cube), with a z-buffer of NDC z interpolated linearly
in screen space; a pixel is replaced only when its z is less than the stored one (GCM_LESS), the buffer starting at
+infinity. No culling. Each face (the triangles of one object sharing one normal) has one lit colour:
base * (0.2 + 0.8 * max(0, dot(N, L))), N the model's rotation applied to the face normal, rounded to 0..255.
Test-only images: --no-depth paints pyramid then cube with no z-buffer at all; --cube-over keeps a z-buffer inside
each object but clears it between them, so the cube is painted over the pyramid wherever they overlap. Both must
fail check.

Samples: on a grid every 16 pixels starting at (8, 8), a pixel is a sample when every pixel within 3 of it (the 7x7
square around it) shows the same face, or all show the background. make asserts that the pyramid wins over a cube
face behind it at 20 or more samples at 1280x720 and 5 or more at 720x480 (the depth test is visible), and that
every face covering 400 pixels or more at the size made has a sample.

check renders the reference at the screenshot's size (the frame at 1:1, RPCS3's resolution scale 100%) and
compares R, G and B within TOLERANCE at every sample (alpha ignored). It prints FAIL lines for at most the first 20
failures, then 'basics3d-reference: N passed, M failed', and exits 0 when M is 0, 1 when not, and 2 when the file
cannot be read or is smaller than 320x240. Reads 8-bit RGB or RGBA non-interlaced PNGs. Standard library only.
Byte order: PNG integers are big-endian (struct '>'), glTF buffers little-endian (struct '<').
"""
import base64
import json
import math
import os
import re
import struct
import sys
import zlib

BACKGROUND = (0x10, 0x20, 0x40)
TOLERANCE = 24
MAX_FAIL_LINES = 20
MIN_W, MIN_H = 320, 240
GRID, GRID_START, SAMPLE_RADIUS = 16, 8, 3
MIN_FACE_PIXELS = 400
OVERLAP_NEEDED = ((1280, 720, 20), (720, 480, 5))

EYE, TARGET, UP = (0.0, 1.6, 5.0), (0.0, 0.0, 0.0), (0.0, 1.0, 0.0)
FOVY_DEG, Z_NEAR, Z_FAR = 50.0, 1.0, 20.0
LIGHT = (0.4, 0.9, 0.6)  # direction to the light, normalized below
AMBIENT, DIFFUSE = 0.2, 0.8
# Drawing order: the pyramid first, then the cube. Model = translate * rotate_y * rotate_x (angles in degrees).
OBJECTS = (
    ('pyramid', (0.6, -0.2, 0.6), -25.0, 0.0, (0.30, 0.60, 0.95)),
    ('cube', (-0.7, 0.0, -0.8), 35.0, 20.0, (0.90, 0.45, 0.20)),
)
MODELS_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'apps', 'basics3d', 'models')
PNG_SIGNATURE = b'\x89PNG\r\n\x1a\n'


class InputError(Exception):
    pass


def rnd(x):
    """Rounds half up, the same way on every Python."""
    return int(x + 0.5)


# ---------------------------------------------------------------------------------------------------------------
# Matrices: lists of 16 floats, m[r * 4 + c], for column vectors.

def identity():
    return [1.0 if r == c else 0.0 for r in range(4) for c in range(4)]


def mul(a, b):
    return [sum(a[r * 4 + k] * b[k * 4 + c] for k in range(4)) for r in range(4) for c in range(4)]


def mul_vec(m, v):
    return [sum(m[r * 4 + k] * v[k] for k in range(4)) for r in range(4)]


def translate(x, y, z):
    m = identity()
    m[3], m[7], m[11] = x, y, z
    return m


def rotate_x(rad):
    c, s = math.cos(rad), math.sin(rad)
    m = identity()
    m[5], m[6], m[9], m[10] = c, -s, s, c
    return m


def rotate_y(rad):
    c, s = math.cos(rad), math.sin(rad)
    m = identity()
    m[0], m[2], m[8], m[10] = c, s, -s, c
    return m


def perspective(fovy, aspect, n, f):
    t = 1.0 / math.tan(fovy / 2)
    m = [0.0] * 16
    m[0], m[5] = t / aspect, t
    m[10], m[11] = (f + n) / (n - f), 2 * f * n / (n - f)
    m[14] = -1.0
    return m


def sub3(a, b):
    return [a[i] - b[i] for i in range(3)]


def cross3(a, b):
    return [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]]


def dot3(a, b):
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]


def norm3(v):
    n = math.sqrt(dot3(v, v))
    return [c / n for c in v]


def look_at(eye, target, up):
    f = norm3(sub3(target, eye))
    s = norm3(cross3(f, up))
    u = cross3(s, f)
    return [s[0], s[1], s[2], -dot3(s, eye),
            u[0], u[1], u[2], -dot3(u, eye),
            -f[0], -f[1], -f[2], dot3(f, eye),
            0.0, 0.0, 0.0, 1.0]


def model_matrix(t, ry_deg, rx_deg):
    return mul(translate(*t), mul(rotate_y(math.radians(ry_deg)), rotate_x(math.radians(rx_deg))))


# ---------------------------------------------------------------------------------------------------------------
# glTF: the first primitive of the first mesh, POSITION and NORMAL (float VEC3), 16-bit indices, data: URI buffer.

def read_gltf(path):
    try:
        with open(path, 'rb') as f:
            doc = json.loads(f.read().decode('utf-8'))
        (buf,) = doc['buffers']
        m = re.match(r'^data:[^,;]*;base64,(.*)$', buf['uri'], re.S)
        data = base64.b64decode(m.group(1), validate=True)

        def accessor(i, comp, n):
            a = doc['accessors'][i]
            v = doc['bufferViews'][a['bufferView']]
            assert a['componentType'] == comp and 'byteStride' not in v
            fmt = '<%d%s' % (a['count'] * n, 'f' if comp == 5126 else 'H')
            vals = struct.unpack_from(fmt, data, v.get('byteOffset', 0) + a.get('byteOffset', 0))
            return [vals[k:k + n] for k in range(0, len(vals), n)]

        (prim,) = doc['meshes'][0]['primitives']
        pos = accessor(prim['attributes']['POSITION'], 5126, 3)
        nrm = accessor(prim['attributes']['NORMAL'], 5126, 3)
        idx = [t[0] for t in accessor(prim['indices'], 5123, 1)]
    except (OSError, ValueError, KeyError, TypeError, AttributeError, AssertionError, struct.error) as e:
        raise InputError(f'cannot read the model {path}: {e}')
    return pos, nrm, idx


# ---------------------------------------------------------------------------------------------------------------
# The scene

def scene_faces(w, h):
    """[(object index, lit colour, [triangles of 3 (x, y, z) screen points])] in drawing order."""
    view = look_at(EYE, TARGET, UP)
    proj = perspective(math.radians(FOVY_DEG), w / h, Z_NEAR, Z_FAR)
    light = norm3(LIGHT)
    faces = []
    for oi, (name, t, ry, rx, base) in enumerate(OBJECTS):
        pos, nrm, idx = read_gltf(os.path.join(MODELS_DIR, name + '.gltf'))
        model = model_matrix(t, ry, rx)
        mvp = mul(proj, mul(view, model))
        screen = []
        for p in pos:
            c = mul_vec(mvp, [p[0], p[1], p[2], 1.0])
            if c[3] <= Z_NEAR * 0.5:
                raise InputError(f'a vertex of the {name} is behind the camera')
            screen.append(((c[0] / c[3] + 1) / 2 * w, (1 - c[1] / c[3]) / 2 * h, c[2] / c[3]))
        by_normal = {}
        for k in range(0, len(idx), 3):
            n = tuple(nrm[idx[k]])
            if n not in by_normal:
                world = [sum(model[r * 4 + j] * n[j] for j in range(3)) for r in range(3)]
                lit = AMBIENT + DIFFUSE * max(0.0, dot3(world, light))
                colour = tuple(min(255, max(0, rnd(base[i] * lit * 255))) for i in range(3))
                by_normal[n] = (oi, colour, [])
                faces.append(by_normal[n])
            by_normal[n][2].append([screen[idx[k + j]] for j in range(3)])
    return faces


def raster(tri, w, h):
    """Yields (pixel index, z) of every pixel whose centre is inside the triangle (edges included)."""
    (x0, y0, z0), (x1, y1, z1), (x2, y2, z2) = tri
    area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0)
    if area == 0:
        return
    xa, xb = max(0, int(math.floor(min(x0, x1, x2) - 0.5))), min(w - 1, int(math.ceil(max(x0, x1, x2) - 0.5)))
    ya, yb = max(0, int(math.floor(min(y0, y1, y2) - 0.5))), min(h - 1, int(math.ceil(max(y0, y1, y2) - 0.5)))
    for py in range(ya, yb + 1):
        cy = py + 0.5
        for px in range(xa, xb + 1):
            cx = px + 0.5
            b0 = ((x1 - cx) * (y2 - cy) - (x2 - cx) * (y1 - cy)) / area
            b1 = ((x2 - cx) * (y0 - cy) - (x0 - cx) * (y2 - cy)) / area
            b2 = 1.0 - b0 - b1
            if b0 >= 0 and b1 >= 0 and b2 >= 0:
                yield py * w + px, b0 * z0 + b1 * z1 + b2 * z2


def render(w, h, mode='depth'):
    """Returns (faces, face index per pixel (-1 for background), cube coverage per pixel)."""
    faces = scene_faces(w, h)
    face_at = [-1] * (w * h)
    cube_at = bytearray(w * h)
    depth = [math.inf] * (w * h)
    last_object = None
    for fi, (oi, _, tris) in enumerate(faces):
        if mode == 'cube-over' and oi != last_object:
            depth = [math.inf] * (w * h)  # depth cleared between the objects
        last_object = oi
        for tri in tris:
            for i, z in raster(tri, w, h):
                if OBJECTS[oi][0] == 'cube':
                    cube_at[i] = 1
                if mode == 'no-depth' or z < depth[i]:
                    depth[i] = z
                    face_at[i] = fi
    return faces, face_at, cube_at


def samples(w, h, face_at):
    """(x, y, face index or -1) of every sample point."""
    out = []
    for y in range(GRID_START, h - SAMPLE_RADIUS, GRID):
        for x in range(GRID_START, w - SAMPLE_RADIUS, GRID):
            f = face_at[y * w + x]
            if all(face_at[(y + dy) * w + x + dx] == f for dy in range(-SAMPLE_RADIUS, SAMPLE_RADIUS + 1)
                   for dx in range(-SAMPLE_RADIUS, SAMPLE_RADIUS + 1)):
                out.append((x, y, f))
    return out


def colour_of(faces, f):
    return BACKGROUND if f < 0 else faces[f][1]


def overlap_samples(w, h):
    """Samples where a pyramid face wins over a cube face behind it, in the correct picture."""
    faces, face_at, cube_at = render(w, h)
    return sum(1 for x, y, f in samples(w, h, face_at)
               if f >= 0 and OBJECTS[faces[f][0]][0] == 'pyramid' and cube_at[y * w + x])


# ---------------------------------------------------------------------------------------------------------------
# PNG

def chunk(kind, data):
    return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data) & 0xffffffff)


def make(path, w, h, mode):
    faces, face_at, _ = render(w, h, mode)
    if mode == 'depth':
        for fw, fh, need in OVERLAP_NEEDED:
            got = overlap_samples(fw, fh)
            if got < need:
                raise InputError(f'the pyramid covers the cube at {got} samples at {fw}x{fh}, need {need}')
        have = {f for _, _, f in samples(w, h, face_at)}
        for fi in range(len(faces)):
            pixels = face_at.count(fi)
            if pixels >= MIN_FACE_PIXELS and fi not in have:
                raise InputError(f'face {fi} ({OBJECTS[faces[fi][0]][0]}) covers {pixels} pixels but has no sample')
    palette = [bytes(colour_of(faces, f)) for f in range(-1, len(faces))]
    raw = b''.join(b'\x00' + b''.join(palette[face_at[y * w + x] + 1] for x in range(w)) for y in range(h))
    ihdr = struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)  # 8 bits, RGB, deflate, filter method 0, no interlace
    data = PNG_SIGNATURE + chunk(b'IHDR', ihdr) + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b'')
    with open(path, 'wb') as f:
        f.write(data)


def paeth(a, b, c):
    pa, pb, pc = abs(b - c), abs(a - c), abs(a + b - 2 * c)
    if pa <= pb and pa <= pc:
        return a
    return b if pb <= pc else c


def read_png(path):
    """Returns (width, height, bytes per pixel, rows of raw pixel bytes)."""
    try:
        with open(path, 'rb') as f:
            data = f.read()
    except OSError as e:
        raise InputError(f'cannot read {path}: {e.strerror}')
    if data[:8] != PNG_SIGNATURE:
        raise InputError(f'{path} is not a PNG file')
    pos, header, idat = 8, None, []
    while True:
        if pos + 8 > len(data):
            raise InputError(f'{path} is truncated')
        (n,) = struct.unpack('>I', data[pos:pos + 4])
        kind, body = data[pos + 4:pos + 8], data[pos + 8:pos + 8 + n]
        if len(body) != n:
            raise InputError(f'{path} is truncated')
        pos += 12 + n
        if kind == b'IHDR':
            if n != 13:
                raise InputError(f'{path} has a bad IHDR chunk')
            header = struct.unpack('>IIBBBBB', body)
        elif kind == b'IDAT':
            idat.append(body)
        elif kind == b'IEND':
            break
    if header is None:
        raise InputError(f'{path} has no IHDR chunk')
    w, h, bitdepth, ctype, comp, filt, interlace = header
    if bitdepth != 8 or ctype not in (2, 6):
        raise InputError(f'unsupported PNG (bit depth {bitdepth}, colour type {ctype}); need 8-bit RGB or RGBA')
    if comp != 0 or filt != 0 or interlace != 0:
        raise InputError('unsupported PNG (interlaced or unknown compression or filter method)')
    if w < MIN_W or h < MIN_H:
        raise InputError(f'{path} is {w}x{h}, smaller than {MIN_W}x{MIN_H} (need the frame at 1:1)')
    bpp = 3 if ctype == 2 else 4
    try:
        raw = zlib.decompress(b''.join(idat))
    except zlib.error as e:
        raise InputError(f'{path} has bad image data: {e}')
    stride = w * bpp
    if len(raw) < h * (stride + 1):
        raise InputError(f'{path} has too little image data')
    rows, prev = [], bytearray(stride)
    for y in range(h):
        start = y * (stride + 1)
        ftype, line = raw[start], bytearray(raw[start + 1:start + 1 + stride])
        if ftype == 1:
            for i in range(bpp, stride):
                line[i] = (line[i] + line[i - bpp]) & 0xff
        elif ftype == 2:
            for i in range(stride):
                line[i] = (line[i] + prev[i]) & 0xff
        elif ftype == 3:
            for i in range(stride):
                left = line[i - bpp] if i >= bpp else 0
                line[i] = (line[i] + ((left + prev[i]) >> 1)) & 0xff
        elif ftype == 4:
            for i in range(stride):
                left = line[i - bpp] if i >= bpp else 0
                upleft = prev[i - bpp] if i >= bpp else 0
                line[i] = (line[i] + paeth(left, prev[i], upleft)) & 0xff
        elif ftype != 0:
            raise InputError(f'{path} has an unknown filter type {ftype} on row {y}')
        rows.append(line)
        prev = line
    return w, h, bpp, rows


def check(path):
    try:
        w, h, bpp, rows = read_png(path)
        faces, face_at, _ = render(w, h)
    except InputError as e:
        print(f'basics3d-reference: {e}')
        return 2
    passed = failed = 0
    for x, y, f in samples(w, h, face_at):
        got = tuple(rows[y][x * bpp:x * bpp + 3])
        want = colour_of(faces, f)
        if all(abs(got[i] - want[i]) <= TOLERANCE for i in range(3)):
            passed += 1
        else:
            failed += 1
            if failed <= MAX_FAIL_LINES:
                what = 'background' if f < 0 else f'{OBJECTS[faces[f][0]][0]} face {f}'
                print('FAIL %s at (%d,%d) got (%d,%d,%d) want (%d,%d,%d)' % ((what, x, y) + got + want))
    print(f'basics3d-reference: {passed} passed, {failed} failed')
    return 0 if failed == 0 else 1


def usage():
    print('usage: basics3d-reference.py make [--no-depth | --cube-over] <out.png> [<width> <height>] | '
          'check <screenshot.png>', file=sys.stderr)
    return 2


def main(argv):
    if argv and argv[0] == 'make':
        args, mode = argv[1:], 'depth'
        if args and args[0] in ('--no-depth', '--cube-over'):
            mode, args = args[0][2:], args[1:]
        if len(args) not in (1, 3):
            return usage()
        w, h = 1280, 720
        if len(args) == 3:
            try:
                w, h = int(args[1]), int(args[2])
            except ValueError:
                return usage()
            if w < MIN_W or h < MIN_H:
                print(f'basics3d-reference: the size must be at least {MIN_W}x{MIN_H}', file=sys.stderr)
                return 2
        try:
            make(args[0], w, h, mode)
        except InputError as e:
            print(f'basics3d-reference: {e}', file=sys.stderr)
            return 2
        return 0
    if len(argv) == 2 and argv[0] == 'check':
        return check(argv[1])
    return usage()


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
