#!/usr/bin/env bash
# Tests of small faults that eight tools had before ticket 055. Run in the lanes container, or on another Linux with
# python3; no SDK, docker or emulator is needed:
#   bash tests/tools/small_tools_test.sh [case ...]
# docker, make, git, curl and RPCS3 are stand-ins, so no real toolchain or install is touched. No case depends on how
# fast the machine is: it waits for a state, never for a time, and looks only at its own folders and processes. The limits
# in seconds only end a case that has failed. TEST_JOBS cases run side by side (default 1). LANES_REPO is the repo
# whose tools/ are tested (default: this one).
set -u
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
REPO=$(cd "${LANES_REPO:-$here/../..}" && pwd -P) || exit 2
W=$(mktemp -d) || exit 2
trap 'rm -rf "$W"' EXIT
export REPO W PYTHONDONTWRITEBYTECODE=1

no() { echo "    $*"; return 1; }
script() { cat > "$1" && chmod +x "$1"; } # <file>: a program from stdin

# What the Python cases share: the repo's test inputs, PNG files, and a run of a tool.
cat > "$W/common.py" << 'X'
import json, os, shutil, struct, subprocess, sys, zlib
REPO = os.environ['REPO']
def die(why):
    print('    ' + why)
    sys.exit(1)
def tool(name, *args):
    p = subprocess.run([sys.executable, os.path.join(REPO, 'tools', name)] + list(args), stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    return p.returncode, p.stdout.decode(), p.stderr.decode()
def refused(what, out, name, *args):
    """The tool says why in one line that starts with its name, exits 2 and leaves no file."""
    rc, stdout, stderr = tool(name, *args)
    lines = (stdout + stderr).splitlines()
    if rc != 2 or len(lines) != 1 or not lines[0].startswith(name[:-3] + ': '):
        die('%s: exit %d, %r' % (what, rc, lines[-1:]))
    if out and os.path.lexists(out):
        die('%s: left the file %s' % (what, out))
def good(what, name, *args):
    rc, stdout, stderr = tool(name, *args)
    if rc != 0:
        die('%s: exit %d: %s' % (what, rc, (stdout + stderr)[-300:]))
    return stdout
def chunk(kind, body):
    return struct.pack('>I', len(body)) + kind + body + struct.pack('>I', zlib.crc32(kind + body) & 0xffffffff)
def png(path, w, h, rows):
    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
                + chunk(b'IDAT', zlib.compress(b''.join(b'\0' + bytes(r) for r in rows))) + chunk(b'IEND', b''))
def read(path):
    with open(path, 'rb') as f:
        return f.read()
def write(path, data):
    with open(path, 'wb') as f:
        f.write(data)
X

# 3 viewports against a picture with 4: the dividers and the empty quadrant count. 400x300 is large enough.
case_split_reference() {
  python3 - << 'X'
import sys; sys.path.insert(0, '..')
from common import *
import importlib.util
for n in '1234':
    good('make', 'split-reference.py', 'make', '--viewports', n, n + '.png', '400', '300')
for n in '1234':
    for shown in '1234':
        rc, out, _ = tool('split-reference.py', 'check', '--viewports', n, shown + '.png')
        if rc != (0 if n == shown else 1):
            die('check --viewports %s on %s viewports: exit %d, %s' % (n, shown, rc, out.splitlines()[-1:]))
# The counter's box covers a part of the divider at this width, and is never looked at.
spec = importlib.util.spec_from_file_location('b', os.path.join(REPO, 'tools', 'basics3d-reference.py'))
b = importlib.util.module_from_spec(spec)
spec.loader.exec_module(b)
w, h, bpp, rows = b.read_png('4.png')
for y in range(32):
    rows[y][0:224 * bpp] = b'\xff' * (224 * bpp)
png('counter.png', w, h, rows)
good('a picture with a counter', 'split-reference.py', 'check', 'counter.png')
# Grey samples do not count for the 100 that a scene needs: here the players have 98.
refused('make with too few samples', 'few.png', 'split-reference.py', 'make', '--viewports', '3', 'few.png', '320', '240')
X
}

