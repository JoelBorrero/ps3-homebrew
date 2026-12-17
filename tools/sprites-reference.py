#!/usr/bin/env python3
"""Reference image and screenshot check for the Sprites and Text program (apps/sprites, ticket 012).

  python3 tools/sprites-reference.py make <out.png> [<width> <height>]   writes the reference (default 1280x720)
  python3 tools/sprites-reference.py check <screenshot.png>               compares a screenshot, 8644 samples

The scene is the one apps/sprites draws (source/scene.c): a 640x400 box centred on the screen (top-left
((W - 640) // 2, (H - 400) // 2)) on the background 0xff102040, holding 4 tiles of the 16x16 tile texture and 5
lines of text in the project's 8x8 font. The glyphs are read from engine/src/font8x8.c (found from this script's
own folder): exactly 95 lines of 8 two-digit hex bytes in the file's fixed format, anything else is an error.
Pixels: an opaque item replaces the pixel with round(texel * colour); the half-transparent tile gives
round(0.5 * texel + 0.5 * background); a text pixel is round(colour * 255) where the glyph bit is set, otherwise
the pixel below is kept.

check takes the screenshot's size as the screen's (the frame at 1:1, RPCS3's resolution scale 100%; below 640x400
it exits 2) and samples every pixel of the 8x8 cell of every character position (spaces included), every texel of
every tile, each at the centre (left + s // 2, top + s // 2) of its s by s block, and 4 background points near the
corners. A sample passes when R, G and B are each within TOLERANCE (alpha is ignored). It prints FAIL lines for
at most the first 20 failures, then 'sprites-reference: N passed, M failed', and exits 0 when M is 0, 1 when not,
and 2 when the file cannot be read. Reads 8-bit RGB or RGBA non-interlaced PNGs. Standard library only. PNG
integers are big-endian (struct '>').
"""
import os
import re
import struct
import sys
import zlib

BOX_W, BOX_H = 640, 400
BACKGROUND = (0x10, 0x20, 0x40)
TOLERANCE = 24
MAX_FAIL_LINES = 20
TILE_SIZE = 16
TILES = (  # x, y in the box, size in pixels, vertex colour (r, g, b, a)
    (0, 48, 64, (1.0, 1.0, 1.0, 1.0)),
    (80, 48, 128, (1.0, 1.0, 1.0, 1.0)),
    (224, 48, 64, (0.5, 0.5, 0.5, 1.0)),
    (304, 48, 64, (1.0, 1.0, 1.0, 0.5)),
)
TEXTS = (  # text, x, y in the box, scale, colour (r, g, b)
    ('SPRITES & TEXT', 0, 0, 4, (1.0, 1.0, 1.0)),
    (''.join(chr(c) for c in range(32, 72)), 0, 192, 2, (1.0, 0.86, 0.31)),
    (''.join(chr(c) for c in range(72, 112)), 0, 212, 2, (1.0, 0.86, 0.31)),
    (''.join(chr(c) for c in range(112, 127)), 0, 232, 2, (1.0, 0.86, 0.31)),
    ('0123456789', 0, 264, 3, (0.47, 0.86, 1.0)),
)
FONT_PATH = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'engine', 'src', 'font8x8.c')
GLYPH_LINE = re.compile(r'^  \{((?:0x[0-9A-Fa-f]{2}, ){7}0x[0-9A-Fa-f]{2})\}, /\* .* \*/$')
PNG_SIGNATURE = b'\x89PNG\r\n\x1a\n'


class InputError(Exception):
    pass


def rnd(x):
    """Rounds half up, the same way on every Python."""
    return int(x + 0.5)


def read_font(path=FONT_PATH):
    """The 95 glyphs of engine/src/font8x8.c as lists of 8 row bytes."""
    try:
        with open(path) as f:
            lines = f.read().split('\n')
    except OSError as e:
        raise InputError(f'cannot read {path}: {e.strerror}')
    glyphs = []
    for line in lines:
        m = GLYPH_LINE.match(line)
        if m:
            glyphs.append([int(b, 16) for b in m.group(1).replace('0x', '').split(', ')])
        elif '0x' in line:
            raise InputError(f'{path}: a line with hex bytes outside the glyph format: {line.strip()}')
    if len(glyphs) != 95:
        raise InputError(f'{path}: {len(glyphs)} glyph lines, need exactly 95')
    return glyphs


def tile_texel(tx, ty):
    if tx in (0, 15) or ty in (0, 15):
        return (255, 255, 255)
    if 6 <= tx <= 9 and 6 <= ty <= 9:
        return (16, 16, 16)
    left, top = tx < 8, ty < 8
    if top:
        return (255, 64, 64) if left else (64, 200, 64)
    return (64, 96, 255) if left else (255, 210, 40)


def text_cells(text, x, y, scale):
    """(character, left, top) of every character position of a line, spaces included."""
    size = 8 * scale
    return [(ch, x + i * size, y) for i, ch in enumerate(text)]


