#!/usr/bin/env bash
# Checks for ticket 024 (Switch homebrew loader). Run inside the lanes container with devkitPro's volume mounted at
# /opt/devkitpro (see 01-plan.md, decision 1):
#   PRIVATE_WORDS=<word list> bash .pipeline/024-switch-homebrew-loader/checks.sh
# Prints one FAIL line per problem, then ALL CHECKS PASSED or CHECKS FAILED.
# Check 5 greps a private word list kept outside the repo, because it names what it looks for. Unset or missing is a
# failure, never a pass. It prints file names only, never the matching text.
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
REPO=$PWD
T=.pipeline/024-switch-homebrew-loader
BASE=$(awk '/^base_sha:/ {print $2; exit}' "$T/01-plan.md")
WORDS=${PRIVATE_WORDS:-}
L=$(mktemp -d /var/tmp/checks024.XXXXXX)
export TMPDIR="$L/tmp" PYTHONDONTWRITEBYTECODE=1
fail=0
bad() { echo "FAIL: $*"; fail=1; }
mkdir -p "$TMPDIR"
X=tests/switch-host/xlat_nxhello
export DEVKITPRO=/opt/devkitpro

# 1. Files exist
for f in translator/runtime/nx.c tools/devkitpro-volume.sh "$X/main.c" "$X/generate.sh" tests/switch-host/xlat_nxhello.expected; do
  test -s "$f" || bad "missing or empty: $f"
done
test -x /opt/devkitpro/devkitA64/bin/aarch64-none-elf-gcc || bad "devkitPro's volume is not mounted at /opt/devkitpro"
grep -q -- '--pull=never' tools/devkitpro-volume.sh || bad "tools/devkitpro-volume.sh does not use --pull=never"
grep -q 'sha256:1fc388c3a0d34bd2045a6dadcb1020e069d5f876a187fd705de14b4440c00282' tools/devkitpro-volume.sh \
  || bad "tools/devkitpro-volume.sh does not pin 005's digest"
printf 'hello from libnx\npress + to exit\n\033[4;1Hframe 0\033[4;1Hframe 1\033[4;1Hframe 2' \
  | cmp -s - tests/switch-host/xlat_nxhello.expected || bad "tests/switch-host/xlat_nxhello.expected is not the planned output"

# 2. Lanes: switch-host passes with the toolchain and fails (generate) without it; host passes either way
HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh > "$L/sw.log" 2>&1
tail -n 1 "$L/sw.log" | grep -qx 'host lane: 1 passed, 0 failed' || bad "the switch-host lane does not end 'host lane: 1 passed, 0 failed' (log: $L/sw.log)"
grep -qE '^PASS .*xlat_nxhello$' "$L/sw.log" || bad "the switch-host lane did not pass xlat_nxhello"
DEVKITPRO=/nonexistent HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh > "$L/sw-novol.log" 2>&1
grep -qE '^FAIL .*xlat_nxhello \(generate\)$' "$L/sw-novol.log" || bad "without the toolchain xlat_nxhello does not fail '(generate)'"
n=$( { find tests/host -mindepth 1 -maxdepth 1 -type f -name '*.c'; find tests/host -mindepth 1 -maxdepth 1 -type d; } | wc -l | tr -d ' ')
for v in /opt/devkitpro /nonexistent; do
  DEVKITPRO=$v bash tools/host-lane.sh > "$L/host.log" 2>&1
  tail -n 1 "$L/host.log" | grep -qx "host lane: $n passed, 0 failed" || bad "the host lane does not end 'host lane: $n passed, 0 failed' with DEVKITPRO=$v (log: $L/host.log)"
done
grep -q 'generate.sh' tools/host-lane.sh || bad "tools/host-lane.sh has no generate.sh rule"
grep -q 'switch-host' AGENTS.md || bad "AGENTS.md's lane table has no switch-host lane"