case_triangle_reference() {
  python3 - << 'X'
import sys; sys.path.insert(0, '..')
from common import *
for w, h in (2, 2), (3, 3), (4, 40):
    png('small.png', w, h, [bytes(3 * w)] * h)
    refused('check at %dx%d' % (w, h), None, 'triangle-reference.py', 'check', 'small.png')
refused('make at 2x2', 'made.png', 'triangle-reference.py', 'make', 'made.png', '2', '2')
good('the committed picture', 'triangle-reference.py', 'check', os.path.join(REPO, 'docs/images/triangle-reference.png'))
X
}

case_assetc() {
  python3 - << 'X'
import sys; sys.path.insert(0, '..')
from common import *
mesh = json.loads(read(os.path.join(REPO, 'tests/assets/triangle.gltf')).decode())
def gltf(**asset):
    mesh['asset'] = asset
    write('in.gltf', json.dumps(mesh).encode())
for asset in ({'version': '2.0'}, {'version': '2.0', 'minVersion': '2.0'}):
    gltf(**asset)
    good(str(asset), 'assetc.py', 'mesh', 'in.gltf', 'good.pmsh')
for v in '20.7', '2x', '2.1', '2', 2.0, None:
    gltf(version=v)
    refused('version %r' % (v,), 'out.pmsh', 'assetc.py', 'mesh', 'in.gltf', 'out.pmsh')
gltf(version='2.0', minVersion='2.1')
refused('minVersion 2.1', 'out.pmsh', 'assetc.py', 'mesh', 'in.gltf', 'out.pmsh')
image = read(os.path.join(REPO, 'tests/assets/rgba.png'))
def tex(what, data, ok):
    write('in.png', data)
    if ok:
        good(what, 'assetc.py', 'tex', 'in.png', 'good.ptex')
    else:
        refused(what, 'out.ptex', 'assetc.py', 'tex', 'in.png', 'out.ptex')
head = 8 + 12 + 13  # the signature and IHDR
tex('an unknown ancillary chunk', image[:head] + chunk(b'abCd', b'x') + image[head:], True)
tex('an unknown critical chunk', image[:head] + chunk(b'ABCD', b'x') + image[head:], False)
tex('bytes after IEND', image + b'x', False)
X
}

# Links out of the pack folder, in each of the three places where a file is opened.
case_make_pack() {
  python3 - << 'X'
import sys; sys.path.insert(0, '..')
from common import *
import base64
example = os.path.join(REPO, 'assets/packs/example')
os.makedirs('outside')
def pack(name):
    shutil.copytree(example, name)
    return name
def moved(folder, name, to):
    """Moves a file of the pack and leaves a link to it."""
    os.makedirs(os.path.dirname(to), exist_ok=True)
    os.rename(os.path.join(folder, name), to)
    os.symlink(os.path.abspath(to), os.path.join(folder, name))
good('the pack', 'make-pack.py', pack('plain'), 'plain.kpk')
moved(pack('inside'), 'comet.png', 'inside/art/comet.png')
os.symlink('inside', 'link')  # the pack folder itself may be a link
good('a link inside the folder', 'make-pack.py', 'link', 'inside.kpk')
if read('inside.kpk') != read('plain.kpk'):
    die('a link inside the folder gives another pack')
moved(pack('texture'), 'comet.png', 'outside/comet.png')
refused('a texture outside', 'out.kpk', 'make-pack.py', 'texture', 'out.kpk')
moved(pack('pack'), 'comet.png', 'pack-old/comet.png')
refused('a texture in a folder whose name begins with the pack\'s', 'out.kpk', 'make-pack.py', 'pack', 'out.kpk')
moved(pack('manifest'), 'pack.txt', 'outside/pack.txt')
refused('pack.txt outside', 'out.kpk', 'make-pack.py', 'manifest', 'out.kpk')
folder = pack('buffer')
mesh = json.loads(read(folder + '/winged.gltf').decode())
write(folder + '/m.bin', base64.b64decode(mesh['buffers'][0]['uri'].split(',', 1)[1]))
mesh['buffers'][0]['uri'] = 'm.bin'
write(folder + '/winged.gltf', json.dumps(mesh).encode())
good('a mesh with a buffer file', 'make-pack.py', folder, 'buffer.kpk')
moved(folder, 'm.bin', 'outside/m.bin')
refused('a buffer outside', 'out.kpk', 'make-pack.py', folder, 'out.kpk')
X
}

