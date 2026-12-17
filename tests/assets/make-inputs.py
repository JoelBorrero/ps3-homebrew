#!/usr/bin/env python3
"""Writes the test inputs of ticket 014 (the PNG, glTF and GLB files) into the folder this script is in.

Python 3 standard library only. The output is the same bytes on every run and every machine: the PNGs use stored
(uncompressed) deflate blocks written here, so no zlib build decides a byte. Run: python3 tests/assets/make-inputs.py
"""
import base64
import json
import os
import struct
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))


def chunk(kind, data):
    return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data) & 0xFFFFFFFF)


def stored_zlib(raw):
    """A zlib stream of stored deflate blocks (header 78 01, blocks of at most 65535 bytes, Adler-32)."""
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


def paeth(a, b, c):
    p = a + b - c
    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    return b if pb <= pc else c


def filter_row(ftype, cur, prev, bpp):
    out = bytearray([ftype])
    for i, x in enumerate(cur):
        a = cur[i - bpp] if i >= bpp else 0
        b = prev[i]
        c = prev[i - bpp] if i >= bpp else 0
        pred = (0, a, b, (a + b) // 2, paeth(a, b, c))[ftype]
        out.append((x - pred) & 0xFF)
    return bytes(out)


def filtered(rows, ftypes, bpp):
    prev = bytes(len(rows[0]))
    out = b''
    for row, ft in zip(rows, ftypes):
        out += filter_row(ft, row, prev, bpp)
        prev = row
    return out


def write_png(name, w, h, ctype, raw, extra=(), idat_parts=1):
    z = stored_zlib(raw)
    step = -(-len(z) // idat_parts)
    parts = [z[i:i + step] for i in range(0, len(z), step)]
    body = chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, ctype, 0, 0, 0))
    for kind, data in extra:
        body += chunk(kind, data)
    for p in parts:
        body += chunk(b'IDAT', p)
    body += chunk(b'IEND', b'')
    with open(os.path.join(HERE, name), 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + body)


def make_pngs():
    # rgba.png: 4x2 RGBA, row 0 filter Sub (1), row 1 filter Paeth (4), the data split over two IDAT chunks.
    rgba = [(255, 0, 0, 255), (0, 255, 0, 255), (0, 0, 255, 255), (255, 255, 255, 255),
            (0, 0, 0, 0), (255, 128, 0, 128), (1, 2, 3, 4), (250, 251, 252, 253)]
    rows = [bytes(v for px in rgba[0:4] for v in px), bytes(v for px in rgba[4:8] for v in px)]
    write_png('rgba.png', 4, 2, 6, filtered(rows, [1, 4], 4), idat_parts=2)
    # palette.png: 4x1, palette red, green, blue, white; tRNS has 3 entries, so white is opaque.
    write_png('palette.png', 4, 1, 3, b'\x00\x00\x01\x02\x03',
              extra=[(b'PLTE', bytes([255, 0, 0, 0, 255, 0, 0, 0, 255, 255, 255, 255])), (b'tRNS', bytes([255, 128, 0]))])
    # grey-alpha.png: 2x1, (grey, alpha) = (0, 255) and (200, 100).
    write_png('grey-alpha.png', 2, 1, 4, b'\x00' + bytes([0, 255, 200, 100]))
    # filters.png: 1x5 grey, row y uses filter type y.
    rows = [bytes([v]) for v in (10, 20, 30, 40, 50)]
    write_png('filters.png', 1, 5, 0, filtered(rows, [0, 1, 2, 3, 4], 1))
    # filters-rgb.png: 3x5 RGB, row y uses filter type y, pixel (x, y) = (200 + 20x - 10y, 30x + 40y + 10, 255 - 60x - 25y).
    rows = [bytes(v for x in range(3) for v in (200 + 20 * x - 10 * y, 30 * x + 40 * y + 10, 255 - 60 * x - 25 * y))
            for y in range(5)]
    write_png('filters-rgb.png', 3, 5, 2, filtered(rows, [0, 1, 2, 3, 4], 3))


def f32le(*v):
    return struct.pack('<%df' % len(v), *v)


def write_json(name, g):
    with open(os.path.join(HERE, name), 'w') as f:
        f.write(json.dumps(g, separators=(',', ':')) + '\n')


