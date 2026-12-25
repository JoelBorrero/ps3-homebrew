#!/usr/bin/env python3
"""assetc: converts PNG images and glTF 2.0 meshes into the PS3 engine's binary formats (see docs/asset-converter.md).

  assetc.py tex <in.png> <out.ptex>
  assetc.py mesh <in.gltf|in.glb> <out.pmsh>
  assetc.py header <out.h> <name>=<file> [<name>=<file> ...]

Python 3 standard library only. Every number written is big-endian. The output bytes depend only on the input.
On any error it prints "assetc: <file>: <reason>" and exits 2, leaving no output file.
"""
import base64
import json
import math
import os
import re
import struct
import sys
import tempfile
import zlib


class AssetError(Exception):
    pass


def fail(reason):
    raise AssetError(reason)


# ---------------------------------------------------------------------------------------------------------------
# PNG -> .ptex

PNG_SIGNATURE = b'\x89PNG\r\n\x1a\n'
MAX_TEX = 4096
CHANNELS = {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}


def png_chunks(data):
    pos = 8
    while True:
        if pos + 12 > len(data):
            fail('truncated PNG (no IEND chunk)')
        (length,) = struct.unpack_from('>I', data, pos)
        kind = data[pos + 4:pos + 8]
        end = pos + 8 + length
        if end + 4 > len(data):
            fail('truncated PNG chunk %r' % kind)
        body = data[pos + 8:end]
        (crc,) = struct.unpack_from('>I', data, end)
        if crc != zlib.crc32(kind + body) & 0xFFFFFFFF:
            fail('bad CRC in chunk %r' % kind)
        yield kind, body
        if kind == b'IEND':
            if end + 4 != len(data):
                fail('data after the IEND chunk (save the image again)')
            return
        pos = end + 4


def paeth(a, b, c):
    p = a + b - c
    pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
    if pa <= pb and pa <= pc:
        return a
    return b if pb <= pc else c


def unfilter(raw, w, h, bpp):
    stride = w * bpp
    rows = []
    prev = bytearray(stride)
    pos = 0
    for _ in range(h):
        ft = raw[pos]
        cur = bytearray(raw[pos + 1:pos + 1 + stride])
        pos += 1 + stride
        if ft > 4:
            fail('bad filter type %d' % ft)
        for i in range(stride):
            a = cur[i - bpp] if i >= bpp else 0
            b = prev[i]
            c = prev[i - bpp] if i >= bpp else 0
            if ft == 1:
                cur[i] = (cur[i] + a) & 0xFF
            elif ft == 2:
                cur[i] = (cur[i] + b) & 0xFF
            elif ft == 3:
                cur[i] = (cur[i] + ((a + b) >> 1)) & 0xFF
            elif ft == 4:
                cur[i] = (cur[i] + paeth(a, b, c)) & 0xFF
        rows.append(cur)
        prev = cur
    return rows


