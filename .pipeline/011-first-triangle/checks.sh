#!/usr/bin/env bash
# Checks for ticket 011 (First triangle). Run from anywhere in the repo, on Linux x86-64 (on the owner's Mac: inside
# the lanes container, see 01-plan.md):
#   PRIVATE_WORDS=<word list> bash .pipeline/011-first-triangle/checks.sh
# Prints one FAIL line per problem, then ALL CHECKS PASSED or CHECKS FAILED.
# Needs the PS3 SDK (tools/ps3dev-setup.sh), RPCS3 (tools/rpcs3-setup.sh) and python3. Takes a few minutes.
# Check 6 greps a private word list kept outside the repo, because it names what it looks for. Unset or missing is a
# failure, never a pass. It prints file names only, never the matching text.
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
REPO=$PWD
T=.pipeline/011-first-triangle
BASE=$(awk '/^base_sha:/ {print $2; exit}' "$T/01-plan.md")
WORDS=${PRIVATE_WORDS:-}
REF=docs/images/triangle-reference.png
PY=tools/triangle-reference.py
L=$(mktemp -d /var/tmp/checks011.XXXXXX)
export TMPDIR="$L/tmp"
fail=0
bad() { echo "FAIL: $*"; fail=1; }
mkdir -p "$TMPDIR"

# 1. New files exist and are not empty; the script compiles
for f in apps/triangle/Makefile apps/triangle/source/main.c apps/triangle/source/video.c apps/triangle/source/video.h \
  apps/triangle/shaders/triangle.vcg apps/triangle/shaders/triangle.fcg tests/ps3-emulator/triangle_frames/Makefile \
  tests/ps3-emulator/triangle_frames.expected "$PY" "$REF" docs/first-triangle.md; do
  test -s "$f" || bad "missing or empty: $f"
done
python3 -c 'import py_compile, sys; py_compile.compile(sys.argv[1], cfile=sys.argv[2], doraise=True)' "$PY" "$L/ref.pyc" \
  2> "$L/pyc.log" || bad "$PY does not compile (log: $L/pyc.log)"

# 2. Reference image and check
python3 "$PY" make "$L/ref1.png" > /dev/null 2>&1 || bad "'$PY make' failed"
python3 "$PY" make "$L/ref2.png" 1280 720 > /dev/null 2>&1 || bad "'$PY make ... 1280 720' failed"
# Compare decoded pixels (one IDAT, filter 0 rows, as the plan says), not file bytes, which depend on the zlib build.
pixels() { python3 -c 'import sys, zlib; d = open(sys.argv[1], "rb").read(); i = 8; idat = b""
while i < len(d):
    n = int.from_bytes(d[i:i + 4], "big"); t = d[i + 4:i + 8]
    if t == b"IHDR": sys.stdout.write(d[i + 8:i + 21].hex())
    if t == b"IDAT": idat += d[i + 8:i + 8 + n]
    i += 12 + n
sys.stdout.write(":" + str(zlib.crc32(zlib.decompress(idat))))' "$1" 2> /dev/null; }
test -n "$(pixels "$REF")" && test "$(pixels "$L/ref1.png")" = "$(pixels "$REF")" || bad "$REF does not hold the pixels '$PY make' writes"
test "$(pixels "$L/ref1.png")" = "$(pixels "$L/ref2.png")" || bad "'$PY make' does not write the same pixels twice"
python3 "$PY" check "$REF" > "$L/c1.log" 2>&1 || bad "check fails on the committed reference (log: $L/c1.log)"
tail -n 1 "$L/c1.log" | grep -qx 'triangle-reference: 9 passed, 0 failed' || bad "check on the reference does not end '9 passed, 0 failed'"
python3 "$PY" make "$L/tall.png" 960 1080 > /dev/null 2>&1 && python3 "$PY" check "$L/tall.png" > "$L/c2.log" 2>&1 \
  || bad "check fails on the reference made at 960x1080 (log: $L/c2.log)"
# Independent test images: an own PNG writer (RGB, filter 0) and an own copy of the plan's geometry and colours.
python3 - "$L" << 'EOF'
import struct, sys, zlib
out = sys.argv[1]
def png(path, w, h, px):
    raw = b''.join(b'\x00' + bytes(c for x in range(w) for c in px(x, y)) for y in range(h))
    def chunk(t, d): return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
                           + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))