def make_gltf():
    # triangle.gltf: one triangle, a data: buffer, separate views, no mode, uint16 indices.
    pos = f32le(0, 1, 0, -1, -1, 0, 1, -1, 0)
    nrm = f32le(0, 0, 1, 0, 0, 1, 0, 0, 1)
    uvs = f32le(0.5, 0, 0, 1, 1, 1)
    ind = struct.pack('<3H', 0, 1, 2) + bytes(2)
    data = pos + nrm + uvs + ind
    write_json('triangle.gltf', {
        'asset': {'version': '2.0'},
        'buffers': [{'byteLength': len(data),
                     'uri': 'data:application/octet-stream;base64,' + base64.b64encode(data).decode('ascii')}],
        'bufferViews': [{'buffer': 0, 'byteOffset': 0, 'byteLength': 36}, {'buffer': 0, 'byteOffset': 36, 'byteLength': 36},
                        {'buffer': 0, 'byteOffset': 72, 'byteLength': 24}, {'buffer': 0, 'byteOffset': 96, 'byteLength': 6}],
        'accessors': [{'bufferView': 0, 'componentType': 5126, 'count': 3, 'type': 'VEC3', 'min': [-1, -1, 0], 'max': [1, 1, 0]},
                      {'bufferView': 1, 'componentType': 5126, 'count': 3, 'type': 'VEC3'},
                      {'bufferView': 2, 'componentType': 5126, 'count': 3, 'type': 'VEC2'},
                      {'bufferView': 3, 'componentType': 5123, 'count': 3, 'type': 'SCALAR'}],
        'meshes': [{'primitives': [{'attributes': {'POSITION': 0, 'NORMAL': 1, 'TEXCOORD_0': 2}, 'indices': 3}]}],
    })

    # quad.glb: two primitives of one triangle each; interleaved position and normal (byteStride 24), no UVs;
    # uint8 indices in the first, uint32 in the second.
    def inter(positions):
        return b''.join(f32le(*p, 0, 0, 1) for p in positions)
    v1 = inter([(-1, -1, 0), (1, -1, 0), (1, 1, 0)])
    v2 = inter([(-1, -1, 0), (1, 1, 0), (-1, 1, 0)])
    i1 = bytes([0, 1, 2]) + bytes(1)
    i2 = struct.pack('<3I', 0, 1, 2)
    bin_data = v1 + i1 + v2 + i2  # views at 0, 72, 76, 148; 160 bytes
    views = [{'buffer': 0, 'byteOffset': 0, 'byteLength': 72, 'byteStride': 24},
             {'buffer': 0, 'byteOffset': 72, 'byteLength': 3},
             {'buffer': 0, 'byteOffset': 76, 'byteLength': 72, 'byteStride': 24},
             {'buffer': 0, 'byteOffset': 148, 'byteLength': 12}]
    accessors = [{'bufferView': 0, 'byteOffset': 0, 'componentType': 5126, 'count': 3, 'type': 'VEC3', 'min': [-1, -1, 0], 'max': [1, 1, 0]},
                 {'bufferView': 0, 'byteOffset': 12, 'componentType': 5126, 'count': 3, 'type': 'VEC3'},
                 {'bufferView': 1, 'componentType': 5121, 'count': 3, 'type': 'SCALAR'},
                 {'bufferView': 2, 'byteOffset': 0, 'componentType': 5126, 'count': 3, 'type': 'VEC3', 'min': [-1, -1, 0], 'max': [1, 1, 0]},
                 {'bufferView': 2, 'byteOffset': 12, 'componentType': 5126, 'count': 3, 'type': 'VEC3'},
                 {'bufferView': 3, 'componentType': 5125, 'count': 3, 'type': 'SCALAR'}]
    g = {'asset': {'version': '2.0'}, 'buffers': [{'byteLength': len(bin_data)}], 'bufferViews': views, 'accessors': accessors,
         'meshes': [{'primitives': [{'attributes': {'POSITION': 0, 'NORMAL': 1}, 'indices': 2, 'mode': 4},
                                    {'attributes': {'POSITION': 3, 'NORMAL': 4}, 'indices': 5, 'mode': 4}]}]}
    js = json.dumps(g, separators=(',', ':')).encode('ascii')
    js += b' ' * (-len(js) % 4)
    bn = bin_data + bytes(-len(bin_data) % 4)
    body = struct.pack('<II', len(js), 0x4E4F534A) + js + struct.pack('<II', len(bn), 0x004E4942) + bn
    with open(os.path.join(HERE, 'quad.glb'), 'wb') as f:
        f.write(struct.pack('<4sII', b'glTF', 2, 12 + len(body)) + body)


if __name__ == '__main__':
    make_pngs()
    make_gltf()