def convert_png(data):
    if data[:8] != PNG_SIGNATURE:
        fail('not a PNG file')
    ihdr = None
    plte = None
    trns = None
    idat = []
    first = True
    for kind, body in png_chunks(data):
        if first:
            if kind != b'IHDR' or len(body) != 13:
                fail('the first chunk is not a valid IHDR')
            ihdr = struct.unpack('>IIBBBBB', body)
            first = False
        elif kind == b'IHDR':
            fail('second IHDR chunk')
        elif kind == b'PLTE':
            if plte is not None:
                fail('second PLTE chunk')
            plte = body
        elif kind == b'tRNS':
            trns = body
        elif kind == b'IDAT':
            idat.append(body)
        elif kind != b'IEND' and not kind[0] & 0x20:  # a capital first letter: the image cannot be read without it
            fail('unknown critical chunk %r' % kind)
    w, h, depth, ctype, comp, filt, interlace = ihdr
    if depth != 8:
        fail('only 8-bit images are supported (bit depth %d)' % depth)
    if ctype not in CHANNELS:
        fail('unsupported colour type %d' % ctype)
    if comp != 0 or filt != 0:
        fail('unknown compression or filter method')
    if interlace != 0:
        fail('interlaced images are not supported')
    if not (1 <= w <= MAX_TEX and 1 <= h <= MAX_TEX):
        fail('size %dx%d is outside 1 to %d' % (w, h, MAX_TEX))
    if not idat:
        fail('no IDAT chunk')
    palette = None
    if ctype == 3:
        if plte is None:
            fail('palette image without PLTE')
        if len(plte) == 0 or len(plte) % 3 or len(plte) > 768:
            fail('bad PLTE length')
        palette = [plte[i:i + 3] for i in range(0, len(plte), 3)]
    if trns is not None:
        if ctype != 3:
            fail('tRNS is only supported on palette images')
        if len(trns) > len(palette):
            fail('tRNS has more entries than the palette')
    bpp = CHANNELS[ctype]
    expected = (1 + w * bpp) * h
    d = zlib.decompressobj()
    try:
        raw = d.decompress(b''.join(idat), expected + 1)
    except zlib.error as e:
        fail('bad image data: %s' % e)
    if len(raw) > expected:
        fail('image data is longer than the image needs')
    if len(raw) < expected or not d.eof:
        fail('image data is shorter than the image needs')
    if d.unused_data:
        fail('data after the end of the image data stream')
    rows = unfilter(raw, w, h, bpp)
    out = bytearray()
    alpha = list(trns) + [255] * (len(palette) - len(trns)) if ctype == 3 and trns is not None else None
    for row in rows:
        for x in range(w):
            px = row[x * bpp:(x + 1) * bpp]
            if ctype == 0:
                out += bytes((255, px[0], px[0], px[0]))
            elif ctype == 2:
                out += bytes((255, px[0], px[1], px[2]))
            elif ctype == 3:
                if px[0] >= len(palette):
                    fail('palette index %d is past the PLTE entries' % px[0])
                out += bytes((alpha[px[0]] if alpha else 255,)) + palette[px[0]]
            elif ctype == 4:
                out += bytes((px[1], px[0], px[0], px[0]))
            else:
                out += bytes((px[3], px[0], px[1], px[2]))
    pitch = w * 4
    return b'PTEX' + struct.pack('>HHHHIII', 1, 1, w, h, pitch, 32, pitch * h) + bytes(8) + bytes(out)


# ---------------------------------------------------------------------------------------------------------------
# glTF -> .pmsh

GLB_JSON = 0x4E4F534A
GLB_BIN = 0x004E4942
COMPONENT = {5121: ('B', 1), 5123: ('H', 2), 5125: ('I', 4), 5126: ('f', 4)}
TYPE_SIZE = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3}


def want_int(v, what, lo=None, hi=None):
    if isinstance(v, bool) or not isinstance(v, int):
        fail('%s is not an integer' % what)
    if (lo is not None and v < lo) or (hi is not None and v > hi):
        fail('%s is out of range' % what)
    return v


def want_list(v, what):
    if not isinstance(v, list):
        fail('%s is not an array' % what)
    return v


def want_dict(v, what):
    if not isinstance(v, dict):
        fail('%s is not an object' % what)
    return v


def parse_glb(data):
    if len(data) < 20:
        fail('truncated GLB')
    magic, version, total = struct.unpack_from('<4sII', data, 0)
    if version != 2:
        fail('GLB version %d is not 2' % version)
    if total != len(data):
        fail('GLB length field %d is not the file size %d' % (total, len(data)))
    pos = 12
    chunks = []
    while pos < len(data):
        if pos + 8 > len(data):
            fail('truncated GLB chunk header')
        length, kind = struct.unpack_from('<II', data, pos)
        if length % 4:
            fail('GLB chunk length is not a multiple of 4')
        if pos + 8 + length > len(data):
            fail('GLB chunk runs past the end of the file')
        chunks.append((kind, data[pos + 8:pos + 8 + length]))
        pos += 8 + length
    if not chunks or chunks[0][0] != GLB_JSON or len(chunks) > 2 or (len(chunks) == 2 and chunks[1][0] != GLB_BIN):
        fail('a GLB must hold a JSON chunk, then an optional BIN chunk')
    return chunks[0][1], (chunks[1][1] if len(chunks) == 2 else None)


