#!/usr/bin/env bash
# Checks for ticket 012 (Sprites and text). Run from anywhere in the repo, on Linux x86-64 (on the owner's Mac:
# inside the lanes container, see 01-plan.md):
#   PRIVATE_WORDS=<word list> bash .pipeline/012-sprites-and-text/checks.sh
# Prints one FAIL line per problem, then ALL CHECKS PASSED or CHECKS FAILED.
# Needs the PS3 SDK (tools/ps3dev-setup.sh), the cross compilers (tools/cross-setup.sh), RPCS3 (tools/rpcs3-setup.sh)
# and python3. Takes several minutes.
# Check 6 greps a private word list kept outside the repo, because it names what it looks for. Unset or missing is a
# failure, never a pass. It prints file names only, never the matching text.
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
REPO=$PWD
T=.pipeline/012-sprites-and-text
BASE=$(awk '/^base_sha:/ {print $2; exit}' "$T/01-plan.md")
WORDS=${PRIVATE_WORDS:-}
REF=docs/images/sprites-reference.png
PY=tools/sprites-reference.py
L=$(mktemp -d /var/tmp/checks012.XXXXXX)
export TMPDIR="$L/tmp"
fail=0
bad() { echo "FAIL: $*"; fail=1; }
mkdir -p "$TMPDIR"

# 1. New files exist and are not empty; the old app video files are gone; the script compiles
for f in engine/ps3/video.c engine/ps3/video.h engine/src/font8x8.c engine/src/sprite.c \
  engine/include/engine/font8x8.h engine/include/engine/sprite.h apps/sprites/Makefile apps/sprites/source/main.c \
  apps/sprites/source/scene.c apps/sprites/source/scene.h apps/sprites/shaders/sprite.vcg \
  apps/sprites/shaders/sprite.fcg tests/host/sprite_test.c tests/big-endian/sprite_bytes.c \
  tests/ps3-emulator/sprites_frames/Makefile tests/ps3-emulator/sprites_frames.expected "$PY" "$REF" \
  docs/sprites-and-text.md; do
  test -s "$f" || bad "missing or empty: $f"
done
for f in apps/hello/source/video.c apps/hello/source/video.h apps/triangle/source/video.c apps/triangle/source/video.h; do
  test -e "$f" && bad "$f should be gone (moved to engine/ps3)"
done
python3 -c 'import py_compile, sys; py_compile.compile(sys.argv[1], cfile=sys.argv[2], doraise=True)' "$PY" "$L/ref.pyc" \
  2> "$L/pyc.log" || bad "$PY does not compile (log: $L/pyc.log)"
grep -hE '^[[:space:]]*#[[:space:]]*include' engine/src/font8x8.c engine/src/sprite.c engine/include/engine/font8x8.h \
  engine/include/engine/sprite.h | grep -vE '#[[:space:]]*include[[:space:]]*(<(stdint|stddef|string)\.h>|"engine/[a-z0-9_]+\.h")' \
  | grep -q . && bad "portable engine files include headers other than stdint, stddef, string and engine/"
test "$(grep -cE '^  \{(0x[0-9A-Fa-f]{2}, ){7}0x[0-9A-Fa-f]{2}\}, /\* .* \*/$' engine/src/font8x8.c)" = 95 \
  || bad "engine/src/font8x8.c does not have the 95 glyph lines of the planned format"
test "$(grep -o '0x' engine/src/font8x8.c | wc -l | tr -d ' ')" = 760 || bad "engine/src/font8x8.c has 0x outside the glyph lines"

