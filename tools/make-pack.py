#!/usr/bin/env python3
"""make-pack: builds a Kart Racer pack (.kpk) from a folder of PNG and glTF files (format: docs/packs.md).

  make-pack.py <pack folder> <out.kpk> [--pkg <APPID> <out.pkg>]
  make-pack.py --c-array <pack folder> <out.h>

The folder holds pack.txt: key=value lines (LF line ends), `name` (1 to 24 printable ASCII characters), `drivers`
(1 to 4), and for each driver N `driverN.name` (1 to 16 printable characters), `driverN.mesh` (a .gltf or .glb file
in the folder), `driverN.texture` and `driverN.portrait` (PNG files in the folder) and `driverN.color` (6 hex digits).
Files are converted with tools/assetc.py's functions and checked against the pack limits: meshes at most 4,096
vertices and 12,288 indices, inside the kart space (+x forward, y up, origin on the ground at the kart's centre,
x -1.5..1.5, y 0..1.5, z -1..1); textures power-of-two sides from 16 to 256; portraits 64x64; the pack at most 2 MiB.
The .kpk is the same bytes on every run: entries sorted by name, each file used once.

--pkg also wraps the pack as a PS3 package (game data, CATEGORY GD) installing USRDIR/pack.kpk under
/dev_hdd0/game/<APPID>/, titled with the pack's name; APPID must be KPAK00001 to KPAK99999. It uses PSL1GHT's sfo
and pkg tools (source tools/ps3dev-env.sh first).
--c-array writes the .kpk as a C header instead (<folder name>_kpk[] and <folder name>_kpk_size), for tests.

Python 3 standard library only. On any error it prints "make-pack: <file>: <reason>" and exits 2, leaving no output.
"""
import math
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True  # importing assetc must leave no __pycache__ in the repo
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import assetc  # noqa: E402

MAX_SIZE = 2 * 1024 * 1024
MAX_ENTRIES = 64
MAX_MANIFEST = 4096
MAX_VERTICES = 4096
MAX_INDICES = 12288
SPACE = ((-1.5, 1.5), (0.0, 1.5), (-1.0, 1.0))
FIELDS = ('name', 'mesh', 'texture', 'portrait', 'color')
KIND = {'mesh': ('mesh', '.pmsh'), 'texture': ('tex', '.ptex'), 'portrait': ('face', '.ptex')}
SAFE_FILE = re.compile(r'^[A-Za-z0-9][A-Za-z0-9._-]*$')
APPID = re.compile(r'^KPAK[0-9]{5}$')


class PackError(Exception):
    def __init__(self, subject, reason):
        Exception.__init__(self, reason)
        self.subject = subject


def printable(s, lo, hi):
    return lo <= len(s) <= hi and all(0x20 <= ord(c) <= 0x7E for c in s)


def check_link(folder, path):
    if not assetc.below(path, folder):
        raise PackError(path, 'a link out of the pack folder')


def read_manifest(folder):
    path = os.path.join(folder, 'pack.txt')
    check_link(folder, path)
    try:
        with open(path, 'rb') as f:
            raw = f.read()
    except OSError as e:
        raise PackError(path, 'cannot read: %s' % e.strerror)
    if b'\r' in raw or b'\0' in raw:
        raise PackError(path, 'line ends must be LF only, with no CR or NUL')
    try:
        text = raw.decode('ascii')
    except UnicodeDecodeError:
        raise PackError(path, 'not ASCII')
    keys = {}
    lines = text.split('\n')
    if lines and lines[-1] == '':
        lines.pop()
    for n, line in enumerate(lines, 1):
        key, sep, value = line.partition('=')
        if not sep or not key or not value:
            raise PackError(path, 'line %d is not key=value' % n)
        if key in keys:
            raise PackError(path, 'line %d repeats the key %s' % (n, key))
        keys[key] = value
    for k in ('name', 'drivers'):
        if k not in keys:
            raise PackError(path, 'no %s key' % k)
    if not printable(keys['name'], 1, 24):
        raise PackError(path, 'name must be 1 to 24 printable ASCII characters')
    if keys['drivers'] not in ('1', '2', '3', '4'):
        raise PackError(path, 'drivers must be 1 to 4')
    count = int(keys['drivers'])
    known = {'name', 'drivers'} | {'driver%d.%s' % (n, f) for n in range(1, count + 1) for f in FIELDS}
    for k in keys:
        if k not in known:
            raise PackError(path, 'unknown key %s (drivers=%d)' % (k, count))
    drivers = []
    for n in range(1, count + 1):
        d = {}
        for f in FIELDS:
            k = 'driver%d.%s' % (n, f)
            if k not in keys:
                raise PackError(path, 'no %s key' % k)
            d[f] = keys[k]
        if not printable(d['name'], 1, 16):
            raise PackError(path, 'driver%d.name must be 1 to 16 printable ASCII characters' % n)
        if not re.match(r'^[0-9A-Fa-f]{6}$', d['color']):
            raise PackError(path, 'driver%d.color must be 6 hex digits' % n)
        for f in ('mesh', 'texture', 'portrait'):
            if not SAFE_FILE.match(d[f]):
                raise PackError(path, 'driver%d.%s must name a file in the pack folder' % (n, f))
        drivers.append(d)
    return keys['name'], drivers


