#!/usr/bin/env bash
# Checks for ticket 014 (Asset converter). Run from anywhere in the repo, on Linux x86-64 (on the owner's Mac: inside
# the lanes container, see 01-plan.md):
#   PRIVATE_WORDS=<word list> bash .pipeline/014-asset-converter/checks.sh
# Prints one FAIL line per problem, then ALL CHECKS PASSED or CHECKS FAILED.
# Check 5 greps a private word list kept outside the repo; unset or missing is a failure. It prints file names only.
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
T=.pipeline/014-asset-converter
BASE=$(awk '/^base_sha:/ {print $2; exit}' "$T/01-plan.md")
WORDS=${PRIVATE_WORDS:-}
PY=tools/assetc.py
A=tests/assets
L=$(mktemp -d /var/tmp/checks014.XXXXXX)
fail=0
bad() { echo "FAIL: $*"; fail=1; }

# 1. Files, Python compiles, engine includes
for f in "$PY" engine/src/asset.c engine/include/engine/asset.h $A/make-inputs.py $A/regenerate.sh $A/rgba.png \
  $A/palette.png $A/grey-alpha.png $A/filters.png $A/triangle.gltf $A/quad.glb $A/generated/assets.h \
  tests/host/asset_test.c tests/big-endian/asset_roundtrip.c docs/asset-converter.md; do
  test -s "$f" || bad "missing or empty: $f"
done
for f in "$PY" $A/make-inputs.py; do
  python3 -c 'import py_compile, sys; py_compile.compile(sys.argv[1], cfile=sys.argv[2], doraise=True)' "$f" "$L/x.pyc" \
    2> /dev/null || bad "$f does not compile"
done
grep -hE '^[[:space:]]*#[[:space:]]*include' engine/src/asset.c engine/include/engine/asset.h \
  | grep -vE '#[[:space:]]*include[[:space:]]*(<(stdint|stddef|string)\.h>|"engine/[a-z0-9_]+\.h")' | grep -q . \
  && bad "asset.c or asset.h includes headers other than stdint, stddef, string and engine/"

# 2. Tool: regeneration, independent bytes, errors
mkdir -p "$L/in"
cp $A/make-inputs.py "$L/in/"
( cd "$L/in" && python3 make-inputs.py > /dev/null 2>&1 ) || bad "make-inputs.py failed in a copy"
for f in rgba.png palette.png grey-alpha.png filters.png triangle.gltf quad.glb; do
  cmp -s "$A/$f" "$L/in/$f" || bad "make-inputs.py does not give the committed $f"
done
cp $A/generated/assets.h "$L/assets.h.orig"
bash $A/regenerate.sh > "$L/regen.log" 2>&1 || bad "regenerate.sh failed (log: $L/regen.log)"
cmp -s "$L/assets.h.orig" $A/generated/assets.h || { bad "regenerate.sh does not give the committed assets.h"; cp "$L/assets.h.orig" $A/generated/assets.h; }
python3 "$PY" tex $A/rgba.png "$L/rgba.ptex" && python3 "$PY" mesh $A/triangle.gltf "$L/triangle.pmsh" \
  || bad "converting rgba.png or triangle.gltf failed"
python3 - "$L" << 'EOF' || bad "converted files differ from the bytes the plan gives (see above)"
import struct, sys
L = sys.argv[1]
px = [(255,0,0,255),(0,255,0,255),(0,0,255,255),(255,255,255,255),(0,0,0,0),(255,128,0,128),(1,2,3,4),(250,251,252,253)]
tex = b'PTEX' + struct.pack('>HHHHIII', 1, 1, 4, 2, 16, 32, 32) + bytes(8) + b''.join(bytes((a, r, g, b)) for r, g, b, a in px)
vs = [((0,1,0),(0,0,1),(0.5,0)), ((-1,-1,0),(0,0,1),(0,1)), ((1,-1,0),(0,0,1),(1,1))]
vb = b''.join(struct.pack('>8f', *p, *n, *t) for p, n, t in vs)
ib = struct.pack('>3H', 0, 1, 2) + bytes(2)
msh = b'PMSH' + struct.pack('>HHIIII', 1, 1, 3, 3, 32, 32 + 96) + bytes(8) + vb + ib
ok = True
for name, want in (('rgba.ptex', tex), ('triangle.pmsh', msh)):
    got = open(L + '/' + name, 'rb').read()
    if got != want: print('  ' + name + ': got ' + got.hex() + '\n  want ' + want.hex()); ok = False