# 3. The translator on the libnx program: build it, translate, the listings, refusals, ppu-gcc
mkdir -p "$L/g"
if bash "$X/generate.sh" "$L/g" > "$L/gen.log" 2>&1; then
  test -s "$L/g/nxhello.c" || bad "generate.sh made no nxhello.c"
  E=$(find "$L/g" -name hello.elf | head -1); M=$(find "$L/g" -name hello.map | head -1)
  if test -n "$E" && test -n "$M"; then
    python3 translator/recomp.py --functions "$E" --nx-map "$M" > "$L/funcs.txt" 2>&1 || bad "--functions failed"
    test "$(cat "$L/funcs.txt")" = main || bad "--functions does not list main alone: $(tr '\n' ' ' < "$L/funcs.txt")"
    python3 translator/recomp.py --lib-calls "$E" --nx-map "$M" > "$L/calls.txt" 2>&1 || bad "--lib-calls failed"
    python3 translator/recomp.py --nx-list > "$L/nx.txt" 2>&1 || bad "--nx-list failed"
    python3 translator/recomp.py --lib-list > "$L/lib.txt" 2>&1 || bad "--lib-list failed"
    while IFS= read -r s; do
      grep -qx "$s" "$L/nx.txt" "$L/lib.txt" || bad "main calls $s, which is in neither --nx-list nor --lib-list"
    done < "$L/calls.txt"
    for s in consoleInit padUpdate appletMainLoop padInitializeWithMask puts printf; do grep -qx "$s" "$L/calls.txt" || bad "--lib-calls does not list $s"; done
    # Relocations: --relocs against readelf -rW, each value the original word plus 0x10000000
    python3 translator/recomp.py --relocs "$E" > "$L/relocs.txt" 2> "$L/relocs.err" || bad "--relocs failed"
    /opt/devkitpro/devkitA64/bin/aarch64-none-elf-readelf -rW "$E" | awk '$1 ~ /^[0-9]+:$/ {print $3; next} $1 ~ /^[0-9a-f]+$/ {print $1}' | sort > "$L/re.addr"
    test "$(wc -l < "$L/re.addr" | tr -d ' ')" -gt 0 || bad "readelf -rW lists no relocations (checks.sh needs fixing)"
    python3 - "$E" "$L/relocs.txt" "$L/re.addr" > "$L/relcmp.log" 2>&1 <<'PY' || bad "--relocs does not match readelf and the base (log: $L/relcmp.log)"
import struct, sys
data = open(sys.argv[1], 'rb').read()
ph = struct.unpack_from('<Q', data, 0x20)[0]; n = struct.unpack_from('<H', data, 0x38)[0]
segs = []
for i in range(n):
    t, f, off, va, pa, fs, ms, al = struct.unpack_from('<IIQQQQQQ', data, ph + i * 56)
    if t == 1: segs.append((va, off, fs))
def word(a):
    for va, off, fs in segs:
        if va <= a and a + 8 <= va + fs: return struct.unpack_from('<Q', data, off + a - va)[0]
    raise SystemExit('address %x not in file bytes' % a)
got = {}
for line in open(sys.argv[2]):
    a, v = line.split()[:2]; got[int(a, 16)] = int(v, 16)
want = sorted(int(x, 16) for x in open(sys.argv[3]))
B = 0x10000000
if sorted(a - B if a >= B else a for a in got) != want and sorted(got) != want:
    raise SystemExit('addresses differ: %d listed, %d in readelf' % (len(got), len(want)))
for a, v in got.items():
    la = a - B if a >= B else a
    if v != word(la) + B: raise SystemExit('value at %x is %x, want %x' % (a, v, word(la) + B))
