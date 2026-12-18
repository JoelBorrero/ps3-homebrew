#!/usr/bin/env bash
# Checks for ticket 005 (Switch homebrew toolchain). Run on the owner's Mac (Docker and the pinned devkitPro image):
#   PRIVATE_WORDS=<word list> bash .pipeline/005-switch-homebrew-toolchain/checks.sh
# Prints one FAIL line per problem, then ALL CHECKS PASSED or CHECKS FAILED. Works with macOS's bash 3.2.
# Check 4 greps a private word list kept outside the repo, because it names what it looks for. Unset or missing is a
# failure, never a pass. It prints file names only, never the matching text.
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
REPO=$PWD
T=.pipeline/005-switch-homebrew-toolchain
BASE=$(awk '/^base_sha:/ {print $2; exit}' "$T/01-plan.md")
WORDS=${PRIVATE_WORDS:-}
DIGEST=sha256:1fc388c3a0d34bd2045a6dadcb1020e069d5f876a187fd705de14b4440c00282
IMAGE="devkitpro/devkita64@$DIGEST"
L=$(mktemp -d "${TMPDIR:-/tmp}/checks005.XXXXXX")
fail=0
bad() { echo "FAIL: $*"; fail=1; }
X=tools/switch-build.sh
H=tests/switch/hello

# 1. Files exist; the script pins the image by digest and never pulls by tag
for f in "$X" "$H/Makefile" "$H/source/main.c" docs/switch-toolchain.md; do
  test -s "$f" || bad "missing or empty: $f"
done
grep -q "$DIGEST" "$X" || bad "$X does not pin the image digest"
grep -qE 'devkita64:[a-z0-9.]+' "$X" && bad "$X names the image by tag"
grep -vE '^[[:space:]]*#|echo|printf' "$X" | grep -qE 'docker +pull' && bad "$X runs docker pull"
bash -n "$X" || bad "$X has a syntax error"
grep -q -- '--pull=never' "$X" || bad "$X does not run docker with --pull=never"
grep -q -- '--user' "$X" || bad "$X does not run docker with --user"
grep -q -- '/project' "$X" || bad "$X does not mount at /project"
grep -qE '^TARGET[[:space:]]*:=[[:space:]]*hello[[:space:]]*$' "$H/Makefile" || bad "$H/Makefile does not set TARGET := hello"
for p in consoleInit padConfigureInput padInitializeDefault padUpdate appletMainLoop consoleUpdate consoleExit HidNpadButton_Plus; do
  grep -q "$p" "$H/source/main.c" || bad "$H/source/main.c has no $p"
done
grep -q 'hello from libnx' "$H/source/main.c" || bad "$H/source/main.c does not print 'hello from libnx'"

# 2. Builds in two copies; byte-identical ELF; what the ELF is
docker image inspect "$IMAGE" > /dev/null 2>&1 || bad "the pinned image is not present (docker pull --platform linux/amd64 $IMAGE)"
for n in 1 2; do
  mkdir -p "$L/b$n"
  cp -R "$H" "$L/b$n/hello world"
  if test "$n" = 1; then arg="$L/b1/hello world"; else arg="hello world"; fi
  if ( test "$n" = 2 && cd "$L/b2"; bash "$REPO/$X" "$arg" ) > "$L/build$n.log" 2>&1; then
    for f in hello.elf hello.nro; do test -s "$L/b$n/hello world/$f" || bad "build $n made no $f"; done
    grep -qE '^switch-build: hello\.elf [0-9]+$' "$L/build$n.log" || bad "build $n does not print 'switch-build: hello.elf <bytes>'"
    grep -qE '^switch-build: hello\.nro [0-9]+$' "$L/build$n.log" || bad "build $n does not print 'switch-build: hello.nro <bytes>'"
    test -s "$L/b$n/hello world/build/hello.map" || bad "build $n made no build/hello.map"
  else
    bad "$X failed on a copy with a space in its path (log: $L/build$n.log)"
  fi
done
cmp -s "$L/b1/hello world/hello.elf" "$L/b2/hello world/hello.elf" || bad "two clean builds give different hello.elf"
test "$(stat -f %u "$L/b1/hello world/hello.elf" 2> /dev/null || stat -c %u "$L/b1/hello world/hello.elf")" = "$(id -u)" \
  || bad "hello.elf is not owned by the calling user"
