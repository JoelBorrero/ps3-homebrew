#!/usr/bin/env python3
"""Writes the two models of 3D Basics (apps/basics3d, ticket 015), made for this project, as glTF 2.0 files with the
binary data inside a base64 data: URI, beside this script:

  cube.gltf      side 2 centred at the origin; 6 faces, 24 vertices, 36 indices
  pyramid.gltf   square base 2x2 at y = -1, apex (0, 1, 0); the base and 4 sides, 16 vertices, 18 indices

Flat-shaded: every face has its own vertices, which all carry the face's normal. Faces wind counter-clockwise seen
from outside (glTF's convention). One mesh with one triangle primitive per file: POSITION and NORMAL (float VEC3)
and 16-bit indices; no texture coordinates (tools/assetc.py writes 0, 0).

Byte order: glTF buffers are little-endian, so every number is packed with struct '<'. tools/assetc.py turns them
into the big-endian .pmsh files. Standard library only; the same bytes on every run and every Python 3.

  python3 make-models.py     (then regenerate.sh converts both and writes ../source/models.h)
"""
import base64
import json
import os
import struct

HERE = os.path.dirname(os.path.abspath(__file__))


def f32(x):
    """x rounded to a 32-bit float, as the file stores it."""
    return struct.unpack('<f', struct.pack('<f', x))[0]


def sub(a, b):
    return tuple(a[i] - b[i] for i in range(3))


def cross(a, b):
    return (a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0])


def dot(a, b):
    return sum(a[i] * b[i] for i in range(3))


def normalize(v):
    n = dot(v, v) ** 0.5
    return tuple(c / n for c in v)


def cube_faces():
    """6 faces of 4 corners each, counter-clockwise seen from outside, with their normals."""
    faces = []
    for n in ((1, 0, 0), (-1, 0, 0), (0, 1, 0), (0, -1, 0), (0, 0, 1), (0, 0, -1)):
        v = (0, 0, -1) if n[1] else (0, 1, 0)  # in-face "up"
        u = cross(v, n)  # in-face "right": u x v = n, so u, v turn counter-clockwise around n
        corners = [tuple(n[i] + su * u[i] + sv * v[i] for i in range(3))
                   for su, sv in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        faces.append((corners, n))
    return faces


def pyramid_faces():
    """The base (4 corners) and 4 sides (3 corners), counter-clockwise seen from outside, with their normals."""
    apex = (0, 1, 0)
    # Base corners counter-clockwise seen from above (+y): from above, +x is right and +z is towards the viewer.
    ring = [(-1, -1, 1), (1, -1, 1), (1, -1, -1), (-1, -1, -1)]
    faces = [(list(reversed(ring)), (0, -1, 0))]  # the base is seen from below
    for i in range(4):
        a, b = ring[i], ring[(i + 1) % 4]
        faces.append(([a, b, apex], normalize(cross(sub(b, a), sub(apex, a)))))
    return faces


def check_outward(faces):
    """Each face's winding gives its normal, which points away from the model's centre (both are centred on the
    y axis between y = -1 and 1, so (0, 0, 0) is inside)."""
    for corners, n in faces:
        w = cross(sub(corners[1], corners[0]), sub(corners[2], corners[0]))
        assert dot(w, n) > 0, 'a face winds against its normal'
        centre = tuple(sum(c[i] for c in corners) / len(corners) for i in range(3))
        assert dot(centre, n) > 0, 'a normal points inwards'


def gltf(faces):
    positions, normals, indices = [], [], []
    for corners, n in faces:
        base = len(positions)
        for c in corners:
            positions.append(tuple(f32(x) for x in c))
            normals.append(tuple(f32(x) for x in n))
        for k in range(1, len(corners) - 1):  # a fan: (0, 1, 2), (0, 2, 3)
            indices += [base, base + k, base + k + 1]
    pos_bytes = b''.join(struct.pack('<3f', *p) for p in positions)
    nrm_bytes = b''.join(struct.pack('<3f', *n) for n in normals)
    idx_bytes = struct.pack('<%dH' % len(indices), *indices)
    data = pos_bytes + nrm_bytes + idx_bytes
    data += bytes(-len(data) % 4)
    lo = [min(p[i] for p in positions) for i in range(3)]
    hi = [max(p[i] for p in positions) for i in range(3)]
    doc = {
        'asset': {'version': '2.0', 'generator': 'apps/basics3d/models/make-models.py'},
        'scene': 0,
        'scenes': [{'nodes': [0]}],
        'nodes': [{'mesh': 0}],
        'buffers': [{'byteLength': len(data),
                     'uri': 'data:application/octet-stream;base64,' + base64.b64encode(data).decode('ascii')}],
        'bufferViews': [
            {'buffer': 0, 'byteOffset': 0, 'byteLength': len(pos_bytes), 'target': 34962},
            {'buffer': 0, 'byteOffset': len(pos_bytes), 'byteLength': len(nrm_bytes), 'target': 34962},
            {'buffer': 0, 'byteOffset': len(pos_bytes) + len(nrm_bytes), 'byteLength': len(idx_bytes),
             'target': 34963},
        ],
        'accessors': [
            {'bufferView': 0, 'componentType': 5126, 'count': len(positions), 'type': 'VEC3', 'min': lo, 'max': hi},
            {'bufferView': 1, 'componentType': 5126, 'count': len(normals), 'type': 'VEC3'},
            {'bufferView': 2, 'componentType': 5123, 'count': len(indices), 'type': 'SCALAR'},
        ],
        'meshes': [{'primitives': [{'attributes': {'POSITION': 0, 'NORMAL': 1}, 'indices': 2, 'mode': 4}]}],
    }
    return (json.dumps(doc, indent=1, sort_keys=True) + '\n').encode('ascii'), len(positions), len(indices)


def main():
    for name, faces, nv, ni in (('cube', cube_faces(), 24, 36), ('pyramid', pyramid_faces(), 16, 18)):
        check_outward(faces)
        text, v, i = gltf(faces)
        assert (v, i) == (nv, ni), '%s: %d vertices and %d indices' % (name, v, i)
        with open(os.path.join(HERE, name + '.gltf'), 'wb') as f:
            f.write(text)


if __name__ == '__main__':
    main()