print('ok', len(got))
PY
    # A static non-PIE ELF is refused with --nx-map
    printf 'int main(void){return 0;}\n' > "$L/s.c"
    aarch64-linux-gnu-gcc -static -no-pie -Wl,-Map="$L/s.map" -o "$L/s.elf" "$L/s.c" 2> /dev/null
    python3 translator/recomp.py "$L/s.elf" "$L/s.out.c" --nx-map "$L/s.map" > "$L/s.log" 2>&1
    test "$?" = 2 || bad "--nx-map on a static non-PIE ELF does not exit 2"
    test -s "$L/s.log" || bad "--nx-map on a static non-PIE ELF prints no message"
    # An ELF with RELA relocations is refused: the hello world linked without pack-relative-relocs
    cp -R tests/switch/hello "$L/rela"
    ( cd "$L/rela" && DEVKITPRO=/opt/devkitpro PATH=/opt/devkitpro/tools/bin:/opt/devkitpro/devkitA64/bin:$PATH \
      make > /dev/null 2>&1 )
    if test -s "$L/rela/hello.elf"; then
      ( cd "$L/rela" && DEVKITPRO=/opt/devkitpro /opt/devkitpro/devkitA64/bin/aarch64-none-elf-gcc -specs=/opt/devkitpro/libnx/switch.specs \
        -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE -Wl,-z,nopack-relative-relocs \
        -Wl,-Map,build/rela.map build/main.o -L/opt/devkitpro/libnx/lib -lnx -o rela.elf > /dev/null 2>&1 )
      if test -s "$L/rela/rela.elf"; then
        python3 translator/recomp.py "$L/rela/rela.elf" "$L/rela.c" --nx-map "$L/rela/build/rela.map" > "$L/rela.log" 2>&1
        test "$?" = 2 || bad "--nx-map on an ELF with RELA relocations does not exit 2"
        test -s "$L/rela.log" || bad "--nx-map on an ELF with RELA relocations prints no message"
      else
        bad "could not link the RELA variant of the hello world (checks.sh needs fixing)"
      fi
    fi
  else
    bad "generate.sh left no hello.elf or hello.map in its out dir"
  fi
  if ( unset PS3DEV PSL1GHT; source tools/ps3dev-env.sh > /dev/null 2>&1 && \
    ppu-gcc -std=c11 -O2 -Wall -Wextra -Werror -I "$L/g" -c "$X/main.c" -o "$L/ppu.o" ) > "$L/ppu.log" 2>&1; then :; else
    bad "the generated C does not compile with ppu-gcc (log: $L/ppu.log)"
  fi
else
  bad "generate.sh failed (log: $L/gen.log)"
fi

# 4. Docs
grep -q 'libnx programs (024)' docs/translator.md || bad "docs/translator.md has no 'libnx programs (024)' section"
grep -q 'devkitpro-volume.sh' docs/switch-toolchain.md || bad "docs/switch-toolchain.md does not describe the volume"
grep -q 'devkitpro-volume.sh' AGENTS.md || bad "AGENTS.md does not name tools/devkitpro-volume.sh"
grep -q 'volume-subpath=devkitpro' docs/switch-toolchain.md || bad "docs/switch-toolchain.md does not give the lanes mount"

# 5. No personal data or email address (file names only); nothing built or generated from a libnx program in the repo
if test -n "$WORDS" && test -f "$WORDS"; then
  hits=$(grep -rliEf "$WORDS" --exclude-dir=.git . | tr '\n' ' ')
  test -z "$hits" || bad "personal data in: $hits"
else
  bad "PRIVATE_WORDS is unset or not a file"
fi
hits=$(grep -rlE '[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[a-z]{2,}' --exclude-dir=.git . | tr '\n' ' ')
test -z "$hits" || bad "email address in: $hits"
test -z "$( { git ls-files; git ls-files --others --exclude-standard; } | grep -E '(nxhello\.c|\.elf|\.nro|\.nacp|\.map)$')" \
  || bad "a libnx build output or generated file is in the repo"
test -z "$(find tests translator -name build -type d 2> /dev/null)" || bad "build folders left in the repo"
test -z "$(find . -name __pycache__ -not -path './.git/*' 2> /dev/null)" || bad "__pycache__ left in the repo"

# 6. Only files in scope changed since base_sha (this ticket's folder excluded)
allowed='^(translator/recomp\.py|translator/runtime/(nx|runtime)\.c|translator/runtime/guest\.h|tools/(host-lane|devkitpro-volume)\.sh|tests/switch-host/xlat_nxhello/(main\.c|generate\.sh)|tests/switch-host/xlat_nxhello\.expected|docs/(translator|switch-toolchain)\.md|AGENTS\.md)$'
if test -n "$BASE" && git rev-parse -q --verify "$BASE^{commit}" > /dev/null; then
  changed=$( { git diff --name-only "$BASE" -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u)
  out=$(printf '%s\n' "$changed" | grep -vE "$allowed" | tr '\n' ' ' | sed 's/ *$//')
  test -z "$out" || bad "files outside scope: $out"
else
  bad "base_sha in $T/01-plan.md is not a commit"
fi
for f in tests/translator; do git diff --quiet "$BASE" -- "$f" || bad "$f changed"; done

cd "$REPO" || true
if test "$fail" = 0; then echo "ALL CHECKS PASSED"; rm -rf "$L"; else echo "CHECKS FAILED (logs in $L)"; exit 1; fi
