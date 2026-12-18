#!/usr/bin/env python3
"""pack-preview: draws a pack's drivers into one PNG sheet, so they can be seen without a PS3.

  pack-preview.py <pack folder> <out.png>

For each driver in the folder's pack.txt, one row: the kart as the game shows it in a 4-player quadrant (the chase
camera of apps/kart/source/scene.c at 639x359, cropped round the kart and shown at twice its size), the same view
closer, a side view, and the 64x64 portrait at twice its size with the driver's name. The meshes and textures are
read as the game reads them (converted with tools/assetc.py: float32 positions, nearest texels) and drawn with
tools/drivers.py's integer rasteriser and the game's light (0.2 + 0.8 * max(0, n.l)). docs/images/drivers.png is this
tool's output for assets/packs/default.

The output is the same bytes on every run and machine: integer rendering, and the PNG's deflate stream is written
here (fixed Huffman codes, a greedy match search), so no zlib build decides a byte. Python 3 standard library only.
"""
import os
import re
import struct
import sys
import zlib

sys.dont_write_bytecode = True  # importing must leave no __pycache__ in the repo
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import assetc  # noqa: E402
import drivers  # noqa: E402

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PANEL_W, PANEL_H = 256, 192
CROP_W, CROP_H = 128, 96
GAP = 8
HEAD = 24
SHEET_BG = (24, 26, 32)
ASPHALT = (92, 92, 99)   # scene.c's asphalt, 0.36 0.36 0.39
SIDE_BG = (70, 80, 98)
LABEL = (200, 204, 214)


# ---------------------------------------------------------------------------------------------------------------
# PNG: RGB, Sub filter, a fixed-Huffman deflate stream written here

LEN_BASE = (3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195,
            227, 258)
LEN_EXTRA = (0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0)
DIST_BASE = (1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073,
             4097, 6145, 8193, 12289, 16385, 24577)
DIST_EXTRA = (0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13)


class Bits:
    def __init__(self):
        self.out = bytearray()
        self.acc = 0
        self.n = 0

    def put(self, value, count):
        """count bits of value, least significant first."""
        self.acc |= value << self.n
        self.n += count
        while self.n >= 8:
            self.out.append(self.acc & 0xFF)
            self.acc >>= 8
            self.n -= 8

    def code(self, value, count):
        """A Huffman code, most significant bit first."""
        r = 0
        for _ in range(count):
            r = (r << 1) | (value & 1)
            value >>= 1
        self.put(r, count)

    def done(self):
        if self.n:
            self.out.append(self.acc & 0xFF)
        return bytes(self.out)


def literal(bits, s):
    if s < 144:
        bits.code(0x30 + s, 8)
    elif s < 256:
        bits.code(0x190 + s - 144, 9)
    elif s < 280:
        bits.code(s - 256, 7)
    else:
        bits.code(0xC0 + s - 280, 8)


def deflate(data):
    bits = Bits()
    bits.put(1, 1)  # final block
    bits.put(1, 2)  # fixed Huffman codes
    last = {}
    i, n = 0, len(data)
    while i < n:
        length = 0
        if i + 3 <= n:
            key = data[i:i + 3]
            cand = last.get(key)
            last[key] = i
            if cand is not None and i - cand <= 32768:
                top = min(258, n - i)
                length = 3
                while length < top and data[cand + length] == data[i + length]:
                    length += 1
                dist = i - cand
        if length >= 3:
            k = 0
            while k + 1 < len(LEN_BASE) and LEN_BASE[k + 1] <= length:
                k += 1
            literal(bits, 257 + k)
            bits.put(length - LEN_BASE[k], LEN_EXTRA[k])
            k = 0
            while k + 1 < len(DIST_BASE) and DIST_BASE[k + 1] <= dist:
                k += 1
            bits.code(k, 5)
            bits.put(dist - DIST_BASE[k], DIST_EXTRA[k])
            i += length
        else:
            literal(bits, data[i])
            i += 1
    literal(bits, 256)
    return b'\x78\x01' + bits.done() + struct.pack('>I', zlib.adler32(data) & 0xFFFFFFFF)


def chunk(kind, data):
    return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data) & 0xFFFFFFFF)


def png_rgb(canvas):
    raw = bytearray()
    w = canvas.w
    for y in range(canvas.h):
        row = canvas.px[y * w:(y + 1) * w]
        raw.append(1)  # Sub
        prev = (0, 0, 0)
        for p in row:
            raw += bytes(((p[0] - prev[0]) & 0xFF, (p[1] - prev[1]) & 0xFF, (p[2] - prev[2]) & 0xFF))
            prev = p
    return (b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', canvas.w, canvas.h, 8, 2, 0, 0, 0)) +
            chunk(b'IDAT', deflate(bytes(raw))) + chunk(b'IEND', b''))


# ---------------------------------------------------------------------------------------------------------------
# Reading the pack