# With only ppu-gcc on PATH, make still gets the rest of the SDK's environment.
case_build_sample() {
  mkdir -p bin work/PSL1GHT/sample prefix && touch work/PSL1GHT/sample/Makefile || return 1
  printf '#!/bin/sh\nexit 0\n' | script bin/ppu-gcc
  printf '#!/bin/sh\necho %s\n' "$(sed -n 's/^PSL1GHT_COMMIT=//p' "$REPO/tools/build-sample.sh")" | script bin/git
  printf '#!/bin/sh\necho "PSL1GHT=$PSL1GHT PS3DEV=$PS3DEV LD_LIBRARY_PATH=$LD_LIBRARY_PATH"\n' | script bin/make
  env -u PSL1GHT -u PS3DEV -u LD_LIBRARY_PATH PS3DEV_PREFIX="$PWD/prefix" PATH="$PWD/bin:/usr/bin:/bin" \
    bash "$REPO/tools/build-sample.sh" work sample > out 2>&1 || { cat out; no "build-sample.sh failed"; return 1; }
  grep -qxF "PSL1GHT=$PWD/prefix/ps3dev PS3DEV=$PWD/prefix/ps3dev LD_LIBRARY_PATH=$PWD/prefix/cg/usr/lib64" out \
    || { cat out; no "make did not get the SDK's environment"; }
}

# A signal to rpcs3-run.sh also ends the emulator, and the run's folder goes.
case_rpcs3_run() {
  # Its first argument is --headless, its second the program, whose name says what to do.
  script rpcs3 << 'X'
#!/bin/bash
case $2 in
  */ok.self) exit 0 ;;
  */nine.self) exit 9 ;;
  */stubborn.self) trap 'touch "$NOTE.term"' TERM ;;
esac
echo "$XDG_CONFIG_HOME" > "$NOTE.new" && mv "$NOTE.new" "$NOTE"
case $2 in */stubborn.self) while :; do sleep 1; done ;; esac
exec sleep 3000
X
  touch ok.self nine.self sleeps.self stubborn.self
  # The script starts the emulator with env. This one loses the first TERM, as a new process can before it is timeout.
  mkdir slow && script slow/env << 'X'
#!/bin/bash
got=
trap 'got=1' TERM
touch "$NOTE.env"
until test -n "$got"; do sleep 0.05; done
trap - TERM
exec /usr/bin/env "$@"
X
  # This timeout ends on TERM and leaves the emulator, as the real one does in the moment after it has started it.
  mkdir early && script early/timeout << 'X'
#!/usr/bin/env python3
import os, subprocess, sys
os.setpgid(0, 0)
subprocess.Popen(sys.argv[4:]).wait()  # after -k 5 <seconds>
X
  # The same script with a TERM to itself in the line after the one that starts the emulator.
  sed '/"\$dir\/rpcs3\.out" 2>&1 &$/a kill -TERM $$' "$REPO/tools/rpcs3-run.sh" > planted.sh
  python3 - << 'X'
import sys; sys.path.insert(0, '..')
from common import *
import signal, time
here = os.getcwd()
script = os.path.join(REPO, 'tools', 'rpcs3-run.sh')
def left(note):
    """The processes that this run started and that still live: they have its NOTE in their environment."""
    out = []
    for p in filter(str.isdigit, os.listdir('/proc')):
        try:
            if ('NOTE=' + note).encode() in read('/proc/%s/environ' % p).split(b'\0'):
                out.append(int(p))
        except OSError:
            pass
    return out
def defaults():
    # A shell starts a job in the background with INT ignored, and bash cannot trap a signal ignored at its start.
    for s in signal.SIGHUP, signal.SIGINT, signal.SIGTERM:
        signal.signal(s, signal.SIG_DFL)
def run(name, program, sig=None, path=script, seconds='2000', ready='', first='', second=None):
    """Runs the script and sends it sig, if any, when the file <note><ready> is there, and second when the emulator has
    noted the TERM that follows. first: a folder for PATH."""
    note = os.path.join(here, name + '.note')
    with open(name + '.out', 'wb') as out:
        p = subprocess.Popen(['bash', path, program + '.self', seconds], stdout=out, stderr=out, preexec_fn=defaults,
                             env=dict(os.environ, RPCS3=here + '/rpcs3', NOTE=note, PATH=first + os.environ['PATH']))
    try:
        for s, sign in (sig, ready), (second, '.term'):
            while s and not os.path.exists(note + sign):
                if p.poll() is not None:
                    die('%s: the script ended too early, exit %d' % (name, p.returncode))
                time.sleep(0.05)
            if s:
                p.send_signal(s)
        try:
            rc = p.wait(100)
        except subprocess.TimeoutExpired:
            die('%s: the script goes on' % name)
        # KILL ends timeout and the emulator at the same moment, so the second may need a moment more.
        end = time.time() + 30
        while left(note):
            if time.time() > end:
                die('%s: exit %d, and the emulator lives on' % (name, rc))
            time.sleep(0.05)
        if os.path.exists(note):
            folder = os.path.dirname(read(note).decode().strip())
            if os.path.exists(folder):
                die('%s: the run folder is still there' % name)
        lines = read(name + '.out').decode().splitlines()
        return rc, lines[-1] if lines else ''
    finally:
        for q in left(note):
            try:
                os.kill(q, signal.SIGKILL)
            except OSError:
                pass
        p.wait()