def below(path, folder):
    """Whether path, with every link followed, lies in folder or deeper."""
    return os.path.realpath(path).startswith(os.path.join(os.path.realpath(folder), ''))


SAFE_URI = re.compile(r'^[A-Za-z0-9._-]+(/[A-Za-z0-9._-]+)*$')


class Gltf:
    def __init__(self, doc, basedir, glb_bin):
        self.doc = want_dict(doc, 'the glTF document')
        self.basedir = basedir
        self.glb_bin = glb_bin
        self.buffers = {}
        asset = want_dict(doc.get('asset'), 'asset')
        if asset.get('version') != '2.0':
            fail('asset.version is %r, not "2.0"' % (asset.get('version'),))
        if asset.get('minVersion', '2.0') != '2.0':
            fail('asset.minVersion is %r, not "2.0"' % (asset['minVersion'],))
        req = doc.get('extensionsRequired')
        if req is not None and (not isinstance(req, list) or req):
            fail('extensionsRequired is not supported')

    def buffer(self, index):
        if index in self.buffers:
            return self.buffers[index]
        entries = want_list(self.doc.get('buffers'), 'buffers')
        want_int(index, 'buffer index', 0, len(entries) - 1)
        b = want_dict(entries[index], 'buffer')
        length = want_int(b.get('byteLength'), 'buffer byteLength', 1)
        uri = b.get('uri')
        if uri is None:
            if index != 0 or self.glb_bin is None:
                fail('buffer %d has no uri and no GLB BIN chunk' % index)
            data = self.glb_bin
        elif not isinstance(uri, str):
            fail('buffer uri is not a string')
        elif uri.startswith('data:'):
            m = re.match(r'^data:[^,;]*;base64,(.*)$', uri, re.S)
            if not m:
                fail('buffer data: URI is not base64')
            try:
                data = base64.b64decode(m.group(1), validate=True)
            except ValueError as e:
                fail('bad base64 in buffer: %s' % e)
        else:
            if not SAFE_URI.match(uri) or any(p in ('.', '..') for p in uri.split('/')):
                fail('buffer uri %r is not a plain relative file name' % uri)
            if self.basedir is None:
                fail('buffer file uri in a GLB')
            if not below(os.path.join(self.basedir, uri), self.basedir):
                fail('buffer uri %r is a link out of the folder' % uri)
            with open(os.path.join(self.basedir, uri), 'rb') as f:
                data = f.read()
        if len(data) < length:
            fail('buffer %d is shorter than its byteLength' % index)
        data = data[:length]
        self.buffers[index] = data
        return data

    def accessor(self, index, types, comps, what, attribute=True):
        """Returns the list of tuples read from accessor `index`; every read is checked against view and buffer."""
        accs = want_list(self.doc.get('accessors'), 'accessors')
        want_int(index, what + ' accessor index', 0, len(accs) - 1)
        a = want_dict(accs[index], 'accessor')
        if 'sparse' in a:
            fail('sparse accessors are not supported')
        if a.get('normalized'):
            fail('normalized accessors are not supported')
        if 'bufferView' not in a:
            fail('%s accessor has no bufferView' % what)
        ctype = want_int(a.get('componentType'), 'componentType')
        if ctype not in comps:
            fail('%s has an unsupported componentType %d' % (what, ctype))
        atype = a.get('type')
        if atype not in types:
            fail('%s has type %r, expected %s' % (what, atype, '/'.join(types)))
        count = want_int(a.get('count'), 'accessor count', 1)
        fmt, csize = COMPONENT[ctype]
        n = TYPE_SIZE[atype]
        esize = csize * n
        views = want_list(self.doc.get('bufferViews'), 'bufferViews')
        want_int(a['bufferView'], 'bufferView index', 0, len(views) - 1)
        v = want_dict(views[a['bufferView']], 'bufferView')
        buf = self.buffer(want_int(v.get('buffer'), 'view buffer', 0))
        voff = want_int(v.get('byteOffset', 0), 'view byteOffset', 0)
        vlen = want_int(v.get('byteLength'), 'view byteLength', 1)
        if voff + vlen > len(buf):
            fail('a buffer view runs past its buffer')
        stride = esize
        if 'byteStride' in v:
            stride = want_int(v['byteStride'], 'byteStride', esize, 252)
            if stride % 4 or not attribute:
                fail('unsupported byteStride %d' % stride)
        aoff = want_int(a.get('byteOffset', 0), 'accessor byteOffset', 0)
        if aoff + (count - 1) * stride + esize > vlen:
            fail('%s accessor runs past its buffer view' % what)
        out = []
        for i in range(count):
            vals = struct.unpack_from('<' + fmt * n, buf, voff + aoff + i * stride)
            if fmt == 'f' and not all(math.isfinite(x) for x in vals):
                fail('%s holds a NaN or infinite value' % what)
            out.append(vals)
        return out