# 2. Reference image and check
python3 "$PY" make "$L/ref1.png" > /dev/null 2>&1 || bad "'$PY make' failed"
python3 "$PY" make "$L/ref2.png" 1280 720 > /dev/null 2>&1 || bad "'$PY make ... 1280 720' failed"
# Decoded pixels (any filter types), not file bytes, which depend on the zlib build.
cat > "$L/png.py" << 'EOF'
import struct, sys, zlib
def read(path):
    d = open(path, 'rb').read()
    assert d[:8] == b'\x89PNG\r\n\x1a\n'
    i, idat = 8, b''
    while i < len(d):
        n = struct.unpack('>I', d[i:i + 4])[0]; t = d[i + 4:i + 8]
        if t == b'IHDR': w, h, bd, ct, _, _, il = struct.unpack('>IIBBBBB', d[i + 8:i + 21])
        if t == b'IDAT': idat += d[i + 8:i + 8 + n]
        i += 12 + n
    assert bd == 8 and ct in (2, 6) and il == 0
    bpp = 3 if ct == 2 else 4
    raw, stride, rows, prev = zlib.decompress(idat), w * bpp, [], bytearray(w * bpp)
    for y in range(h):
        f, line = raw[y * (stride + 1)], bytearray(raw[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for x in range(stride):
            a = line[x - bpp] if x >= bpp else 0; b = prev[x]; c = prev[x - bpp] if x >= bpp else 0
            if f == 1: line[x] = (line[x] + a) & 255
            elif f == 2: line[x] = (line[x] + b) & 255
            elif f == 3: line[x] = (line[x] + (a + b) // 2) & 255
            elif f == 4:
                p = a + b - c; pa, pb, pc = abs(p - a), abs(p - b), abs(p - c)
                line[x] = (line[x] + (a if pa <= pb and pa <= pc else b if pb <= pc else c)) & 255
        rows.append([tuple(line[x * bpp:x * bpp + 3]) for x in range(w)]); prev = line
    return w, h, rows
def write(path, w, h, rows):
    raw = b''.join(b'\x00' + bytes(c for p in r for c in p) for r in rows)
    def chunk(t, d): return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
                           + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))
if __name__ == '__main__':
    cmd = sys.argv[1]
    if cmd == 'sum':
        w, h, rows = read(sys.argv[2]); print(w, h, zlib.crc32(repr(rows).encode()))
    else:
        src, out = sys.argv[2], sys.argv[3]
        w, h, rows = read(src)
        if cmd == 'swap': rows = [[(p[2], p[1], p[0]) for p in r] for r in rows]
        elif cmd == 'blank': rows = [[(16, 32, 64)] * w for _ in range(h)]
        elif cmd == 'poke':   # one pixel: the sample of the title's first glyph pixel (box origin + 2)
            ox, oy = (w - 640) // 2, (h - 400) // 2
            rows[oy + 2][ox + 2] = (255, 0, 255)
        write(out, w, h, rows)
EOF
sum() { python3 "$L/png.py" sum "$1" 2> /dev/null; }
test -n "$(sum "$REF")" && test "$(sum "$L/ref1.png")" = "$(sum "$REF")" || bad "$REF does not hold the pixels '$PY make' writes"
test "$(sum "$L/ref1.png")" = "$(sum "$L/ref2.png")" || bad "'$PY make' does not write the same pixels twice"
python3 "$PY" check "$REF" > "$L/c1.log" 2>&1 || bad "check fails on the committed reference (log: $L/c1.log)"
tail -n 1 "$L/c1.log" | grep -qx 'sprites-reference: 8644 passed, 0 failed' || bad "check on the reference does not end '8644 passed, 0 failed'"
n1=$(tail -n 1 "$L/c1.log" | awk '{print $2}')
for size in '960 1080' '720 480'; do
  set -- $size
  python3 "$PY" make "$L/r$1.png" "$1" "$2" > /dev/null 2>&1 && python3 "$PY" check "$L/r$1.png" > "$L/c$1.log" 2>&1 \
    || bad "check fails on the reference made at $1x$2 (log: $L/c$1.log)"
  test "$(tail -n 1 "$L/c$1.log" | awk '{print $2}')" = "$n1" || bad "the sample count at $1x$2 differs from 1280x720"
done
for m in blank swap poke; do
  python3 "$L/png.py" "$m" "$REF" "$L/$m.png" 2> "$L/mk-$m.log" || { bad "could not make the $m test image"; continue; }
  python3 "$PY" check "$L/$m.png" > "$L/c-$m.log" 2>&1
  rc=$?
  test "$rc" = 1 || bad "check on the $m image exits $rc, not 1 (log: $L/c-$m.log)"
  grep -q '^FAIL ' "$L/c-$m.log" || bad "check on the $m image prints no FAIL line"
done
test "$(grep -c '^FAIL ' "$L/c-blank.log")" -le 20 || bad "check prints more than 20 FAIL lines"
printf 'not a png\n' > "$L/text.png"
python3 "$PY" check "$L/text.png" > "$L/c-text.log" 2>&1
test "$?" = 2 || bad "check on a non-PNG file does not exit 2"
grep -q '^sprites-reference: ' "$L/c-text.log" || bad "check on a non-PNG file does not say why"
python3 - "$L/small.png" << 'EOF2'
import struct, sys, zlib
w, h = 320, 200
raw = b''.join(b'\x00' + bytes([16, 32, 64]) * w for _ in range(h))
def chunk(t, d): return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
open(sys.argv[1], 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
                             + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))
