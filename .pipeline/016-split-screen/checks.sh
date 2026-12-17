#!/usr/bin/env bash
# Checks for ticket 016 (Split-screen). Run from anywhere in the repo, on Linux x86-64 (on the owner's Mac:
# inside the lanes container, see 01-plan.md):
#   PRIVATE_WORDS=<word list> bash .pipeline/016-split-screen/checks.sh
# Prints one FAIL line per problem, then ALL CHECKS PASSED or CHECKS FAILED.
# Needs the PS3 SDK (tools/ps3dev-setup.sh), RPCS3 (tools/rpcs3-setup.sh)
# and python3. Takes several minutes.
# Check 6 greps a private word list kept outside the repo, because it names what it looks for. Unset or missing is a
# failure, never a pass. It prints file names only, never the matching text.
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
REPO=$PWD
T=.pipeline/016-split-screen
BASE=$(awk '/^base_sha:/ {print $2; exit}' "$T/01-plan.md")
WORDS=${PRIVATE_WORDS:-}
REF=docs/images/split-reference.png
PY=tools/split-reference.py
L=$(mktemp -d /var/tmp/checks016.XXXXXX)
export TMPDIR="$L/tmp"
fail=0
bad() { echo "FAIL: $*"; fail=1; }
mkdir -p "$TMPDIR"

# 1. New files exist and are not empty; Python compiles
A=apps/split
for f in engine/src/viewport.c engine/include/engine/viewport.h tests/host/viewport_test.c $A/Makefile \
  $A/source/main.c $A/source/scene.c $A/source/scene.h $A/source/models.h $A/models/regenerate.sh \
  tests/ps3-emulator/split_frames/Makefile tests/ps3-emulator/split_frames.expected "$PY" "$REF" docs/split.md; do
  test -s "$f" || bad "missing or empty: $f"