W, H, BG = 320, 180, (0x10, 0x20, 0x40)
V = [((0.0, 0.6), (255, 0, 0)), ((-0.6, -0.6), (0, 255, 0)), ((0.6, -0.6), (0, 0, 255))]
P = [(((x + 1) / 2 * W), ((1 - y) / 2 * H)) for (x, y), _ in V]
def tri(swap):
    def f(px, py):
        x, y = px + 0.5, py + 0.5
        (x0, y0), (x1, y1), (x2, y2) = P
        d = (y1 - y2) * (x0 - x2) + (x2 - x1) * (y0 - y2)
        a = ((y1 - y2) * (x - x2) + (x2 - x1) * (y - y2)) / d
        b = ((y2 - y0) * (x - x2) + (x0 - x2) * (y - y2)) / d
        c = 1 - a - b
        if min(a, b, c) < 0: return BG
        col = [round(a * V[0][1][i] + b * V[1][1][i] + c * V[2][1][i]) for i in range(3)]
        return (col[2], col[1], col[0]) if swap else tuple(col)
    return f
png(out + '/good.png', W, H, tri(False))
png(out + '/swapped.png', W, H, tri(True))
png(out + '/blank.png', W, H, lambda x, y: BG)
EOF
python3 "$PY" check "$L/good.png" > "$L/c3.log" 2>&1 || bad "check fails on an independent 320x180 rendering (log: $L/c3.log)"
for img in blank swapped; do
  python3 "$PY" check "$L/$img.png" > "$L/c-$img.log" 2>&1
  rc=$?
  test "$rc" = 1 || bad "check on the $img image exits $rc, not 1 (log: $L/c-$img.log)"
  grep -q '^FAIL ' "$L/c-$img.log" || bad "check on the $img image prints no FAIL line"
done
printf 'not a png\n' > "$L/text.png"
python3 "$PY" check "$L/text.png" > "$L/c-text.log" 2>&1
test "$?" = 2 || bad "check on a non-PNG file does not exit 2"
grep -q '^triangle-reference: ' "$L/c-text.log" || bad "check on a non-PNG file does not say why"

# 3. Lanes
if bash tools/host-lane.sh > "$L/host.log" 2>&1; then
  tail -n 1 "$L/host.log" | grep -qx 'host lane: 1 passed, 0 failed' || bad "the host lane does not end '1 passed, 0 failed'"
else
  bad "the host lane failed (log: $L/host.log)"
fi
if bash tools/ps3-emulator-lane.sh > "$L/emu.log" 2>&1; then
  tail -n 1 "$L/emu.log" | grep -qx 'ps3-emulator lane: 3 passed, 0 failed' || bad "the emulator lane does not end '3 passed, 0 failed'"
else
  bad "the emulator lane failed (log: $L/emu.log)"
fi
grep -qE '^PASS .*triangle_frames$' "$L/emu.log" || bad "the emulator lane did not pass triangle_frames"
printf 'triangle: start\ntriangle: frame 60\ntriangle: frame 120\ntriangle: frame 180\ntriangle: frame 240\ntriangle: frame 300\ntriangle: done after 300 frames\n' \
  | cmp -s - tests/ps3-emulator/triangle_frames.expected || bad "tests/ps3-emulator/triangle_frames.expected is not the planned output"