EOF2
python3 "$PY" check "$L/small.png" > "$L/c-small.log" 2>&1
test "$?" = 2 || bad "check on a 320x200 image does not exit 2"
# The script must read the glyphs from engine/src/font8x8.c: change the first line of 'A' in a copy.
mkdir -p "$L/fontcopy/tools" "$L/fontcopy/engine/src"
cp "$PY" "$L/fontcopy/tools/"
python3 -c 'import sys
lines = open(sys.argv[1]).read().split("\n"); out = []; n = 0
for ln in lines:
    if ln.startswith("  {0x"):
        if n == 33: ln = "  {0x" + ("%02x" % (int(ln[5:7], 16) ^ 0xFF)) + ln[7:]
        n += 1
    out.append(ln)
open(sys.argv[2], "w").write("\n".join(out))' engine/src/font8x8.c "$L/fontcopy/engine/src/font8x8.c"
python3 "$L/fontcopy/tools/$(basename "$PY")" make "$L/fontref.png" > /dev/null 2>&1 || bad "the script copy beside a changed font8x8.c failed"
test "$(sum "$L/fontref.png")" != "$(sum "$REF")" || bad "a changed font8x8.c does not change the reference: the script does not read it"

# 3. Lanes
lane() { # <script> <log> <expected last line>
  if bash "tools/$1" > "$L/$2" 2>&1; then
    tail -n 1 "$L/$2" | grep -qx "$3" || bad "tools/$1 does not end '$3' (log: $L/$2)"
  else
    bad "tools/$1 failed (log: $L/$2)"
  fi
}
lane host-lane.sh host.log 'host lane: 2 passed, 0 failed'
lane big-endian-lane.sh be.log 'big-endian lane: 2 passed, 0 failed'
lane ps3-emulator-lane.sh emu.log 'ps3-emulator lane: 4 passed, 0 failed'
for t in hello_frames triangle_frames sprites_frames; do
  grep -qE "^PASS .*$t\$" "$L/emu.log" || bad "the emulator lane did not pass $t"
done
printf 'sprites: start\nsprites: frame 60\nsprites: frame 120\nsprites: frame time recorded over 120 frames\nsprites: frame 180\nsprites: frame 240\nsprites: frame time recorded over 120 frames\nsprites: frame 300\nsprites: done after 300 frames\n' \
  | cmp -s - tests/ps3-emulator/sprites_frames.expected || bad "tests/ps3-emulator/sprites_frames.expected is not the planned output"
git diff --quiet "$BASE" -- tests/ps3-emulator/hello_frames.expected tests/ps3-emulator/triangle_frames.expected \
  || bad "hello or triangle expected files changed"