sys.exit(0 if ok else 1)
EOF
python3 - "$L" << 'EOF'
import base64, json, struct, sys, zlib
L = sys.argv[1]
def chunk(t, d): return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
def png(path, w, h, depth, ctype, raw, interlace=0, badcrc=False):
    ihdr = chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, depth, ctype, 0, 0, interlace))
    idat = chunk(b'IDAT', zlib.compress(raw))
    if badcrc: idat = idat[:-1] + bytes([idat[-1] ^ 1])
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n' + ihdr + idat + chunk(b'IEND', b''))
png(L + '/e16.png', 1, 1, 16, 2, b'\x00' + bytes(6))
png(L + '/einterlace.png', 1, 1, 8, 2, b'\x00' + bytes(3), interlace=1)
png(L + '/ecrc.png', 1, 1, 8, 2, b'\x00' + bytes(3), badcrc=True)
png(L + '/ewide.png', 4097, 1, 8, 0, b'\x00' + bytes(4097))
def gltf(path, mode=4, normal=True, idx=(0, 1, 2), uri=None):
    pos = struct.pack('<9f', 0, 1, 0, -1, -1, 0, 1, -1, 0); nrm = struct.pack('<9f', *(0, 0, 1) * 3)
    ind = struct.pack('<3H', *idx) + bytes(2)
    data = pos + nrm + ind
    attrs = {'POSITION': 0}
    if normal: attrs['NORMAL'] = 1
    g = {'asset': {'version': '2.0'},
         'buffers': [{'byteLength': len(data), 'uri': uri or 'data:application/octet-stream;base64,' + base64.b64encode(data).decode()}],
         'bufferViews': [{'buffer': 0, 'byteOffset': 0, 'byteLength': 36}, {'buffer': 0, 'byteOffset': 36, 'byteLength': 36},
                         {'buffer': 0, 'byteOffset': 72, 'byteLength': 6}],
         'accessors': [{'bufferView': 0, 'componentType': 5126, 'count': 3, 'type': 'VEC3', 'min': [-1, -1, 0], 'max': [1, 1, 0]},
                       {'bufferView': 1, 'componentType': 5126, 'count': 3, 'type': 'VEC3'},
                       {'bufferView': 2, 'componentType': 5123, 'count': 3, 'type': 'SCALAR'}],
         'meshes': [{'primitives': [{'attributes': attrs, 'indices': 2, 'mode': mode}]}]}
    open(path, 'w').write(json.dumps(g))
gltf(L + '/elines.gltf', mode=1)
gltf(L + '/enonormal.gltf', normal=False)
gltf(L + '/eindex.gltf', idx=(0, 1, 3))
gltf(L + '/ehttp.gltf', uri='http://example.invalid/buffer.bin')
open(L + '/eneither.txt', 'w').write('neither\n')
EOF
for e in e16.png einterlace.png ecrc.png ewide.png; do
  python3 "$PY" tex "$L/$e" "$L/out.ptex" > "$L/err.log" 2>&1
  rc=$?; test "$rc" = 2 && grep -q '^assetc: ' "$L/err.log" || bad "tex on $e: exit $rc, not 2 with 'assetc: '"
done
for e in elines.gltf enonormal.gltf eindex.gltf ehttp.gltf eneither.txt; do
  python3 "$PY" mesh "$L/$e" "$L/out.pmsh" > "$L/err.log" 2>&1
  rc=$?; test "$rc" = 2 && grep -q '^assetc: ' "$L/err.log" || bad "mesh on $e: exit $rc, not 2 with 'assetc: '"
done
python3 "$PY" tex "$L/eneither.txt" "$L/out.ptex" > "$L/err.log" 2>&1
test "$?" = 2 || bad "tex on a text file does not exit 2"

# 3. Lanes
lane() {
  if bash "tools/$1" > "$L/$2" 2>&1; then
    tail -n 1 "$L/$2" | grep -qx "$3" || bad "tools/$1 does not end '$3' (log: $L/$2)"
  else
    bad "tools/$1 failed (log: $L/$2)"
  fi
}
lane host-lane.sh host.log 'host lane: 3 passed, 0 failed'
lane big-endian-lane.sh be.log 'big-endian lane: 3 passed, 0 failed'
grep -q 'asset_roundtrip' "$L/be.log" || bad "the big-endian lane did not run asset_roundtrip"

# 4. Docs
for h in 'Texture files' 'Mesh files' Converting 'Test assets' Limits; do
  grep -qx "## $h" docs/asset-converter.md || bad "docs/asset-converter.md has no '## $h'"
done

# 5. Personal data, binaries, build output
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
    docs/images/*.png | tests/assets/*.png | tests/assets/*.glb) continue ;;
    *.o | *.a | *.so | *.elf | *.self | *.pkg | *.vpo | *.fpo | *.ptex | *.pmsh | *.pyc | *.png | *.glb | */build/* | build/*) out="$out $f"; continue ;;
  esac
  test "$(head -c 4 "$f" | od -An -tx1 | tr -d ' \n')" = 7f454c46 && out="$out $f"
done < <( { git ls-files; git ls-files --others --exclude-standard; } | sort -u)
test -z "$out" || bad "binaries or build output in the repo:$out"
test -z "$(find . -name __pycache__ -not -path './.git/*' 2> /dev/null)" || bad "__pycache__ left in the repo"

# 6. Scope
allowed='^(tools/assetc\.py|engine/src/asset\.c|engine/include/engine/asset\.h|tests/assets/(make-inputs\.py|regenerate\.sh|rgba\.png|palette\.png|grey-alpha\.png|filters\.png|triangle\.gltf|quad\.glb|generated/assets\.h)|tests/host/asset_test\.c|tests/big-endian/asset_roundtrip\.c|docs/asset-converter\.md)$'
if git rev-parse -q --verify "$BASE^{commit}" > /dev/null; then
  changed=$( { git diff --name-only "$BASE" -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u)
  out=$(printf '%s\n' "$changed" | grep -vE "$allowed" | tr '\n' ' ' | sed 's/ *$//')
  test -z "$out" || bad "files outside scope: $out"
else
  bad "base_sha in $T/01-plan.md is not a commit"
fi

if test "$fail" = 0; then echo "ALL CHECKS PASSED"; rm -rf "$L"; else echo "CHECKS FAILED (logs in $L)"; exit 1; fi