# 4. The app: normal build with shaders, package, and a run that keeps going until the timeout
mkdir -p "$L/copy"
cp -r apps engine "$L/copy/"
rm -rf "$L/copy/apps/triangle/build"
if ( unset PS3DEV PSL1GHT TRIANGLE_TEST_FRAMES; source tools/ps3dev-env.sh && make -C "$L/copy/apps/triangle" \
  && make -C "$L/copy/apps/triangle" pkg ) > "$L/app.log" 2>&1; then
  for f in triangle.self triangle.pkg triangle.gnpdrm.pkg; do test -s "$L/copy/apps/triangle/$f" || bad "the app build made no $f"; done
  for s in triangle.vpo triangle.fpo; do
    test -s "$L/copy/apps/triangle/build/$s" || bad "the build did not compile $s"
    grep -q "$s" "$L/app.log" || bad "the build log does not show $s"
  done
  bash tools/rpcs3-run.sh "$L/copy/apps/triangle/triangle.self" 20 > "$L/run.log" 2>&1
  test "$(tail -n 1 "$L/run.log")" = 'rpcs3: timeout' || bad "the normal triangle.self does not run until the timeout (log: $L/run.log)"
  awk '/^--- TTY ---$/ {s=1; next} /^--- end TTY ---$/ {s=0} s' "$L/run.log" > "$L/run.tty"
  grep -qx 'triangle: start' "$L/run.tty" || bad "the normal build does not print 'triangle: start'"
  grep -qx 'triangle: frame 60' "$L/run.tty" || bad "the normal build does not print 'triangle: frame 60'"
  grep -q 'triangle: error' "$L/run.tty" && bad "the normal build prints an error: $(grep 'triangle: error' "$L/run.tty" | head -1)"
else
  bad "make or make pkg failed in a copy of apps/triangle (log: $L/app.log)"
fi
src=apps/triangle/source
for p in sysUtilRegisterCallback BTN_START rsxDrawVertexArray GCM_VERTEX_DATA_TYPE_F32 GCM_TYPE_TRIANGLES \
  rsxSetViewportClip rsxSetDepthTestEnable rsxLoadVertexProgram rsxLoadFragmentProgramLocation triangle_vpo triangle_fpo; do
  grep -q "$p" $src/*.c || bad "the app source has no $p"
done
grep -qE 'sysProcessExit\( *0 *\)' $src/*.c || bad "the app does not call sysProcessExit(0)"
for v in 'TITLE[[:space:]]*:=[[:space:]]*First Triangle' 'APPID[[:space:]]*:=[[:space:]]*HBKR00011' \
  'CONTENTID[[:space:]]*:=[[:space:]]*UP0001-HBKR00011_00-0000000000000000'; do
  grep -qE "$v" apps/triangle/Makefile || bad "apps/triangle/Makefile lacks '$v'"
done

# 5. Docs and licence row
for h in Build 'What it shows' 'Shaders and byte order' 'Checking a screenshot' Checklist; do
  grep -qx "## $h" docs/first-triangle.md 2> /dev/null || bad "docs/first-triangle.md has no '## $h'"
done
grep -q 'images/triangle-reference.png' docs/first-triangle.md || bad "docs/first-triangle.md does not link the reference image"
grep -E '^\|' docs/third-party.md | grep -i psl1ght | grep -q 'apps/triangle' || bad "docs/third-party.md: the PSL1GHT row does not name apps/triangle"

# 6. No personal data or email address (file names only); no build output; the only binary is the reference PNG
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
    "$REF") continue ;;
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
allowed='^(apps/triangle/(Makefile|source/(main|video)\.c|source/video\.h|shaders/triangle\.(vcg|fcg))|tests/ps3-emulator/(triangle_frames/Makefile|triangle_frames\.expected)|tools/triangle-reference\.py|docs/images/triangle-reference\.png|docs/(first-triangle|third-party)\.md)$'
if test -n "$BASE" && git rev-parse -q --verify "$BASE^{commit}" > /dev/null; then
  changed=$( { git diff --name-only "$BASE" -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u)
  out=$(printf '%s\n' "$changed" | grep -vE "$allowed" | tr '\n' ' ' | sed 's/ *$//')
  test -z "$out" || bad "files outside scope: $out"
else
  bad "base_sha in $T/01-plan.md is not a commit"
fi

cd "$REPO" || true
if test "$fail" = 0; then echo "ALL CHECKS PASSED"; rm -rf "$L"; else echo "CHECKS FAILED (logs in $L)"; exit 1; fi
