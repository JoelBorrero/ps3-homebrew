#!/usr/bin/env python3
"""Reference image for Switch Breakout (apps/breakout, ticket 026), made from the switch-host test's frame dump.

  python3 tools/breakout-reference.py <frame.rgba> <out.png>          writes the PNG
  python3 tools/breakout-reference.py --check <ref.png> <frame.rgba>  compares the PNG's pixels with the dump

<frame.rgba> is what tests/switch-host/xlat_breakout writes when BREAKOUT_DUMP names a file: frame 300 of the
scripted run, 1280x720 pixels, rows top to bottom, each pixel the bytes R, G, B, A as the translated game wrote
them (it draws with libnx's RGBA8 values stored little-endian). The PNG is 8-bit RGB: alpha is left out, as the
screen ignores it. It is written with zlib level 9 and filter 0 on every row; its bytes depend on zlib's version,
so --check compares decoded pixels, not bytes, and accepts any 8-bit RGB or RGBA PNG of the right size (the
reader is tools/sprites-reference.py's, imported). --check prints 'breakout-reference: <n> pixels differ' and
exits 0 when n is 0, 1 when not, and 2 when a file cannot be read. docs/images/breakout-reference.png is made from
the dump that .pipeline/026-framebuffer-game/checks.sh makes (see docs/breakout.md). The picture shows the game's
own MIT-licensed graphics (third_party/switch-breakout). Standard library only. PNG integers are big-endian
(struct '>').
"""
import importlib.util
import os
import struct
import sys
import zlib

sys.dont_write_bytecode = True  # importing sprites-reference.py must not write tools/__pycache__
HERE = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location('sprites_reference', os.path.join(HERE, 'sprites-reference.py'))
S = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(S)

W, H = 1280, 720
DUMP_SIZE = W * H * 4


def read_dump(path):
    """The dump's RGB rows: H byte strings of W * 3 bytes."""
    try:
        with open(path, 'rb') as f:
            data = f.read()
    except OSError as e:
        raise S.InputError(f'cannot read {path}: {e.strerror}')
    if len(data) != DUMP_SIZE:
        raise S.InputError(f'{path} is {len(data)} bytes, not {DUMP_SIZE} (1280 x 720 x 4)')
    rows = []
    for y in range(H):
        row = data[y * W * 4:(y + 1) * W * 4]
        rgb = bytearray(W * 3)
        rgb[0::3] = row[0::4]
        rgb[1::3] = row[1::4]
        rgb[2::3] = row[2::4]
        rows.append(bytes(rgb))
    return rows


def write(dump, out):
    rows = read_dump(dump)
    raw = b''.join(b'\x00' + r for r in rows)  # filter 0 on every row
    ihdr = struct.pack('>IIBBBBB', W, H, 8, 2, 0, 0, 0)  # 8 bits, RGB, deflate, no interlace
    data = (S.PNG_SIGNATURE + S.chunk(b'IHDR', ihdr) + S.chunk(b'IDAT', zlib.compress(raw, 9)) +
            S.chunk(b'IEND', b''))
    with open(out, 'wb') as f:
        f.write(data)


def check(png, dump):
    try:
        want = read_dump(dump)
        w, h, bpp, rows = S.read_png(png)
    except S.InputError as e:
        print(f'breakout-reference: {e}')
        return 2
    if (w, h) != (W, H):
        print(f'breakout-reference: {png} is {w}x{h}, not {W}x{H}')
        return 1
    differ = 0
    for y in range(H):
        got = bytes(rows[y])
        if bpp == 4:
            rgb = bytearray(W * 3)
            rgb[0::3], rgb[1::3], rgb[2::3] = got[0::4], got[1::4], got[2::4]
            got = bytes(rgb)
        if got != want[y]:
            differ += sum(1 for x in range(W) if got[x * 3:x * 3 + 3] != want[y][x * 3:x * 3 + 3])
    print(f'breakout-reference: {differ} pixels differ')
    return 0 if differ == 0 else 1


def usage():
    print('usage: breakout-reference.py <frame.rgba> <out.png> | --check <ref.png> <frame.rgba>', file=sys.stderr)
    return 2


def main(argv):
    if len(argv) == 3 and argv[0] == '--check':
        return check(argv[1], argv[2])
    if len(argv) == 2 and not argv[0].startswith('-'):
        try:
            write(argv[0], argv[1])
        except S.InputError as e:
            print(f'breakout-reference: {e}', file=sys.stderr)
            return 2
        return 0
    return usage()


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