def expect(what, got, want):
    if got != want:
        die('%s: %r, not %r' % (what, got, want))
expect('ok', run('ok', 'ok'), (0, 'rpcs3: ok'))
expect('exit 9', run('nine', 'nine'), (9, 'rpcs3: failed (exit 9)'))
expect('a timeout', run('timeout', 'sleeps', seconds='1'), (124, 'rpcs3: timeout'))
expect('TERM', run('term', 'sleeps', signal.SIGTERM), (143, ''))
expect('INT', run('int', 'sleeps', signal.SIGINT), (130, ''))
expect('HUP', run('hup', 'sleeps', signal.SIGHUP), (129, ''))
expect('TERM and then INT, ignored by the emulator', run('stubborn', 'stubborn', signal.SIGTERM, second=signal.SIGINT), (143, ''))
if read('planted.sh') == read(script):
    die('no place for the signal right after the start')
expect('TERM right after the start', run('planted', 'sleeps', path='planted.sh'), (143, ''))
expect('a TERM that is lost', run('lost', 'sleeps', signal.SIGTERM, ready='.env', first=here + '/slow:'), (143, ''))
expect('a TERM that ends timeout alone', run('early', 'sleeps', signal.SIGTERM, first=here + '/early:'), (143, ''))
X
}

# Another setup finishes while this one unpacks: the stand-in for the AppImage puts that install there.
case_rpcs3_setup() {
  local d rc=0
  # The script refuses a prefix in /tmp or in TMPDIR.
  d=$(mktemp -d /var/tmp/small-tools.XXXXXX) || return 1
  (rpcs3_setup "$d") || rc=1
  rm -rf "$d"
  return "$rc"
}
rpcs3_setup() { # <folder>
  local sha rc
  cd "$1" && mkdir bin tmp || return 1
  sha=$(sed -n 's/^SHA256=//p' "$REPO/tools/rpcs3-setup.sh")
  printf '#!/bin/sh\necho "%s  file"\n' "$sha" | script bin/sha256sum
  printf '#!/bin/sh\necho "install ok installed"\n' | script bin/dpkg-query
  script bin/uname << 'X'
#!/bin/sh
case $1 in -s) echo Linux ;; -m) echo x86_64 ;; esac
X
  script bin/curl << 'X'
#!/bin/bash
while test "$#" -gt 1; do test "$1" != -o || out=$2; shift; done
cat > "$out" << 'Y'
#!/bin/bash
mkdir squashfs-root && echo mine > squashfs-root/AppRun && chmod +x squashfs-root/AppRun
if test -n "$OTHER"; then mkdir "$RPCS3_PREFIX/rpcs3" && echo other > "$RPCS3_PREFIX/rpcs3/AppRun" && echo "$OTHER" > "$RPCS3_PREFIX/rpcs3/.stamp"; fi
Y
X
  setup() { # <the other install's stamp> <prefix>
    rc=0
    OTHER=$1 RPCS3_PREFIX=$PWD/$2 TMPDIR=$PWD/tmp PATH=$PWD/bin:$PATH bash "$REPO/tools/rpcs3-setup.sh" > "$2.out" 2>&1 || rc=$?
    test "$(ls -A "$2" 2> /dev/null)" = rpcs3 && test "$(ls -A "$2/rpcs3" | tr '\n' ' ')" = '.stamp AppRun ' \
      || { cat "$2.out"; no "exit $rc; $2 holds: $(cd "$2" && find . | LC_ALL=C sort | tr '\n' ' ')"; return 1; }
  }
  setup '' alone || return 1
  test "$rc" = 0 && test "$(cat alone/rpcs3/AppRun)" = mine || { cat alone.out; no "a setup on its own: exit $rc"; return 1; }
  setup "$sha" beside || return 1
  test "$rc" = 0 && test "$(tail -n 1 beside.out)" = 'rpcs3: already installed' && test "$(cat beside/rpcs3/AppRun)" = other \
    || { cat beside.out; no "beside another setup: exit $rc"; return 1; }
  setup another strange || return 1
  test "$rc" = 1 && test "$(cat strange/rpcs3/AppRun)" = other || { cat strange.out; no "over a strange install: exit $rc"; }
}

