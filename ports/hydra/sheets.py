#!/usr/bin/env python3
"""Makes the game's sprites (ticket 060) from upstream's pictures: python3 sheets.py <folder of .png> <out folder>

<name>.ci4.png becomes <name>.rgba: "RGBA", width and height as two big-endian 16-bit numbers, then the pixels, 4 bytes each.
tools/assetc.py reads the PNG files; what else they carry (colour profiles) is left out. The bytes depend only on the input.
The floor's two level strips, 2 pixels wide, are laid side by side to the picture's width, so that the game draws each with one copy.
Each head has a mark, for players who cannot tell the colours apart: it is drawn on the head's notes, and marks.rgba has the four of them.
"""
import os
import struct
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools'))
import assetc  # noqa: E402

HEAD = 32  # of a .ptex, whose pixels are A, R, G, B
WIDE = 320  # the picture's width

CELL = 32  # a note's, in a picture of three steps by seven kinds
MARK = 11  # a mark with its edge
WHITE, EDGE = b'\xff\xff\xff\xff', b'\x28\x14\x18\xff'
# Heart, clover, diamond, star: heads 1 to 4.
MARKS = (
    ('.##...##.',
     '####.####',
     '#########',
     '#########',
     '.#######.',
     '..#####..',
     '...###...',
     '....#....'),
    ('...###...',
     '...###...',
     '...###...',
     '###.#.###',
     '#########',
     '###.#.###',
     '....#....',
     '...###...'),
    ('....#....',
     '...###...',
     '..#####..',
     '.#######.',
     '#########',
     '.#######.',
     '..#####..',
     '...###...',
     '....#....'),
    ('....#....',
     '....#....',
     '...###...',
     '#########',
     '.#######.',
     '..#####..',
     '.###.###.',
     '.#.....#.'),
)
# Where the mark's corner is in the cell of each kind: right below a note that looks like one, on the body of the two arrows.
PLACES = ((20, 18), (17, 8), (3, 8), (20, 18), (20, 18), (20, 18), (20, 18))


def write(out, name, w, h, rgba):
    assert len(rgba) == 4 * w * h
    with open(os.path.join(out, name + '.rgba'), 'wb') as f:
        f.write(b'RGBA' + struct.pack('>HH', w, h) + rgba)


def draw_mark(rgba, w, left, top, head):
    """Draws a mark with its corner at left, top: white, with a dark edge of one pixel around it."""
    inside = {(left + 1 + x, top + 1 + y) for y, row in enumerate(MARKS[head]) for x, c in enumerate(row) if c == '#'}
    around = {(x + i, y + j) for x, y in inside for i in (-1, 0, 1) for j in (-1, 0, 1)}
    for x, y in around:
        rgba[4 * (y * w + x):4 * (y * w + x) + 4] = WHITE if (x, y) in inside else EDGE


def main(source, out):
    names = sorted(n for n in os.listdir(source) if n.endswith('.ci4.png'))
    for name in names:
        with open(os.path.join(source, name), 'rb') as f:
            tex = assetc.convert_png(f.read())
        w, h = struct.unpack_from('>HH', tex, 8)
        px = tex[HEAD:]
        assert tex[:4] == b'PTEX' and len(px) == 4 * w * h
        rgba = bytearray(len(px))
        for i in range(4):
            rgba[i::4] = px[(i + 1) % 4::4]
        name = name[:-len('.ci4.png')]
        if name in ('floor-light', 'floor-bottom'):
            rgba = b''.join(rgba[y:y + 4 * w] * (WIDE // w) for y in range(0, len(rgba), 4 * w))
            w = WIDE
        if name[:-1] == 'note-' and int(name[-1]) < len(MARKS):  # note-4 is white: everybody's
            assert (w, h) == (3 * CELL, len(PLACES) * CELL)
            for kind, (x, y) in enumerate(PLACES):
                for step in range(3):
                    draw_mark(rgba, w, step * CELL + x, kind * CELL + y, int(name[-1]))
        write(out, name, w, h, rgba)
    if not names:
        sys.exit('sheets.py: no picture in ' + source)
    rgba = bytearray(4 * len(MARKS) * MARK * MARK)
    for head in range(len(MARKS)):
        draw_mark(rgba, len(MARKS) * MARK, head * MARK, 0, head)
    write(out, 'marks', len(MARKS) * MARK, MARK, rgba)


if __name__ == '__main__':
    main(*sys.argv[1:])