def read_pack(folder):
    with open(os.path.join(folder, 'pack.txt'), encoding='ascii') as f:
        keys = dict(line.split('=', 1) for line in f.read().split('\n') if line)
    out = []
    for n in range(1, int(keys['drivers']) + 1):
        d = {f: keys['driver%d.%s' % (n, f)] for f in ('name', 'mesh', 'texture', 'portrait', 'color')}
        with open(os.path.join(folder, d['mesh']), 'rb') as f:
            pmsh = assetc.convert_mesh(f.read(), folder)
        vc, ic, voff, ioff = struct.unpack_from('>IIII', pmsh, 8)
        verts = [struct.unpack_from('>8f', pmsh, voff + 32 * i) for i in range(vc)]
        idx = list(struct.unpack_from('>%dH' % ic, pmsh, ioff))
        texes = []
        for field in ('texture', 'portrait'):
            with open(os.path.join(folder, d[field]), 'rb') as f:
                ptex = assetc.convert_png(f.read())
            w, h = struct.unpack_from('>HH', ptex, 8)
            texes.append((w, h, [tuple(ptex[32 + 4 * i + 1:32 + 4 * i + 4]) for i in range(w * h)]))
        out.append((d['name'], verts, idx, texes[0], texes[1]))
    return out


def load_font():
    with open(os.path.join(REPO, 'engine', 'src', 'font8x8.c'), encoding='ascii') as f:
        text = f.read()
    glyphs = [[int(v, 16) for v in m] for m in
              (re.findall(r'0x([0-9a-f]{2})', line) for line in text.splitlines()) if len(m) == 8]
    if len(glyphs) != 95:
        raise SystemExit('pack-preview: engine/src/font8x8.c does not hold 95 glyphs')
    return glyphs


def text(canvas, font, x, y, s, color, scale=1):
    for ch in s:
        g = font[ord(ch) - 32] if 32 <= ord(ch) < 127 else font[0]
        for gy in range(8):
            for gx in range(8):
                if g[gy] & (0x80 >> gx):
                    canvas.rect(x + gx * scale, y + gy * scale, x + (gx + 1) * scale, y + (gy + 1) * scale, color)
        x += 8 * scale


# ---------------------------------------------------------------------------------------------------------------
# Views

def render(cam, verts, idx, tex, bg):
    color = [bg] * (cam.w * cam.h)
    drivers.raster(cam, drivers.mesh_tris(verts, idx, drivers.textured(verts, idx, *tex)), color=color)
    c = drivers.Canvas(cam.w, cam.h, bg)
    c.px = color
    return c


def in_game(verts, idx, tex):
    """The 4-player quadrant view, cropped round the kart, doubled."""
    cam = drivers.chase_camera()
    full = render(cam, verts, idx, tex, ASPHALT)
    kx, ky, _ = cam.project((0.0, 0.6, 0.0))
    x0, y0 = (kx >> 4) - CROP_W // 2, (ky >> 4) - CROP_H // 2
    out = drivers.Canvas(PANEL_W, PANEL_H, ASPHALT)
    for y in range(PANEL_H):
        for x in range(PANEL_W):
            out.px[y * PANEL_W + x] = full.get(x0 + x // 2, y0 + y // 2)
    return out


def chase_close(verts, idx, tex):
    return render(drivers.Camera((-7.0, 3.0, 0.0), (0.0, 0.62, 0.0), 760.0, PANEL_W, PANEL_H), verts, idx, tex,
                  ASPHALT)


def side(verts, idx, tex):
    return render(drivers.Camera((0.0, 1.6, 9.0), (0.0, 0.7, 0.0), 740.0, PANEL_W, PANEL_H), verts, idx, tex,
                  SIDE_BG)


def sheet(pack):
    font = load_font()
    cols = [GAP, 2 * GAP + PANEL_W, 3 * GAP + 2 * PANEL_W, 4 * GAP + 3 * PANEL_W]
    width = cols[3] + 128 + GAP
    height = HEAD + len(pack) * (PANEL_H + GAP)
    out = drivers.Canvas(width, height, SHEET_BG)
    for x, label in zip(cols, ('IN GAME (4 PLAYERS, 2X)', 'CHASE VIEW', 'SIDE', 'PORTRAIT')):
        text(out, font, x, 8, label, LABEL)
    for r, (name, verts, idx, tex, face) in enumerate(pack):
        y = HEAD + r * (PANEL_H + GAP)
        out.blit(in_game(verts, idx, tex), cols[0], y)
        out.blit(chase_close(verts, idx, tex), cols[1], y)
        out.blit(side(verts, idx, tex), cols[2], y)
        fw, fh, fpx = face
        for py in range(fh * 2):
            for px in range(fw * 2):
                out.put(cols[3] + px, y + py, fpx[(py // 2) * fw + px // 2])
        text(out, font, cols[3], y + 2 * fh + 12, name, LABEL)
    return out


def main(argv):
    if len(argv) != 3:
        print('usage: pack-preview.py <pack folder> <out.png>', file=sys.stderr)
        return 2
    data = png_rgb(sheet(read_pack(argv[1])))
    with open(argv[2], 'wb') as f:
        f.write(data)
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