# At every point the volume holds a whole toolchain, and nothing old stays in it.
case_devkitpro_volume() {
  mkdir -p bin plant image/devkitA64/bin || return 1
  printf '#!/bin/sh\n' | script image/devkitA64/bin/aarch64-none-elf-gcc
  echo new > image/version
  # Runs the image's command here, on the folders "image" and "volume".
  script bin/docker << 'X'
#!/bin/bash
test "$1" = run || exit 0
c=${*: -1}
c=${c//\/opt\/devkitpro/$HERE/image}
c=${c//\/v\//$HERE/volume/}
PATH=$HERE/plant:$PATH exec sh -c "$c"
X
  volume() { # <file with the version> ...: a volume with these copies, and the record of another image
    rm -rf volume && mkdir volume && echo another > volume/.devkitpro-source
    local v
    for v in "$@"; do cp -R image "volume/$v" && echo "$v" > "volume/$v/version"; done
  }
  plant() { # <program> <pattern of its arguments> <what to do then>
    printf '#!/bin/sh\ncase "$*" in %s) %s ;; esac\nPATH=${PATH#*:} exec %s "$@"\n' "$2" "$3" "$1" | script "plant/$1"
  }
  copy() { # <exit code> <version in place> <all that the volume holds>
    local rc=0 has
    HERE=$PWD PATH=$PWD/bin:$PATH bash "$REPO/tools/devkitpro-volume.sh" > out 2>&1 || rc=$?
    rm -f plant/*
    has="$rc $(cat volume/devkitpro/version 2> /dev/null) $(ls -A volume | tr '\n' ' ')"
    test "$has" = "$1 $2 $3 " || { cat out; no "$what: '$has', not '$1 $2 $3 '"; }
  }
  local what record='.devkitpro-source devkitpro'
  what='a copy over an old one'; volume devkitpro; copy 0 new "$record" || return 1
  what='nothing to do'; copy 0 new "$record" || return 1
  what='an empty volume'; volume; copy 0 new "$record" || return 1
  what='the new copy cannot be moved in'; volume devkitpro; plant mv '*devkitpro.new*' 'exit 1'
  copy 1 devkitpro 'devkitpro devkitpro.new' || return 1
  what='killed between the two moves'; volume devkitpro; plant mv '*devkitpro.new*' 'kill -9 $PPID; exit 1'
  copy 1 '' 'devkitpro.new devkitpro.old' || return 1
  what='then a run whose copy fails'; plant cp '*' 'exit 1'; copy 1 devkitpro devkitpro || return 1
  what='then a good run'; copy 0 new "$record" || return 1
  # Stopped before the record: the whole new copy is found to match, and the old one goes.
  what='no record, and an old copy left'; volume devkitpro.old; cp -R image volume/devkitpro; copy 0 new "$record"
}

run_case() { # <case>: never returns non-zero, which would stop xargs
  mkdir "$W/$1"
  if (cd "$W/$1" && "case_$1") > "$W/$1.log" 2>&1; then echo ok > "$W/$1.ok"; echo "PASS $1"; else echo "FAIL $1"; fi
  return 0
}
export -f no script rpcs3_setup run_case
all=$(declare -F | sed -n 's/^declare -f case_//p')
for c in $all; do export -f "case_$c"; done
cases=${*:-$all}
printf '%s\n' $cases | xargs -P "${TEST_JOBS:-1}" -I{} bash -c 'run_case {}'

passed=0
failed=0
for c in $cases; do
  if test -s "$W/$c.ok"; then passed=$((passed + 1)); continue; fi
  failed=$((failed + 1))
  echo "--- $c"
  cat "$W/$c.log"
done
echo "small tools test: $passed passed, $failed failed"
test "$failed" = 0 && test "$passed" -gt 0