def render(w, h, glyphs):
    """The expected picture as rows of [r, g, b] lists."""
    ox, oy = (w - BOX_W) // 2, (h - BOX_H) // 2
    img = [[list(BACKGROUND) for _ in range(w)] for _ in range(h)]
    for x, y, size, (cr, cg, cb, ca) in TILES:
        s = size // TILE_SIZE
        for py in range(size):
            row = img[oy + y + py]
            for px in range(size):
                texel = tile_texel(px // s, py // s)
                below = row[ox + x + px]
                c = (texel[0] * cr, texel[1] * cg, texel[2] * cb)
                row[ox + x + px] = [rnd(ca * c[k] + (1 - ca) * below[k]) for k in range(3)]
    for text, x, y, scale, colour in TEXTS:
        ink = [rnd(c * 255) for c in colour]
        for ch, left, top in text_cells(text, x, y, scale):
            if ch == ' ':
                continue
            glyph = glyphs[ord(ch) - 32]
            for gy in range(8):
                for gx in range(8):
                    if glyph[gy] & (0x80 >> gx):
                        for py in range(scale):
                            row = img[oy + top + gy * scale + py]
                            for px in range(scale):
                                row[ox + left + gx * scale + px] = list(ink)
    return img


def samples(w, h):
    """(name, x, y) of every sample point."""
    ox, oy = (w - BOX_W) // 2, (h - BOX_H) // 2
    out = []
    for n, (text, x, y, scale, _) in enumerate(TEXTS):
        for i, (ch, left, top) in enumerate(text_cells(text, x, y, scale)):
            for gy in range(8):
                for gx in range(8):
                    out.append((f'text line {n} char {i} {ch!r} pixel ({gx},{gy})',
                                ox + left + gx * scale + scale // 2, oy + top + gy * scale + scale // 2))
    for n, (x, y, size, _) in enumerate(TILES):
        s = size // TILE_SIZE
        for ty in range(TILE_SIZE):
            for tx in range(TILE_SIZE):
                out.append((f'tile {n} texel ({tx},{ty})', ox + x + tx * s + s // 2, oy + y + ty * s + s // 2))
    for name, x, y in (('top-left', 4, 4), ('top-right', w - 5, 4), ('bottom-left', 4, h - 5),
                       ('bottom-right', w - 5, h - 5)):
        out.append((f'background {name}', x, y))
    return out


def chunk(kind, data):
    return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data) & 0xffffffff)


def make(path, w, h):
    img = render(w, h, read_font())
    raw = b''.join(b'\x00' + bytes(c for p in row for c in p) for row in img)  # filter 0 on every row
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
    w, h, depth, ctype, comp, filt, interlace = header
    if depth != 8 or ctype not in (2, 6):
        raise InputError(f'unsupported PNG (bit depth {depth}, colour type {ctype}); need 8-bit RGB or RGBA')
    if comp != 0 or filt != 0 or interlace != 0:
        raise InputError('unsupported PNG (interlaced or unknown compression or filter method)')
    if w == 0 or h == 0:
        raise InputError(f'{path} is empty')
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
        if w < BOX_W or h < BOX_H:
            raise InputError(f'{path} is {w}x{h}, smaller than the {BOX_W}x{BOX_H} scene (need the frame at 1:1)')
        img = render(w, h, read_font())
    except InputError as e:
        print(f'sprites-reference: {e}')
        return 2
    passed = failed = 0
    for name, x, y in samples(w, h):
        got = tuple(rows[y][x * bpp:x * bpp + 3])
        want = tuple(img[y][x])
        if all(abs(got[i] - want[i]) <= TOLERANCE for i in range(3)):
            passed += 1
        else:
            failed += 1
            if failed <= MAX_FAIL_LINES:
                print('FAIL %s at (%d,%d) got (%d,%d,%d) want (%d,%d,%d)' % ((name, x, y) + got + want))
    print(f'sprites-reference: {passed} passed, {failed} failed')
    return 0 if failed == 0 else 1


def usage():
    print('usage: sprites-reference.py make <out.png> [<width> <height>] | check <screenshot.png>', file=sys.stderr)
    return 2


def main(argv):
    if len(argv) >= 2 and argv[0] == 'make' and len(argv) in (2, 4):
        w, h = 1280, 720
        if len(argv) == 4:
            try:
                w, h = int(argv[2]), int(argv[3])
            except ValueError:
                return usage()
            if w < BOX_W or h < BOX_H:
                print(f'sprites-reference: the size must be at least {BOX_W}x{BOX_H}', file=sys.stderr)
                return 2
        try:
            make(argv[1], w, h)
        except InputError as e:
            print(f'sprites-reference: {e}', file=sys.stderr)
            return 2
        return 0
    if len(argv) == 2 and argv[0] == 'check':
        return check(argv[1])
    return usage()


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