def check_mesh(path, data):
    vc, ic = struct.unpack_from('>II', data, 8)
    if vc > MAX_VERTICES or ic > MAX_INDICES:
        raise PackError(path, '%d vertices and %d indices; a pack mesh holds at most %d and %d'
                        % (vc, ic, MAX_VERTICES, MAX_INDICES))
    bounds = struct.unpack_from('>6f', data, 24)
    for axis in range(3):
        lo, hi = bounds[axis], bounds[3 + axis]
        if not (math.isfinite(lo) and math.isfinite(hi)) or lo < SPACE[axis][0] or hi > SPACE[axis][1]:
            raise PackError(path, '%s goes from %g to %g, outside the kart space %g to %g (docs/packs.md: +x forward, '
                            'y up, origin on the ground at the kart\'s centre)'
                            % ('xyz'[axis], lo, hi, SPACE[axis][0], SPACE[axis][1]))


def check_texture(path, data, portrait):
    w, h = struct.unpack_from('>HH', data, 8)
    if portrait:
        if (w, h) != (64, 64):
            raise PackError(path, 'a portrait must be 64x64, not %dx%d' % (w, h))
    elif not all(16 <= s <= 256 and s & (s - 1) == 0 for s in (w, h)):
        raise PackError(path, 'a texture\'s sides must be powers of two from 16 to 256, not %dx%d' % (w, h))


def convert(folder, field, name):
    path = os.path.join(folder, name)
    check_link(folder, path)
    try:
        with open(path, 'rb') as f:
            data = f.read()
    except OSError as e:
        raise PackError(path, 'cannot read: %s' % e.strerror)
    try:
        if field == 'mesh':
            out = assetc.convert_mesh(data, folder)
        else:
            out = assetc.convert_png(data)
    except assetc.AssetError as e:
        raise PackError(path, str(e))
    if field == 'mesh':
        check_mesh(path, out)
    else:
        check_texture(path, out, field == 'portrait')
    return out


def build(folder):
    """Returns (pack name, .kpk bytes)."""
    name, drivers = read_manifest(folder)
    entries = {}
    sources = {}  # (field kind, file) -> entry name
    counters = {}
    manifest = ['name=' + name, 'drivers=%d' % len(drivers)]
    for n, d in enumerate(drivers, 1):
        manifest.append('driver%d.name=%s' % (n, d['name']))
        for f in ('mesh', 'texture', 'portrait'):
            prefix, ext = KIND[f]
            key = (prefix, d[f])
            if key not in sources:
                counters[prefix] = counters.get(prefix, 0) + 1
                entry = '%s%d%s' % (prefix, counters[prefix], ext)
                sources[key] = entry
                entries[entry] = convert(folder, f, d[f])
            manifest.append('driver%d.%s=%s' % (n, f, sources[key]))
        manifest.append('driver%d.color=%s' % (n, d['color'].lower()))
    text = ('\n'.join(manifest) + '\n').encode('ascii')
    if len(text) > MAX_MANIFEST:
        raise PackError(os.path.join(folder, 'pack.txt'), 'the manifest is over 4 KiB')
    entries['pack.txt'] = text
    if len(entries) > MAX_ENTRIES:
        raise PackError(folder, 'more than %d entries' % MAX_ENTRIES)
    names = sorted(entries, key=lambda s: s.encode('ascii'))
    pos = 32 + 24 * len(names)
    pos += -pos % 16
    table, body = b'', b''
    for e in names:
        pad = -pos % 16
        body += bytes(pad)
        pos += pad
        table += e.encode('ascii').ljust(16, b'\0') + struct.pack('>II', pos, len(entries[e]))
        body += entries[e]
        pos += len(entries[e])
    head = b'KPAK' + struct.pack('>HHI', 1, len(names), pos) + bytes(20)
    out = head + table
    out += bytes(-len(out) % 16) + body
    if len(out) != pos:
        raise PackError(folder, 'internal error: size %d is not %d' % (len(out), pos))
    if len(out) > MAX_SIZE:
        raise PackError(folder, 'the pack is %d bytes; at most %d (2 MiB)' % (len(out), MAX_SIZE))
    return name, out