# 4 and 8. The apps: normal and package builds in a copy, and a normal run of Sprites and Text until the timeout
mkdir -p "$L/copy"
cp -r apps engine "$L/copy/"
find "$L/copy" -name build -type d -prune -exec rm -rf {} +
for app in hello triangle sprites; do
  if ( unset PS3DEV PSL1GHT HELLO_TEST_FRAMES TRIANGLE_TEST_FRAMES SPRITES_TEST_FRAMES SPRITES_TIME_WINDOW; source tools/ps3dev-env.sh \
    && make -C "$L/copy/apps/$app" && make -C "$L/copy/apps/$app" pkg ) > "$L/app-$app.log" 2>&1; then
    for f in "$app.self" "$app.pkg" "$app.gnpdrm.pkg"; do test -s "$L/copy/apps/$app/$f" || bad "the $app build made no $f"; done
  else
    bad "make or make pkg failed in a copy of apps/$app (log: $L/app-$app.log)"
  fi
done
for s in sprite.vpo sprite.fpo; do
  test -s "$L/copy/apps/sprites/build/$s" || bad "the sprites build did not compile $s"
done
if test -s "$L/copy/apps/sprites/sprites.self"; then
  bash tools/rpcs3-run.sh "$L/copy/apps/sprites/sprites.self" 20 > "$L/run.log" 2>&1
  test "$(tail -n 1 "$L/run.log")" = 'rpcs3: timeout' || bad "the normal sprites.self does not run until the timeout (log: $L/run.log)"
  awk '/^--- TTY ---$/ {s=1; next} /^--- end TTY ---$/ {s=0} s' "$L/run.log" > "$L/run.tty"
  grep -qx 'sprites: start' "$L/run.tty" || bad "the normal build does not print 'sprites: start'"
  grep -qx 'sprites: frame 60' "$L/run.tty" || bad "the normal build does not print 'sprites: frame 60'"
  grep -q 'sprites: error' "$L/run.tty" && bad "the normal build prints an error: $(grep 'sprites: error' "$L/run.tty" | head -1)"
fi
src="apps/sprites/source/*.c engine/ps3/video.c"
for p in sysUtilRegisterCallback BTN_START rsxDrawVertexArray GCM_TYPE_TRIANGLES rsxLoadTexture rsxTextureFilter \
  GCM_TEXTURE_NEAREST GCM_TEXTURE_FORMAT_A8R8G8B8 GCM_TEXTURE_FORMAT_LIN rsxInvalidateTextureCache \
  rsxFragmentProgramGetAttrib rsxVertexProgramGetConst rsxSetVertexProgramParameter rsxSetBlendFunc GCM_SRC_ALPHA \
  GCM_VERTEX_ATTRIB_TEX0 font_atlas_fill text_layout sprite_quad __gettime sysGetTimebaseFrequency sprite_vpo sprite_fpo \
  rsxSetViewportClip rsxSetDepthTestEnable; do
  grep -q "$p" $src || bad "the sprites source has no $p"
