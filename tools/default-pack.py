#!/usr/bin/env python3
"""default-pack: writes the source folders of Kart Racer's own packs, all art made here for this project.

  default-pack.py <out folder>

Writes three pack folders (a pack.txt and its PNG and glTF files each) into <out folder>:
  default/    "Default Karts": the four original drivers of ticket 019 (Bolt, Dulce, Vera Post, Basalt), each its own
              mesh (kart and driver), 128x128 texture and 64x64 portrait, made by tools/drivers.py (see
              docs/drivers.md). Committed as assets/packs/default/.
  example/    "Example Pack": two drivers on a second, winged kart shape, 64x64 textures. Committed as
              assets/packs/example/ (build it with tools/make-pack.py --pkg to try installing a pack).
  pack_test/  "Test Pack": two small drivers sharing one box mesh, for tests/host/kart_pack_test.c. Committed as
              tests/kart/pack_test/.
The example and test packs' portraits are a badge in the driver's colour with the driver's initial in the
project's 8x8 font (engine/src/font8x8.c, read from that file). Every kart fits the kart space of docs/packs.md: +x forward, y up,
origin on the ground at the kart's centre, inside x -1.5..1.5, y 0..1.5, z -1..1.

Python 3 standard library only. The output is the same bytes on every run and machine: PNGs use stored deflate blocks
written here (no zlib build decides a byte), glTF is written with sorted keys and fixed separators.
"""
import base64
import json
import os
import re
import struct
import sys
import zlib

sys.dont_write_bytecode = True  # importing drivers must leave no __pycache__ in the repo
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import drivers  # noqa: E402

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


# ---------------------------------------------------------------------------------------------------------------
# PNG (RGBA, filter 0, stored deflate)

def chunk(kind, data):
    return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data) & 0xFFFFFFFF)


def stored_zlib(raw):
    out = bytearray(b'\x78\x01')
    pos = 0
    while True:
        block = raw[pos:pos + 65535]
        pos += len(block)
        final = 1 if pos >= len(raw) else 0
        out += struct.pack('<BHH', final, len(block), len(block) ^ 0xFFFF) + block
        if final:
            break
    return bytes(out) + struct.pack('>I', zlib.adler32(raw) & 0xFFFFFFFF)


def png_rgba(w, h, pixels):
    """pixels: h rows of w (r, g, b, a) tuples."""
    raw = b''.join(b'\x00' + bytes(v for px in row for v in px) for row in pixels)
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0)) +
            chunk(b'IDAT', stored_zlib(raw)) + chunk(b'IEND', b''))


def rgb(hex6):
    return tuple(int(hex6[i:i + 2], 16) for i in (0, 2, 4))


def shade(c, f):
    return tuple(min(255, int(v * f + 0.5)) for v in c)


# ---------------------------------------------------------------------------------------------------------------
# Textures and portraits

def kart_texture(size, color):
    """Four quadrants: body (the colour with a white stripe), top (a darker shade), wheels (dark with a hub),
    trim (near black)."""
    h = size // 2
    body, top = rgb(color), shade(rgb(color), 0.52)
    rows = []
    for y in range(size):
        row = []
        for x in range(size):
            qx, qy, lx, ly = x // h, y // h, x % h, y % h
            if qy == 0 and qx == 0:
                c = (245, 245, 245) if 3 * h // 8 <= ly < 5 * h // 8 else body
            elif qy == 0:
                c = top
            elif qx == 0:
                c = (150, 150, 155) if h // 4 <= lx < 3 * h // 4 and h // 4 <= ly < 3 * h // 4 else (38, 38, 40)
            else:
                c = (20, 20, 24)
            row.append(c + (255,))
        rows.append(row)
    return png_rgba(size, size, rows)


def load_font():
    with open(os.path.join(REPO, 'engine', 'src', 'font8x8.c'), encoding='ascii') as f:
        text = f.read()
    glyphs = [[int(v, 16) for v in m] for m in
              (re.findall(r'0x([0-9a-f]{2})', line) for line in text.splitlines()) if len(m) == 8]
    if len(glyphs) != 95:
        raise SystemExit('default-pack: engine/src/font8x8.c does not hold 95 glyphs')
    return glyphs