def c_array(folder, data):
    ident = re.sub(r'[^A-Za-z0-9_]', '_', os.path.basename(os.path.normpath(folder))) + '_kpk'
    if ident[0].isdigit():
        ident = '_' + ident
    lines = ['/* Generated by tools/make-pack.py --c-array from %s. Do not edit. */'
             % os.path.basename(os.path.normpath(folder)),
             'static const unsigned char %s[] __attribute__((aligned(16), unused)) = {' % ident]
    for i in range(0, len(data), 16):
        lines.append('  ' + ', '.join('0x%02x' % b for b in data[i:i + 16]) + ',')
    lines.append('};')
    lines.append('static const unsigned long %s_size __attribute__((unused)) = %d;' % (ident, len(data)))
    return ('\n'.join(lines) + '\n').encode('ascii')


SFO_XML = """<?xml version="1.0" ?>
<sfo>
	<value name="APP_VER" type="string">01.00</value>
	<value name="ATTRIBUTE" type="integer">0</value>
	<value name="CATEGORY" type="string">GD</value>
	<value name="PARENTAL_LEVEL" type="integer">0</value>
	<value name="PS3_SYSTEM_VER" type="string">01.8000</value>
	<value name="TITLE" type="string">Kart Racer pack</value>
	<value name="TITLE_ID" type="string">KPAK00000</value>
	<value name="VERSION" type="string">01.00</value>
</sfo>
"""


def tool(name):
    found = shutil.which(name)
    if found is None and os.environ.get('PS3DEV'):
        cand = os.path.join(os.environ['PS3DEV'], 'bin', name)
        found = cand if os.access(cand, os.X_OK) else None
    if found is None:
        raise PackError(name, 'PSL1GHT\'s %s tool not found (source tools/ps3dev-env.sh first)' % name)
    return found


def make_pkg(title, appid, kpk, out):
    if not APPID.match(appid) or appid == 'KPAK00000':
        raise PackError(appid, 'a pack APPID must be KPAK00001 to KPAK99999')
    sfo, pkg = tool('sfo'), tool('pkg')
    work = tempfile.mkdtemp(prefix='make-pack-')
    try:
        root = os.path.join(work, 'pkg')
        os.makedirs(os.path.join(root, 'USRDIR'))
        with open(os.path.join(root, 'USRDIR', 'pack.kpk'), 'wb') as f:
            f.write(kpk)
        with open(os.path.join(work, 'sfo.xml'), 'w', encoding='ascii') as f:
            f.write(SFO_XML)
        for cmd in ([sfo, '--title', title, '--appid', appid, '-f', os.path.join(work, 'sfo.xml'),
                     os.path.join(root, 'PARAM.SFO')],
                    [pkg, '--contentid', 'UP0001-%s_00-0000000000000000' % appid, root + '/',
                     os.path.join(work, 'out.pkg')]):
            r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
            if r.returncode != 0:
                raise PackError(out, '%s failed: %s' % (os.path.basename(cmd[0]),
                                                        r.stdout.decode('ascii', 'replace').strip()))
        if not os.path.isfile(os.path.join(work, 'out.pkg')):
            raise PackError(out, 'pkg wrote no package')
        with open(os.path.join(work, 'out.pkg'), 'rb') as f:
            assetc.write_atomic(out, f.read())
    finally:
        shutil.rmtree(work, ignore_errors=True)


def run(argv):
    args = argv[1:]
    if len(args) == 3 and args[0] == '--c-array':
        _, data = build(args[1])
        assetc.write_atomic(args[2], c_array(args[1], data))
        return
    if len(args) == 2 or (len(args) == 5 and args[2] == '--pkg'):
        title, data = build(args[0])
        if len(args) == 5 and (not APPID.match(args[3]) or args[3] == 'KPAK00000'):
            raise PackError(args[3], 'a pack APPID must be KPAK00001 to KPAK99999')
        assetc.write_atomic(args[1], data)
        if len(args) == 5:
            try:
                make_pkg(title, args[3], data, args[4])
            except BaseException:
                os.unlink(args[1])
                raise
        return
    raise PackError('make-pack', 'usage: make-pack.py <pack folder> <out.kpk> [--pkg <APPID> <out.pkg>] | '
                    '--c-array <pack folder> <out.h>')


def main(argv):
    try:
        run(argv)
    except PackError as e:
        print('make-pack: %s: %s' % (e.subject, e), file=sys.stderr)
        return 2
    except Exception as e:  # any other failure is still one clean line, never a traceback
        print('make-pack: %s: %s' % (type(e).__name__, e), file=sys.stderr)
        return 2
    return 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
