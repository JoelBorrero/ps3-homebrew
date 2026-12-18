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
X=tests/host/xlat_nxhello

# 1. Files exist
for f in translator/runtime/nx.c tools/devkitpro-volume.sh "$X/main.c" "$X/generate.sh" tests/host/xlat_nxhello.expected; do
  test -s "$f" || bad "missing or empty: $f"
done
test -x /opt/devkitpro/devkitA64/bin/aarch64-none-elf-gcc || bad "devkitPro's volume is not mounted at /opt/devkitpro"
grep -q -- '--pull=never' tools/devkitpro-volume.sh || bad "tools/devkitpro-volume.sh does not use --pull=never"
grep -q 'sha256:1fc388c3a0d34bd2045a6dadcb1020e069d5f876a187fd705de14b4440c00282' tools/devkitpro-volume.sh \
  || bad "tools/devkitpro-volume.sh does not pin 005's digest"
printf 'hello from libnx\npress + to exit\n\033[4;1Hframe 0\033[4;1Hframe 1\033[4;1Hframe 2' \
  | cmp -s - tests/host/xlat_nxhello.expected || bad "tests/host/xlat_nxhello.expected is not the planned output"

# 2. Host lane: every test, xlat_nxhello included; and without the volume, only xlat_nxhello fails (generate)
n=$( { find tests/host -mindepth 1 -maxdepth 1 -type f -name '*.c'; find tests/host -mindepth 1 -maxdepth 1 -type d; } | wc -l | tr -d ' ')
bash tools/host-lane.sh > "$L/host.log" 2>&1
tail -n 1 "$L/host.log" | grep -qx "host lane: $n passed, 0 failed" || bad "the host lane does not end 'host lane: $n passed, 0 failed' (log: $L/host.log)"
grep -qE '^PASS .*xlat_nxhello$' "$L/host.log" || bad "the host lane did not pass xlat_nxhello"
DEVKITPRO=/nonexistent bash tools/host-lane.sh > "$L/host-novol.log" 2>&1
tail -n 1 "$L/host-novol.log" | grep -qx "host lane: $((n - 1)) passed, 1 failed" || bad "without the toolchain the lane does not fail exactly one test (log: $L/host-novol.log)"
grep -qE '^FAIL .*xlat_nxhello \(generate\)$' "$L/host-novol.log" || bad "without the toolchain xlat_nxhello does not fail '(generate)'"
grep -q 'generate.sh' tools/host-lane.sh || bad "tools/host-lane.sh has no generate.sh rule"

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
    for s in consoleInit padUpdate appletMainLoop; do grep -qx "$s" "$L/calls.txt" || bad "--lib-calls does not list $s"; done
    # A static non-PIE ELF is refused with --nx-map
    printf 'int main(void){return 0;}\n' > "$L/s.c"
    aarch64-linux-gnu-gcc -static -no-pie -Wl,-Map="$L/s.map" -o "$L/s.elf" "$L/s.c" 2> /dev/null
    python3 translator/recomp.py "$L/s.elf" "$L/s.out.c" --nx-map "$L/s.map" > "$L/s.log" 2>&1
    test "$?" = 1 || bad "--nx-map on a static non-PIE ELF does not exit 1"
    # An ELF with RELA relocations is refused: the hello world linked without pack-relative-relocs
    cp -R tests/switch/hello "$L/rela"
    ( cd "$L/rela" && DEVKITPRO=/opt/devkitpro PATH=/opt/devkitpro/tools/bin:/opt/devkitpro/devkitA64/bin:$PATH \
      make > /dev/null 2>&1 )
    if test -s "$L/rela/hello.elf"; then
      ( cd "$L/rela" && /opt/devkitpro/devkitA64/bin/aarch64-none-elf-gcc -specs=/opt/devkitpro/libnx/switch.specs \
        -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE -Wl,-z,nopack-relative-relocs \
        -Wl,-Map,build/rela.map build/main.o -L/opt/devkitpro/libnx/lib -lnx -o rela.elf > /dev/null 2>&1 )
      if test -s "$L/rela/rela.elf"; then
        python3 translator/recomp.py "$L/rela/rela.elf" "$L/rela.c" --nx-map "$L/rela/build/rela.map" > "$L/rela.log" 2>&1
        test "$?" = 1 || bad "--nx-map on an ELF with RELA relocations does not exit 1"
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
allowed='^(translator/recomp\.py|translator/runtime/(nx|runtime)\.c|translator/runtime/guest\.h|tools/(host-lane|devkitpro-volume)\.sh|tests/host/xlat_nxhello/(main\.c|generate\.sh)|tests/host/xlat_nxhello\.expected|docs/(translator|switch-toolchain)\.md|AGENTS\.md)$'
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