if test -s "$L/b1/hello world/hello.elf"; then
  docker run --rm --pull=never --platform linux/amd64 -v "$L/b1/hello world:/p" "$IMAGE" bash -c \
    '$DEVKITPRO/devkitA64/bin/aarch64-none-elf-readelf -h -d -s /p/hello.elf' > "$L/readelf.txt" 2>&1
  grep -qE 'Machine:[[:space:]]+AArch64' "$L/readelf.txt" || bad "hello.elf is not AArch64"
  grep -qE "Data:.*little endian" "$L/readelf.txt" || bad "hello.elf is not little-endian"
  grep -qE 'Type:[[:space:]]+DYN' "$L/readelf.txt" || bad "hello.elf is not ET_DYN (decision 5)"
  grep -qE 'Entry point address:[[:space:]]+0x0$' "$L/readelf.txt" || bad "hello.elf's entry is not 0"
  grep -qE '\(RELR\)' "$L/readelf.txt" || bad "hello.elf has no RELR relocations"
  grep -qE '\(RELASZ\)[[:space:]]+0 ' "$L/readelf.txt" || bad "hello.elf's DT_RELASZ is not 0"
  sha=$(shasum -a 256 "$L/b1/hello world/hello.elf" | awk '{print $1}')
  grep -qF "$sha" docs/switch-toolchain.md || bad "docs/switch-toolchain.md does not record hello.elf's SHA-256 ($sha)"
  for s in main consoleInit padUpdate appletMainLoop; do
    grep -qE "[[:space:]]$s\$" "$L/readelf.txt" || bad "hello.elf has no symbol $s"
  done
fi
bash "$X" clean "$L/b1/hello world" > "$L/clean.log" 2>&1 || bad "$X clean failed (log: $L/clean.log)"
test -e "$L/b1/hello world/build" && bad "$X clean leaves a build folder"
test -e "$L/b1/hello world/hello.elf" && bad "$X clean leaves hello.elf"
# A digest the machine does not have: exit 2, no pull
sed "s/$DIGEST/sha256:0000000000000000000000000000000000000000000000000000000000000000/" "$X" > "$L/bad.sh"
bash "$L/bad.sh" "$L/b2/hello world" > "$L/bad.log" 2>&1
test "$?" = 2 || bad "with an unknown digest the script does not exit 2"
grep -q 'image not present' "$L/bad.log" || bad "with an unknown digest the script does not say the image is not present"
docker image ls --digests devkitpro/devkita64 | grep -q 'sha256:0000000000' && bad "the script pulled an image"

# 3. Docs and licence rows
for h in Route Versions Build 'What a cloud agent can do' Output; do
  grep -qx "## $h" docs/switch-toolchain.md 2> /dev/null || bad "docs/switch-toolchain.md has no '## $h'"
done
for v in "$DIGEST" r29.2 4.12.0 1.13.1 15.2.0 2.45.1 4.6.0; do
  grep -qF "$v" docs/switch-toolchain.md || bad "docs/switch-toolchain.md does not record $v"
done
grep -q 'switch-toolchain.md' docs/cross-toolchains.md || bad "docs/cross-toolchains.md does not point to switch-toolchain.md"
for n in devkitA64 binutils newlib libnx switch-tools switch-examples; do
  grep -E '^\|' docs/third-party.md | grep -i "$n" | grep -q '005' || bad "docs/third-party.md has no row for $n naming 005"
done

# 4. No personal data or email address (file names only); no build output in the repo
if test -n "$WORDS" && test -f "$WORDS"; then
  hits=$(grep -rliEf "$WORDS" --exclude-dir=.git . | tr '\n' ' ')
  test -z "$hits" || bad "personal data in: $hits"
else
  bad "PRIVATE_WORDS is unset or not a file"
fi
hits=$(grep -rlE '[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[a-z]{2,}' --exclude-dir=.git . | tr '\n' ' ')
test -z "$hits" || bad "email address in: $hits"
test -z "$(find tests/switch \( -name '*.elf' -o -name '*.nro' -o -name '*.nacp' -o -name build -o -name '*.map' \) 2> /dev/null)" \
  || bad "build output left in tests/switch"
test -z "$(git ls-files '*.elf' '*.nro' '*.nacp')" || bad "a Switch binary is tracked in the repo (decision 6)"
for g in '*.nro' '*.nacp' '*.map' '*.lst'; do
  printf 'tests/switch/hello/x%s\n' "${g#\*}" | git check-ignore -q --stdin || bad ".gitignore does not ignore $g"
done

# 5. Only files in scope changed since base_sha (this ticket's folder excluded)
allowed='^(tools/switch-build\.sh|tests/switch/hello/(Makefile|source/main\.c)|docs/(switch-toolchain|cross-toolchains|third-party)\.md|\.gitignore)$'
if test -n "$BASE" && git rev-parse -q --verify "$BASE^{commit}" > /dev/null; then
  changed=$( { git diff --name-only "$BASE" -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u)
  out=$(printf '%s\n' "$changed" | grep -vE "$allowed" | tr '\n' ' ' | sed 's/ *$//')
  test -z "$out" || bad "files outside scope: $out"
else
  bad "base_sha in $T/01-plan.md is not a commit"
fi

cd "$REPO" || true
if test "$fail" = 0; then echo "ALL CHECKS PASSED"; rm -rf "$L"; else echo "CHECKS FAILED (logs in $L)"; exit 1; fi