done
grep -qE 'sysProcessExit\( *0 *\)' apps/sprites/source/*.c || bad "the app does not call sysProcessExit(0)"
for v in 'TITLE[[:space:]]*:=[[:space:]]*Sprites and Text' 'APPID[[:space:]]*:=[[:space:]]*HBKR00012' \
  'CONTENTID[[:space:]]*:=[[:space:]]*UP0001-HBKR00012_00-0000000000000000'; do
  grep -qE "$v" apps/sprites/Makefile || bad "apps/sprites/Makefile lacks '$v'"
done
grep -q 'engine/ps3' apps/hello/Makefile && grep -q 'engine/ps3' apps/triangle/Makefile \
  || bad "apps/hello or apps/triangle does not build engine/ps3"

# 5. Docs and licence row
for h in Build 'What it shows' 'Shared video module' 'Textures and byte order' Font 'Frame time' \
  'Checking a screenshot' Checklist; do
  grep -qx "## $h" docs/sprites-and-text.md 2> /dev/null || bad "docs/sprites-and-text.md has no '## $h'"
done
grep -q 'images/sprites-reference.png' docs/sprites-and-text.md || bad "docs/sprites-and-text.md does not link the reference image"
grep -E '^\|' docs/third-party.md | grep -i psl1ght | grep -q 'apps/sprites' || bad "docs/third-party.md: the PSL1GHT row does not name apps/sprites"
hits=$(grep -rlE 'apps/(hello|triangle)/source/video\.[ch]' docs README.md AGENTS.md 2> /dev/null | tr '\n' ' ')
test -z "$hits" || bad "docs still name the old video files: $hits"

# 6. No personal data or email address (file names only); no build output; the only binaries are the reference PNGs
if test -n "$WORDS" && test -f "$WORDS"; then
  hits=$(grep -rliEf "$WORDS" --exclude-dir=.git . | tr '\n' ' ')
  test -z "$hits" || bad "personal data in: $hits"
else
  bad "PRIVATE_WORDS is unset or not a file"
fi
hits=$(grep -rlE '[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[a-z]{2,}' --exclude-dir=.git . | tr '\n' ' ')
test -z "$hits" || bad "email address in: $hits"
out=""
while IFS= read -r f; do
  test -f "$f" || continue
  case "$f" in
    docs/images/triangle-reference.png | "$REF") continue ;;
    *.o | *.a | *.so | *.elf | *.self | *.pkg | *.vpo | *.fpo | *.gz | *.tgz | *.AppImage | *.PUP | *.pup | *.png | *.PNG | */build/* | build/*)
      out="$out $f"; continue ;;
  esac
  test "$(head -c 4 "$f" | od -An -tx1 | tr -d ' \n')" = 7f454c46 && out="$out $f"
done < <( { git ls-files; git ls-files --others --exclude-standard; } | sort -u)
test -z "$out" || bad "binaries or build output in the repo:$out"
test -z "$(find apps tests engine -name build -type d 2> /dev/null)" || bad "build folders left in the repo"
test -z "$(find apps tests engine \( -name '*.self' -o -name '*.elf' -o -name '*.pkg' -o -name '*.vpo' -o -name '*.fpo' \) 2> /dev/null)" \
  || bad "build outputs left in the repo folder"

# 7. Only files in scope changed since base_sha (this ticket's folder excluded)
allowed='^(tools/big-endian-lane\.sh|engine/ps3/video\.[ch]|engine/src/(font8x8|sprite)\.c|engine/include/engine/(font8x8|sprite)\.h|apps/sprites/(Makefile|source/(main|scene)\.c|source/scene\.h|shaders/sprite\.(vcg|fcg))|apps/(hello|triangle)/(Makefile|source/main\.c|source/video\.[ch])|tests/host/sprite_test\.c|tests/big-endian/sprite_bytes\.c|tests/ps3-emulator/(sprites_frames/Makefile|sprites_frames\.expected)|tools/sprites-reference\.py|docs/images/sprites-reference\.png|docs/(sprites-and-text|hello-ps3|first-triangle|third-party)\.md)$'
if test -n "$BASE" && git rev-parse -q --verify "$BASE^{commit}" > /dev/null; then
  changed=$( { git diff --name-only "$BASE" -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u)
  out=$(printf '%s\n' "$changed" | grep -vE "$allowed" | tr '\n' ' ' | sed 's/ *$//')
  test -z "$out" || bad "files outside scope: $out"
else
  bad "base_sha in $T/01-plan.md is not a commit"
fi

cd "$REPO" || true
if test "$fail" = 0; then echo "ALL CHECKS PASSED"; rm -rf "$L"; else echo "CHECKS FAILED (logs in $L)"; exit 1; fi