def portrait(font, color, initial):
    """64x64: a dark square with a border in the colour, a badge in the colour, the initial 4x in white with a
    shadow."""
    c = rgb(color)
    glyph = font[ord(initial) - 32]

    def ink(x, y):
        gx, gy = (x - 18) // 4, (y - 18) // 4
        return 0 <= gx < 8 and 0 <= gy < 8 and (x - 18) >= 0 and (y - 18) >= 0 and glyph[gy] & (0x80 >> gx)

    rows = []
    for y in range(64):
        row = []
        for x in range(64):
            dx, dy = 2 * x + 1 - 64, 2 * y + 1 - 64
            if x < 2 or y < 2 or x >= 62 or y >= 62:
                px = c
            elif ink(x, y):
                px = (255, 255, 255)
            elif ink(x - 2, y - 2):
                px = (16, 16, 20)
            elif dx * dx + dy * dy <= 48 * 48:
                px = c
            else:
                px = (32, 36, 48)
            row.append(px + (255,))
        rows.append(row)
    return png_rgba(64, 64, rows)


# ---------------------------------------------------------------------------------------------------------------
# Kart meshes (glTF 2.0, one mesh, one primitive, a data: buffer)

def box(verts, idx, x0, x1, y0, y1, z0, z1, quad, cells):
    """An axis-aligned box, each face its own 4 vertices and normal, UVs over texture quadrant `quad` (0 to 3)
    of a texture `cells` x `cells` quadrants wide, inset half a texel of a 32-wide texture."""
    faces = [
        ([(x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1)], (1, 0, 0)),
        ([(x0, y0, z1), (x0, y1, z1), (x0, y1, z0), (x0, y0, z0)], (-1, 0, 0)),
        ([(x0, y1, z0), (x0, y1, z1), (x1, y1, z1), (x1, y1, z0)], (0, 1, 0)),
        ([(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)], (0, -1, 0)),
        ([(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], (0, 0, 1)),
        ([(x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)], (0, 0, -1)),
    ]
    qx, qy = quad % 2, quad // 2
    inset = 1.0 / 64
    u0, u1 = qx / cells + inset, (qx + 1) / cells - inset
    v0, v1 = qy / cells + inset, (qy + 1) / cells - inset
    uvs = [(u0, v1), (u0, v0), (u1, v0), (u1, v1)]
    for corners, n in faces:
        base = len(verts)
        for k in range(4):
            verts.append(corners[k] + n + uvs[k])
        idx += [base, base + 1, base + 2, base, base + 2, base + 3]


def wheels(verts, idx, z_in, z_out):
    for x in (-0.65, 0.65):
        for s in (-1, 1):
            za, zb = sorted((s * z_in, s * z_out))
            box(verts, idx, x - 0.22, x + 0.22, 0.0, 0.44, za, zb, 2, 2)


def winged_kart():
    """The example pack's kart: a low body with a nose, a cockpit, a rear wing on a post, and four wheels."""
    v, i = [], []
    box(v, i, -1.1, 1.1, 0.12, 0.5, -0.62, 0.62, 0, 2)
    box(v, i, 1.1, 1.4, 0.12, 0.35, -0.4, 0.4, 0, 2)
    box(v, i, -0.5, 0.3, 0.5, 0.85, -0.35, 0.35, 1, 2)
    box(v, i, -1.1, -1.0, 0.5, 0.9, -0.1, 0.1, 3, 2)
    box(v, i, -1.25, -0.9, 0.9, 1.0, -0.75, 0.75, 1, 2)
    wheels(v, i, 0.62, 0.88)
    return v, i


def plain_box():
    """The test pack's kart: one box with the body quadrant on every face."""
    v, i = [], []
    box(v, i, -1.0, 1.0, 0.0, 1.0, -0.5, 0.5, 0, 2)
    return v, i


def gltf(mesh):
    verts, idx = mesh
    n = len(verts)
    pos = b''.join(struct.pack('<3f', *p[0:3]) for p in verts)
    nrm = b''.join(struct.pack('<3f', *p[3:6]) for p in verts)
    uvs = b''.join(struct.pack('<2f', *p[6:8]) for p in verts)
    ind = struct.pack('<%dH' % len(idx), *idx)
    ind += bytes(-len(ind) % 4)
    data = pos + nrm + uvs + ind
    f32 = lambda x: struct.unpack('<f', struct.pack('<f', x))[0]
    lo = [f32(min(p[k] for p in verts)) for k in range(3)]
    hi = [f32(max(p[k] for p in verts)) for k in range(3)]
    o1, o2, o3 = len(pos), len(pos) + len(nrm), len(pos) + len(nrm) + len(uvs)
    doc = {
        'asset': {'version': '2.0', 'generator': 'tools/default-pack.py'},
        'buffers': [{'byteLength': len(data),
                     'uri': 'data:application/octet-stream;base64,' + base64.b64encode(data).decode('ascii')}],
        'bufferViews': [{'buffer': 0, 'byteOffset': 0, 'byteLength': len(pos)},
                        {'buffer': 0, 'byteOffset': o1, 'byteLength': len(nrm)},
                        {'buffer': 0, 'byteOffset': o2, 'byteLength': len(uvs)},
                        {'buffer': 0, 'byteOffset': o3, 'byteLength': 2 * len(idx)}],
        'accessors': [{'bufferView': 0, 'componentType': 5126, 'count': n, 'type': 'VEC3', 'min': lo, 'max': hi},
                      {'bufferView': 1, 'componentType': 5126, 'count': n, 'type': 'VEC3'},
                      {'bufferView': 2, 'componentType': 5126, 'count': n, 'type': 'VEC2'},
                      {'bufferView': 3, 'componentType': 5123, 'count': len(idx), 'type': 'SCALAR'}],
        'meshes': [{'primitives': [{'attributes': {'POSITION': 0, 'NORMAL': 1, 'TEXCOORD_0': 2}, 'indices': 3}]}],
    }
    return (json.dumps(doc, sort_keys=True, separators=(',', ':')) + '\n').encode('ascii')


# ---------------------------------------------------------------------------------------------------------------
# The packs

PACKS = {
    'example': {
        'name': 'Example Pack',
        'meshes': {'winged.gltf': winged_kart},
        'drivers': [
            ('Comet', '8a4dff', 'winged.gltf', 64),
            ('Blaze', 'ff8a1a', 'winged.gltf', 64),
        ],
    },
    'pack_test': {
        'name': 'Test Pack',
        'meshes': {'box.gltf': plain_box},
        'drivers': [
            ('Alpha', '1fc8e0', 'box.gltf', 16),
            ('Beta', 'e04fa0', 'box.gltf', 16),
        ],
    },
}


def write(path, data):
    with open(path, 'wb') as f:
        f.write(data)


def make_default(folder):
    """The default pack: tools/drivers.py's four drivers, each with its own mesh, texture and portrait."""
    os.makedirs(folder, exist_ok=True)
    lines = ['name=Default Karts', 'drivers=%d' % len(drivers.DRIVERS)]
    for n, (name, color, _, _) in enumerate(drivers.DRIVERS, 1):
        m, tex, face = drivers.build(name)
        s = drivers.stem(name)
        write(os.path.join(folder, s + '.gltf'), gltf((m.verts, m.idx)))
        write(os.path.join(folder, s + '.png'), png_rgba(tex.w, tex.h, tex.rows()))
        write(os.path.join(folder, s + '-face.png'), png_rgba(face.w, face.h, face.rows()))
        lines += ['driver%d.name=%s' % (n, name), 'driver%d.mesh=%s.gltf' % (n, s),
                  'driver%d.texture=%s.png' % (n, s), 'driver%d.portrait=%s-face.png' % (n, s),
                  'driver%d.color=%s' % (n, color)]
    write(os.path.join(folder, 'pack.txt'), ('\n'.join(lines) + '\n').encode('ascii'))


def make_pack(folder, spec, font):
    os.makedirs(folder, exist_ok=True)
    lines = ['name=' + spec['name'], 'drivers=%d' % len(spec['drivers'])]
    for name, make in sorted(spec['meshes'].items()):
        write(os.path.join(folder, name), gltf(make()))
    for n, (driver, color, mesh, size) in enumerate(spec['drivers'], 1):
        stem = driver.lower()
        write(os.path.join(folder, stem + '.png'), kart_texture(size, color))
        write(os.path.join(folder, stem + '-face.png'), portrait(font, color, driver[0]))
        lines += ['driver%d.name=%s' % (n, driver), 'driver%d.mesh=%s' % (n, mesh),
                  'driver%d.texture=%s.png' % (n, stem), 'driver%d.portrait=%s-face.png' % (n, stem),
                  'driver%d.color=%s' % (n, color)]
    write(os.path.join(folder, 'pack.txt'), ('\n'.join(lines) + '\n').encode('ascii'))


def main(argv):
    if len(argv) != 2:
        print('usage: default-pack.py <out folder>', file=sys.stderr)
        return 2
    font = load_font()
    make_default(os.path.join(argv[1], 'default'))
    for name, spec in PACKS.items():
        make_pack(os.path.join(argv[1], name), spec, font)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