done
ls $A/shaders/*.vcg > /dev/null 2>&1 && ls $A/shaders/*.fcg > /dev/null 2>&1 || bad "$A/shaders has no .vcg and .fcg shaders"
python3 -c 'import py_compile, sys; py_compile.compile(sys.argv[1], cfile=sys.argv[2], doraise=True)' "$PY" "$L/c.pyc" \
  2> "$L/pyc.log" || bad "$PY does not compile (log: $L/pyc.log)"
grep -hE '^[[:space:]]*#[[:space:]]*include' engine/src/viewport.c engine/include/engine/viewport.h \
  | grep -vE '#[[:space:]]*include[[:space:]]*(<(stdint|stddef|string|math)\.h>|"engine/[a-z0-9_]+\.h")' \
  | grep -q . && bad "viewport includes headers other than stdint, stddef, string, math and engine/"
grep -q 'importlib' "$PY" && grep -q 'basics3d-reference' "$PY" || bad "$PY does not import tools/basics3d-reference.py's renderer"

# 2. Models regenerate; reference image and check
cp $A/source/models.h "$L/models.h.orig"
PYTHONDONTWRITEBYTECODE=1 bash $A/models/regenerate.sh > "$L/regen.log" 2>&1 || bad "$A/models/regenerate.sh failed (log: $L/regen.log)"
cmp -s "$L/models.h.orig" $A/source/models.h || { bad "$A/source/models.h does not regenerate to the same bytes"; cp "$L/models.h.orig" $A/source/models.h; }
cmp -s $A/source/models.h apps/basics3d/source/models.h || bad "$A/source/models.h differs from 3D Basics' models.h"
git status --porcelain --untracked-files=all -- apps | grep -q '^??.*\.pmsh' && bad "regenerate.sh leaves .pmsh files in the repo"
python3 "$PY" make "$L/ref1.png" > /dev/null 2>&1 || bad "'$PY make' failed"
python3 "$PY" make "$L/ref2.png" 1280 720 > /dev/null 2>&1 || bad "'$PY make ... 1280 720' failed"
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
        write(out, w, h, rows)
EOF
sum() { python3 "$L/png.py" sum "$1" 2> /dev/null; }
test -n "$(sum "$REF")" && test "$(sum "$L/ref1.png")" = "$(sum "$REF")" || bad "$REF does not hold the pixels '$PY make' writes"
test "$(sum "$L/ref1.png")" = "$(sum "$L/ref2.png")" || bad "'$PY make' does not write the same pixels twice"
test "$(sum "$REF" | awk '{print $1, $2}')" = '1280 720' || bad "$REF is not 1280x720"
python3 "$PY" check "$REF" > "$L/c1.log" 2>&1 || bad "check fails on the committed reference (log: $L/c1.log)"
tail -n 1 "$L/c1.log" | grep -qE '^split-reference: [0-9]+ passed, 0 failed$' || bad "check on the reference does not end 'N passed, 0 failed'"
n1=$(tail -n 1 "$L/c1.log" | awk '{print $2}')
test "${n1:-0}" -ge 100 2> /dev/null || bad "check on the reference has fewer than 100 samples"
python3 "$PY" make "$L/r960.png" 960 1080 > /dev/null 2>&1 && python3 "$PY" check "$L/r960.png" > "$L/c960.log" 2>&1 \
  || bad "check fails on the reference made at 960x1080 (log: $L/c960.log)"
test "$(tail -n 1 "$L/c960.log" | awk '{print $2}')" -ge 100 2> /dev/null || bad "check at 960x1080 has fewer than 100 samples"
python3 "$PY" make "$L/r2.png" 1280 720 --viewports 2 > /dev/null 2>&1 && python3 "$PY" check "$L/r2.png" --viewports 2 > "$L/c2.log" 2>&1 \
  || bad "check fails on the 2-viewport reference (log: $L/c2.log)"
test "$(tail -n 1 "$L/c2.log" | awk '{print $2}')" -ge 100 2> /dev/null || bad "check with 2 viewports has fewer than 100 samples"
python3 "$PY" check "$L/r2.png" > "$L/c2as4.log" 2>&1; test "$?" = 1 || bad "check of the 2-viewport image as 4 viewports does not fail"
python3 "$PY" make --swap-cameras "$L/swapcam.png" > "$L/mk-swapcam.log" 2>&1 || bad "'$PY make --swap-cameras' failed (log: $L/mk-swapcam.log)"
python3 "$PY" make --no-scissor "$L/noscissor.png" > "$L/mk-noscissor.log" 2>&1 || bad "'$PY make --no-scissor' failed (log: $L/mk-noscissor.log)"
for m in blank swap; do
  python3 "$L/png.py" "$m" "$REF" "$L/$m.png" 2> "$L/mk-$m.log" || bad "could not make the $m test image"
done
for m in blank swap swapcam noscissor; do
  test -s "$L/$m.png" || continue
  python3 "$PY" check "$L/$m.png" > "$L/c-$m.log" 2>&1
  rc=$?
  test "$rc" = 1 || bad "check on the $m image exits $rc, not 1 (log: $L/c-$m.log)"
  grep -q '^FAIL ' "$L/c-$m.log" || bad "check on the $m image prints no FAIL line"
done
for m in swapcam noscissor; do
  test "$(tail -n 1 "$L/c-$m.log" 2> /dev/null | awk '{print $4}')" -ge 20 2> /dev/null \
    || bad "the $m image fails fewer than 20 samples"
done
test "$(grep -c '^FAIL ' "$L/c-blank.log" 2> /dev/null)" -le 20 2> /dev/null || bad "check prints more than 20 FAIL lines"
printf 'not a png\n' > "$L/text.png"
python3 "$PY" check "$L/text.png" > "$L/c-text.log" 2>&1
test "$?" = 2 || bad "check on a non-PNG file does not exit 2"
grep -q '^split-reference: ' "$L/c-text.log" || bad "check on a non-PNG file does not say why"

# 3. Lanes
lane() { # <script> <log> <expected last line>
  if bash "tools/$1" > "$L/$2" 2>&1; then
    tail -n 1 "$L/$2" | grep -qx "$3" || bad "tools/$1 does not end '$3' (log: $L/$2)"
  else
    bad "tools/$1 failed (log: $L/$2)"
  fi
}
lane host-lane.sh host.log 'host lane: 22 passed, 0 failed'
grep -qE '^PASS .*viewport_test' "$L/host.log" || bad "the host lane did not pass viewport_test"
lane big-endian-lane.sh be.log 'big-endian lane: 20 passed, 0 failed'
lane ps3-emulator-lane.sh emu.log 'ps3-emulator lane: 6 passed, 0 failed'
for t in hello_frames triangle_frames sprites_frames basics3d_frames split_frames; do
  grep -qE "^PASS .*$t\$" "$L/emu.log" || bad "the emulator lane did not pass $t"
done
printf 'split: start\nsplit: viewports 4\nsplit: frame 60\nsplit: frame 120\nsplit: frame 180\nsplit: frame 240\nsplit: frame 300\nsplit: done after 300 frames\n' \
  | cmp -s - tests/ps3-emulator/split_frames.expected || bad "tests/ps3-emulator/split_frames.expected is not the planned output"
grep -qE 'SPLIT_TEST_FRAMES[[:space:]]*:=[[:space:]]*300' tests/ps3-emulator/split_frames/Makefile \
  || bad "split_frames/Makefile does not set SPLIT_TEST_FRAMES := 300"
grep -qE 'SPLIT_TEST_VIEWPORTS[[:space:]]*:=[[:space:]]*4' tests/ps3-emulator/split_frames/Makefile \
  || bad "split_frames/Makefile does not set SPLIT_TEST_VIEWPORTS := 4"

# 4. The apps: normal and package builds in a copy, and a normal run of Split-Screen until the timeout
mkdir -p "$L/copy"
cp -r apps engine tools "$L/copy/"
find "$L/copy" -name build -type d -prune -exec rm -rf {} +
for app in hello triangle sprites basics3d split; do
  if ( unset PS3DEV PSL1GHT HELLO_TEST_FRAMES TRIANGLE_TEST_FRAMES SPRITES_TEST_FRAMES SPRITES_TIME_WINDOW BASICS3D_TEST_FRAMES SPLIT_TEST_FRAMES SPLIT_TEST_VIEWPORTS; \
    source tools/ps3dev-env.sh && make -C "$L/copy/apps/$app" && make -C "$L/copy/apps/$app" pkg ) > "$L/app-$app.log" 2>&1; then
    for f in "$app.self" "$app.pkg" "$app.gnpdrm.pkg"; do test -s "$L/copy/apps/$app/$f" || bad "the $app build made no $f"; done
  else
    bad "make or make pkg failed in a copy of apps/$app (log: $L/app-$app.log)"
  fi
done
ls "$L/copy/apps/split/build/"*.vpo > /dev/null 2>&1 && ls "$L/copy/apps/split/build/"*.fpo > /dev/null 2>&1 \
  || bad "the split build did not compile its shaders"
if test -s "$L/copy/apps/split/split.self"; then
  bash tools/rpcs3-run.sh "$L/copy/apps/split/split.self" 20 > "$L/run.log" 2>&1
  test "$(tail -n 1 "$L/run.log")" = 'rpcs3: timeout' || bad "the normal split.self does not run until the timeout (log: $L/run.log)"
  awk '/^--- TTY ---$/ {s=1; next} /^--- end TTY ---$/ {s=0} s' "$L/run.log" > "$L/run.tty"
  for l in 'split: start' 'split: viewports 4' 'split: frame 60'; do
    grep -qx "$l" "$L/run.tty" || bad "the normal build does not print '$l'"
  done
  grep -q 'split: error' "$L/run.tty" && bad "the normal build prints an error: $(grep 'split: error' "$L/run.tty" | head -1)"
fi
src="apps/split/source/*.c engine/ps3/video.c engine/src/viewport.c"
for p in sysUtilRegisterCallback BTN_START BTN_LEFT BTN_RIGHT viewport_layout video_set_viewport video_reset_viewport \
  rsxDrawIndexArray text_layout __gettime mat4_perspective mat4_look_at; do
  grep -q "$p" $src || bad "the split source has no $p"
done
for p in video_set_viewport video_reset_viewport; do grep -q "$p" engine/ps3/video.h || bad "engine/ps3/video.h does not declare $p"; done
awk '/^[a-z].*video_set_viewport *\(/ {f=1} f {print} f && /^}/ {exit}' engine/ps3/video.c > "$L/setvp.c"
test -s "$L/setvp.c" || bad "engine/ps3/video.c does not define video_set_viewport"
grep -q 'rsxSetViewport *(' "$L/setvp.c" && grep -q 'rsxSetScissor *(' "$L/setvp.c" || bad "video_set_viewport does not call rsxSetViewport and rsxSetScissor"
grep -q 'rsxSetViewportClip' "$L/setvp.c" && bad "video_set_viewport calls rsxSetViewportClip (decision 2: it ignores x and y)"
grep -qE 'sysProcessExit\( *0 *\)' apps/split/source/*.c || bad "the app does not call sysProcessExit(0)"
for v in 'TITLE[[:space:]]*:=[[:space:]]*Split-Screen' 'APPID[[:space:]]*:=[[:space:]]*HBKR00016' \
  'CONTENTID[[:space:]]*:=[[:space:]]*UP0001-HBKR00016_00-0000000000000000'; do
  grep -qE "$v" apps/split/Makefile || bad "apps/split/Makefile lacks '$v'"
done
for f in apps/hello apps/triangle apps/sprites apps/basics3d; do
  git diff --quiet "$BASE" -- "$f" || bad "$f changed"
done

# 5. Docs and licence row
for h in Build 'What it shows' Layout Cameras Counter Controls 'Checking a screenshot' Checklist; do
  grep -qx "## $h" docs/split.md 2> /dev/null || bad "docs/split.md has no '## $h'"
done
grep -q 'images/split-reference.png' docs/split.md || bad "docs/split.md does not link the reference image"
grep -E '^\|' docs/third-party.md | grep -i psl1ght | grep -q '016' || bad "docs/third-party.md: the PSL1GHT row does not name 016"

# 6. No personal data or email address (file names only); no build output; the only binaries are the reference PNGs and 014's test inputs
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
    docs/images/triangle-reference.png | docs/images/sprites-reference.png | docs/images/basics3d-reference.png | "$REF") continue ;;
    tests/assets/*.png | tests/assets/*.glb) continue ;;
    *.o | *.a | *.so | *.elf | *.self | *.pkg | *.vpo | *.fpo | *.gz | *.tgz | *.AppImage | *.PUP | *.pup | *.png | *.PNG | */build/* | build/*)
      out="$out $f"; continue ;;
  esac
  test "$(head -c 4 "$f" | od -An -tx1 | tr -d ' \n')" = 7f454c46 && out="$out $f"
done < <( { git ls-files; git ls-files --others --exclude-standard; } | sort -u)
test -z "$out" || bad "binaries or build output in the repo:$out"
test -z "$(find apps tests engine -name build -type d 2> /dev/null)" || bad "build folders left in the repo"
test -z "$(find . -name __pycache__ -not -path './.git/*' 2> /dev/null)" || bad "__pycache__ left in the repo"
test -z "$(find apps tests engine \( -name '*.self' -o -name '*.elf' -o -name '*.pkg' -o -name '*.vpo' -o -name '*.fpo' \) 2> /dev/null)" \
  || bad "build outputs left in the repo folder"

# 7. Only files in scope changed since base_sha (this ticket's folder excluded)
allowed='^(engine/src/viewport\.c|engine/include/engine/viewport\.h|tests/host/viewport_test\.c|engine/ps3/video\.[ch]|apps/split/(Makefile|source/(main|scene)\.c|source/(scene|models)\.h|shaders/[a-z0-9_]+\.(vcg|fcg)|models/regenerate\.sh)|tests/ps3-emulator/(split_frames/Makefile|split_frames\.expected)|tools/split-reference\.py|docs/images/split-reference\.png|docs/(split|third-party)\.md)$'
if test -n "$BASE" && git rev-parse -q --verify "$BASE^{commit}" > /dev/null; then
  changed=$( { git diff --name-only "$BASE" -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u)
  out=$(printf '%s\n' "$changed" | grep -vE "$allowed" | tr '\n' ' ' | sed 's/ *$//')
  test -z "$out" || bad "files outside scope: $out"
else
  bad "base_sha in $T/01-plan.md is not a commit"
fi

cd "$REPO" || true
if test "$fail" = 0; then echo "ALL CHECKS PASSED"; rm -rf "$L"; else echo "CHECKS FAILED (logs in $L)"; exit 1; fi