def convert_mesh(data, basedir):
    glb_bin = None
    if data[:4] == b'glTF':
        js, glb_bin = parse_glb(data)
    elif data[:8] == PNG_SIGNATURE:
        fail('not a glTF file')
    else:
        js = data
    try:
        doc = json.loads(js.decode('utf-8'))
    except (UnicodeDecodeError, ValueError) as e:
        fail('not glTF JSON: %s' % e)
    g = Gltf(doc, basedir, glb_bin)
    meshes = want_list(doc.get('meshes'), 'meshes')
    if not meshes:
        fail('no meshes')
    prims = want_list(want_dict(meshes[0], 'mesh').get('primitives'), 'primitives')
    if not prims:
        fail('the first mesh has no primitives')
    verts = []
    indices = []
    for pi, p in enumerate(prims):
        p = want_dict(p, 'primitive')
        if want_int(p.get('mode', 4), 'mode') != 4:
            fail('primitive %d: only triangles (mode 4) are supported' % pi)
        attrs = want_dict(p.get('attributes'), 'attributes')
        for need in ('POSITION', 'NORMAL'):
            if need not in attrs:
                fail('primitive %d has no %s' % (pi, need))
        pos = g.accessor(attrs['POSITION'], ('VEC3',), (5126,), 'POSITION')
        nrm = g.accessor(attrs['NORMAL'], ('VEC3',), (5126,), 'NORMAL')
        uv = g.accessor(attrs['TEXCOORD_0'], ('VEC2',), (5126,), 'TEXCOORD_0') if 'TEXCOORD_0' in attrs else None
        if len(nrm) != len(pos) or (uv is not None and len(uv) != len(pos)):
            fail('primitive %d: attribute counts differ' % pi)
        base = len(verts)
        if 'indices' in p:
            idx = [t[0] for t in g.accessor(p['indices'], ('SCALAR',), (5121, 5123, 5125), 'indices', attribute=False)]
        else:
            idx = list(range(len(pos)))
        if len(idx) < 3 or len(idx) % 3:
            fail('primitive %d: index count %d is not a multiple of 3' % (pi, len(idx)))
        for i in idx:
            if i > 65535:
                fail('primitive %d: index %d is above 65535' % (pi, i))
            if i >= len(pos):
                fail('primitive %d: index %d is not below the vertex count %d' % (pi, i, len(pos)))
        for k in range(len(pos)):
            verts.append(tuple(pos[k]) + tuple(nrm[k]) + (tuple(uv[k]) if uv is not None else (0.0, 0.0)))
        indices += [base + i for i in idx]
    if not 1 <= len(verts) <= 65535:
        fail('%d vertices; the format holds 1 to 65535' % len(verts))
    lo = [min(v[i] for v in verts) for i in range(3)]
    hi = [max(v[i] for v in verts) for i in range(3)]
    ib = struct.pack('>%dH' % len(indices), *indices)
    ib += bytes(-len(ib) % 4)
    vb = b''.join(struct.pack('>8f', *v) for v in verts)
    head = b'PMSH' + struct.pack('>HHIIII', 1, 1, len(verts), len(indices), 64, 64 + 32 * len(verts))
    return head + struct.pack('>6f', *lo, *hi) + bytes(16) + vb + ib


