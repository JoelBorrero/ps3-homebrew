#!/usr/bin/env python3
"""Makes the game's sprites (ticket 060) from upstream's pictures: python3 sheets.py <folder of .png> <out folder>

<name>.ci4.png becomes <name>.rgba: "RGBA", width and height as two big-endian 16-bit numbers, then the pixels, 4 bytes each.
tools/assetc.py reads the PNG files; what else they carry (colour profiles) is left out. The bytes depend only on the input.
"""
import os
import struct
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools'))
import assetc  # noqa: E402

HEAD = 32  # of a .ptex, whose pixels are A, R, G, B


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
        with open(os.path.join(out, name[:-len('.ci4.png')] + '.rgba'), 'wb') as f:
            f.write(b'RGBA' + struct.pack('>HH', w, h) + rgba)
    if not names:
        sys.exit('sheets.py: no picture in ' + source)


if __name__ == '__main__':
    main(*sys.argv[1:])
