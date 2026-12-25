#!/usr/bin/env python3
"""Reference image and screenshot check for the First Triangle program (apps/triangle, ticket 011).

  python3 tools/triangle-reference.py make <out.png> [<width> <height>]   writes the reference (default 1280x720)
  python3 tools/triangle-reference.py check <screenshot.png>               compares a screenshot at 9 sample points

The geometry and colours are the ones apps/triangle draws: corners in clip space, mapped to pixels as the RSX
viewport does (x_px = (x + 1) / 2 * W, y_px = (1 - y) / 2 * H). A pixel is inside the triangle when the barycentric
weights of its centre are all >= 0; its colour is the weights times the corner colours, rounded.

check reads 8-bit RGB or RGBA non-interlaced PNGs of any size and compares R, G and B (alpha is ignored) with the
expected colour; a sample passes when each channel is within TOLERANCE. It exits 0 when all samples pass, 1 when
any fails, and 2 when the file cannot be read or is too small. Standard library only. PNG integers are big-endian (struct '>').
"""
import struct
import sys
import zlib

BACKGROUND = (0x10, 0x20, 0x40)  # 0xff102040, the clear colour of Hello PS3 and First Triangle
CORNERS = (  # (clip x, clip y), (r, g, b)
    ((0.0, 0.6), (255, 0, 0)),  # top: red
    ((-0.6, -0.6), (0, 255, 0)),  # bottom left: green
    ((0.6, -0.6), (0, 0, 255)),  # bottom right: blue
)
TOLERANCE = 24
MIN_EDGE_DISTANCE = 0.04  # of the image height, between a sample point and every edge of the triangle
SAMPLES = (  # name, (fraction of the width, fraction of the height)
    ('background-top-left', (0.05, 0.05)),
    ('background-top-right', (0.95, 0.05)),
    ('background-bottom-left', (0.05, 0.95)),
    ('background-bottom-right', (0.95, 0.95)),
    ('background-below', (0.5, 0.9)),
    ('centroid', (0.5, 0.6)),
    ('near-top', (0.5, 0.38)),  # weights 0.7 top, 0.15 each other corner
    ('near-bottom-left', (0.335, 0.71)),  # weights 0.7 bottom left
    ('near-bottom-right', (0.665, 0.71)),  # weights 0.7 bottom right
)
PNG_SIGNATURE = b'\x89PNG\r\n\x1a\n'


class PngError(Exception):
    pass


def corner_pixels(w, h):
    return [((x + 1) / 2 * w, (1 - y) / 2 * h) for (x, y), _ in CORNERS]


def weights(p, x, y):
    (x0, y0), (x1, y1), (x2, y2) = p
    d = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
    a = ((y1 - y2) * (x - x2) + (x2 - x1) * (y - y2)) / d
    b = ((y2 - y0) * (x - x2) + (x0 - x2) * (y - y2)) / d
    return a, b, 1 - a - b


def pixel(p, px, py):
    """The expected colour of pixel (px, py), sampled at its centre."""
    ws = weights(p, px + 0.5, py + 0.5)
    if min(ws) < 0:
        return BACKGROUND
    return tuple(int(sum(ws[k] * CORNERS[k][1][i] for k in range(3)) + 0.5) for i in range(3))


def sample_pixel(w, h, frac):
    return min(int(frac[0] * w), w - 1), min(int(frac[1] * h), h - 1)


def edge_distance(p, x, y):
    best = None
    for i in range(3):
        (ax, ay), (bx, by) = p[i], p[(i + 1) % 3]
        ex, ey = bx - ax, by - ay
        t = max(0.0, min(1.0, ((x - ax) * ex + (y - ay) * ey) / (ex * ex + ey * ey)))
        dx, dy = x - (ax + t * ex), y - (ay + t * ey)
        d = (dx * dx + dy * dy) ** 0.5
        best = d if best is None else min(best, d)
    return best


def assert_samples(w, h):
    p = corner_pixels(w, h)
    for name, frac in SAMPLES:
        px, py = sample_pixel(w, h, frac)
        d = edge_distance(p, px + 0.5, py + 0.5)
        if d < MIN_EDGE_DISTANCE * h:
            raise PngError(f'sample {name} is {d:.1f} px from an edge at {w}x{h}: the image is too small')