# ---------------------------------------------------------------------------------------------------------------
# header

def make_header(pairs):
    lines = ['/* Generated by tools/assetc.py header. Do not edit. */', '#ifndef ASSETC_GENERATED_H',
             '#define ASSETC_GENERATED_H', '']
    for name, path in pairs:
        with open(path, 'rb') as f:
            data = f.read()
        if not data:
            fail('%s is empty' % path)
        lines.append('static const unsigned char %s[] __attribute__((aligned(16), unused)) = {' % name)
        for i in range(0, len(data), 16):
            lines.append('  ' + ', '.join('0x%02x' % b for b in data[i:i + 16]) + ',')
        lines.append('};')
        lines.append('static const unsigned long %s_size __attribute__((unused)) = %d;' % (name, len(data)))
        lines.append('')
    lines.append('#endif')
    return ('\n'.join(lines) + '\n').encode('ascii')


# ---------------------------------------------------------------------------------------------------------------

def write_atomic(path, data):
    d = os.path.dirname(os.path.abspath(path))
    fd, tmp = tempfile.mkstemp(dir=d, prefix='.assetc-')
    try:
        with os.fdopen(fd, 'wb') as f:
            f.write(data)
        umask = os.umask(0)
        os.umask(umask)
        os.chmod(tmp, 0o666 & ~umask)  # mkstemp makes 0600; give the file the mode open() would
        os.replace(tmp, path)
    except BaseException:
        try:
            os.unlink(tmp)
        except OSError:
            pass
        raise


def run(argv):
    """Returns nothing; raises AssetError (with .file set by the caller) on any failure."""
    cmd = argv[1] if len(argv) > 1 else ''
    if cmd == 'tex' and len(argv) == 4:
        with open(argv[2], 'rb') as f:
            data = f.read()
        write_atomic(argv[3], convert_png(data))
    elif cmd == 'mesh' and len(argv) == 4:
        with open(argv[2], 'rb') as f:
            data = f.read()
        write_atomic(argv[3], convert_mesh(data, os.path.dirname(os.path.abspath(argv[2]))))
    elif cmd == 'header' and len(argv) >= 4:
        pairs = []
        for item in argv[3:]:
            name, sep, path = item.partition('=')
            if not sep or not re.match(r'^[A-Za-z_][A-Za-z0-9_]*$', name) or not path:
                fail('bad argument %r, expected name=file' % item)
            pairs.append((name, path))
        write_atomic(argv[2], make_header(pairs))
    else:
        raise AssetError('usage: assetc.py tex <in.png> <out.ptex> | mesh <in.gltf|in.glb> <out.pmsh> | '
                         'header <out.h> <name>=<file> ...')


def main(argv):
    subject = argv[2] if len(argv) > 2 else 'assetc'
    try:
        run(argv)
    except AssetError as e:
        print('assetc: %s: %s' % (subject, e), file=sys.stderr)
        return 2
    except Exception as e:  # any other failure is still one clean line, never a traceback
        print('assetc: %s: %s: %s' % (subject, type(e).__name__, e), file=sys.stderr)
        return 2
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