def chunk(kind, data):
    return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data) & 0xffffffff)


def make(path, w, h):
    assert_samples(w, h)
    p = corner_pixels(w, h)
    rows = []
    for py in range(h):
        row = bytearray([0])  # filter 0 on every row
        for px in range(w):
            row += bytes(pixel(p, px, py))
        rows.append(bytes(row))
    ihdr = struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)  # 8 bits, RGB, deflate, filter method 0, no interlace
    data = PNG_SIGNATURE + chunk(b'IHDR', ihdr) + chunk(b'IDAT', zlib.compress(b''.join(rows), 9)) + chunk(b'IEND', b'')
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
        raise PngError(f'cannot read {path}: {e.strerror}')
    if data[:8] != PNG_SIGNATURE:
        raise PngError(f'{path} is not a PNG file')
    pos, header, idat = 8, None, []
    while True:
        if pos + 8 > len(data):
            raise PngError(f'{path} is truncated')
        (n,) = struct.unpack('>I', data[pos:pos + 4])
        kind, body = data[pos + 4:pos + 8], data[pos + 8:pos + 8 + n]
        if len(body) != n:
            raise PngError(f'{path} is truncated')
        pos += 12 + n
        if kind == b'IHDR':
            if n != 13:
                raise PngError(f'{path} has a bad IHDR chunk')
            header = struct.unpack('>IIBBBBB', body)
        elif kind == b'IDAT':
            idat.append(body)
        elif kind == b'IEND':
            break
    if header is None:
        raise PngError(f'{path} has no IHDR chunk')
    w, h, depth, ctype, comp, filt, interlace = header
    if depth != 8 or ctype not in (2, 6):
        raise PngError(f'unsupported PNG (bit depth {depth}, colour type {ctype}); need 8-bit RGB or RGBA')
    if comp != 0 or filt != 0 or interlace != 0:
        raise PngError('unsupported PNG (interlaced or unknown compression or filter method)')
    if w == 0 or h == 0:
        raise PngError(f'{path} is empty')
    bpp = 3 if ctype == 2 else 4
    try:
        raw = zlib.decompress(b''.join(idat))
    except zlib.error as e:
        raise PngError(f'{path} has bad image data: {e}')
    stride = w * bpp
    if len(raw) < h * (stride + 1):
        raise PngError(f'{path} has too little image data')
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
            raise PngError(f'{path} has an unknown filter type {ftype} on row {y}')
        rows.append(line)
        prev = line
    return w, h, bpp, rows


def check(path):
    try:
        w, h, bpp, rows = read_png(path)
        assert_samples(w, h)
    except PngError as e:
        print(f'triangle-reference: {e}')
        return 2
    p = corner_pixels(w, h)
    passed = failed = 0
    for name, frac in SAMPLES:
        px, py = sample_pixel(w, h, frac)
        got = tuple(rows[py][px * bpp:px * bpp + 3])
        want = pixel(p, px, py)
        g, x = '(%d,%d,%d)' % got, '(%d,%d,%d)' % want
        if all(abs(got[i] - want[i]) <= TOLERANCE for i in range(3)):
            print(f'PASS {name} got {g} want {x} at ({px},{py})')
            passed += 1
        else:
            print(f'FAIL {name} got {g} want {x} at ({px},{py})')
            failed += 1
    print(f'triangle-reference: {passed} passed, {failed} failed')
    return 0 if failed == 0 else 1


def usage():
    print('usage: triangle-reference.py make <out.png> [<width> <height>] | check <screenshot.png>', file=sys.stderr)
    return 2


def main(argv):
    if len(argv) >= 2 and argv[0] == 'make' and len(argv) in (2, 4):
        w, h = 1280, 720
        if len(argv) == 4:
            try:
                w, h = int(argv[2]), int(argv[3])
            except ValueError:
                return usage()
            if w < 1 or h < 1:
                return usage()
        try:
            make(argv[1], w, h)
        except PngError as e:
            print(f'triangle-reference: {e}', file=sys.stderr)
            return 2
        return 0
    if len(argv) == 2 and argv[0] == 'check':
        return check(argv[1])
    return usage()


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
