#!/usr/bin/env bash
# Checks for ticket 026 (Framebuffer game). Run inside the lanes container with ps3dev-opt at /opt and devkitPro's
# volume at /opt/devkitpro (docs/switch-toolchain.md, "The lanes"):
#   PRIVATE_WORDS=<word list> bash .pipeline/026-framebuffer-game/checks.sh
# Prints one FAIL line per problem, then ALL CHECKS PASSED or CHECKS FAILED. The word list lives outside the repo.
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
REPO=$PWD
T=.pipeline/026-framebuffer-game
BASE=$(awk '/^base_sha:/ {print $2; exit}' "$T/01-plan.md")
WORDS=${PRIVATE_WORDS:-}
L=$(mktemp -d /var/tmp/checks026.XXXXXX)
export TMPDIR="$L/tmp" PYTHONDONTWRITEBYTECODE=1
mkdir -p "$TMPDIR"
fail=0
bad() { echo "FAIL: $*"; fail=1; }

# 1. Files exist
for f in ports/breakout/breakout.patch ports/breakout/README.md apps/breakout/Makefile \
  tests/switch-host/xlat_breakout/main.c tests/switch-host/xlat_breakout/generate.sh \
  tests/switch-host/xlat_breakout/input.h tests/switch-host/xlat_breakout.expected \
  tests/switch-ps3-emulator/breakout_frames/Makefile tests/switch-ps3-emulator/breakout_frames.expected \
  tests/host/nx_framebuffer_test.c tests/big-endian/nx_framebuffer.c tools/breakout-reference.py docs/images/breakout-reference.png docs/breakout.md; do
  test -s "$f" || bad "missing or empty: $f"
done
test -x /opt/devkitpro/devkitA64/bin/aarch64-none-elf-gcc || bad "no devkitA64 at /opt/devkitpro (mount the devkitpro-opt volume)"

# 2. Upstream copy untouched; the patch applies to a fresh copy
git diff --quiet "$BASE" -- third_party/switch-breakout || bad "third_party/switch-breakout changed since base_sha"
test -z "$(git ls-files --others --exclude-standard third_party)" || bad "untracked files under third_party"
mkdir -p "$L/pt" && cp -R third_party/switch-breakout/. "$L/pt/"
if ( cd "$L/pt" && git apply -p1 --check "$REPO/ports/breakout/breakout.patch" ) > "$L/patch.log" 2>&1; then
  ( cd "$L/pt" && git apply -p1 "$REPO/ports/breakout/breakout.patch" )
  grep -nE 'socketInitializeDefault|nxlinkStdio|pthread_|hidKeysHeld|hidScanInput' "$L/pt/source/"*.c > "$L/left.txt" \
    && bad "the patched source still calls threads, sockets or the old HID API ($L/left.txt)"
else
  bad "the port patch does not apply cleanly with git apply (log: $L/patch.log)"
fi
grep -q 'unsupported: 0' tests/switch-host/xlat_breakout/generate.sh || bad "generate.sh does not require recomp.py --stats to report 'unsupported: 0'"
grep -q -- '-fno-tree-vectorize' tests/switch-host/xlat_breakout/generate.sh || bad "generate.sh does not build with -fno-tree-vectorize"

# 3. Lanes
n=$( { find tests/host -mindepth 1 -maxdepth 1 -type f -name '*.c'; find tests/host -mindepth 1 -maxdepth 1 -type d; } | wc -l | tr -d ' ')
bash tools/host-lane.sh > "$L/host.log" 2>&1
tail -n 1 "$L/host.log" | grep -qx "host lane: $n passed, 0 failed" || bad "the host lane does not end 'host lane: $n passed, 0 failed' (log: $L/host.log)"
grep -qE '^PASS .*nx_framebuffer_test' "$L/host.log" || bad "the host lane did not pass nx_framebuffer_test"
ns=$( { find tests/switch-host -mindepth 1 -maxdepth 1 -type f -name '*.c'; find tests/switch-host -mindepth 1 -maxdepth 1 -type d; } | wc -l | tr -d ' ')
HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh > "$L/swhost.log" 2>&1
tail -n 1 "$L/swhost.log" | grep -qx "host lane: $ns passed, 0 failed" || bad "the switch-host lane does not end 'host lane: $ns passed, 0 failed' (log: $L/swhost.log)"
grep -qE '^PASS .*xlat_breakout' "$L/swhost.log" || bad "the switch-host lane did not pass xlat_breakout"
bash tools/big-endian-lane.sh > "$L/be.log" 2>&1 || bad "the big-endian lane failed (log: $L/be.log)"
bash tools/ps3-emulator-lane.sh > "$L/ps3.log" 2>&1 || bad "the ps3-emulator lane failed (log: $L/ps3.log)"
PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh > "$L/swps3.log" 2>&1 || bad "the switch-ps3-emulator lane failed (log: $L/swps3.log)"
for t in nxhello_frames breakout_frames; do grep -qE "^PASS .*$t\$" "$L/swps3.log" || bad "the switch-ps3-emulator lane did not pass $t"; done
cmp -s tests/switch-host/xlat_breakout.expected tests/switch-ps3-emulator/breakout_frames.expected || bad "the switch-host and switch-ps3-emulator expected outputs differ"
test "$(grep -c . tests/switch-host/xlat_breakout.expected)" -ge 5 || bad "xlat_breakout.expected has fewer than 5 lines"
test "$(sort tests/switch-host/xlat_breakout.expected | uniq | grep -c .)" = "$(grep -c . tests/switch-host/xlat_breakout.expected)" || bad "xlat_breakout.expected repeats a line (the game must stay in play)"
grep -qE '^PASS .*nx_framebuffer' "$L/be.log" || bad "the big-endian lane did not pass nx_framebuffer"

# 4. Reference image
# build and run the switch-host test by hand, with BREAKOUT_DUMP naming a file outside the repo
mkdir -p "$L/ref/gen"
if bash tests/switch-host/xlat_breakout/generate.sh "$L/ref/gen" > "$L/ref.log" 2>&1 && \
   gcc -std=c11 -O1 -I engine/include -I translator/runtime -I "$L/ref/gen" tests/switch-host/xlat_breakout/main.c -lm -o "$L/ref/xb" >> "$L/ref.log" 2>&1 && \
   BREAKOUT_DUMP="$L/ref/frame300.rgba" "$L/ref/xb" > "$L/ref/out.txt" 2>> "$L/ref.log" && test -s "$L/ref/frame300.rgba"; then
  cmp -s "$L/ref/out.txt" tests/switch-host/xlat_breakout.expected || bad "the hand-run xlat_breakout output differs from its .expected"
  python3 -B tools/breakout-reference.py --check docs/images/breakout-reference.png "$L/ref/frame300.rgba" > "$L/refpng.log" 2>&1 \
    || bad "docs/images/breakout-reference.png does not match the frame-300 dump (log: $L/refpng.log)"
else
  bad "could not build and run xlat_breakout with BREAKOUT_DUMP (log: $L/ref.log)"
fi

# 5. The game's package builds, and the build writes nothing in the repo
mkdir -p "$L/app" && printf 'include %s/apps/breakout/Makefile\n' "$REPO" > "$L/app/Makefile"
before=$(git status --porcelain --untracked-files=all --ignored apps ports third_party tests translator tools)
( source tools/ps3dev-env.sh > /dev/null 2>&1; cd "$L/app" && make pkg > "$L/app.log" 2>&1 ) || bad "make pkg for apps/breakout failed (log: $L/app.log)"
ls "$L/app"/*.pkg > /dev/null 2>&1 || bad "make pkg made no package"
test "$(git status --porcelain --untracked-files=all --ignored apps ports third_party tests translator tools)" = "$before" || bad "building apps/breakout wrote files in the repo"

# 6. Docs
for w in switch-breakout MIT breakout.patch HBKR00026 breakout-reference.png; do grep -q "$w" docs/breakout.md || bad "docs/breakout.md does not mention $w"; done
grep -q 'breakout.patch' docs/third-party.md || bad "docs/third-party.md does not mention the port patch"

# 7. No personal data or email address outside third_party (D18); nothing built in the repo
if test -n "$WORDS" && test -f "$WORDS"; then
  hits=$(grep -rliEf "$WORDS" --exclude-dir=.git . | tr '\n' ' ')
  test -z "$hits" || bad "personal data in: $hits"
else
  bad "PRIVATE_WORDS is unset or not a file"
fi
hits=$(grep -rlE '[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[a-z]{2,}' --exclude-dir=.git --exclude-dir=third_party . | tr '\n' ' ')
test -z "$hits" || bad "email address in: $hits"
test -z "$( { git ls-files; git ls-files --others --exclude-standard; } | grep -E '\.(elf|self|pkg|o|nro|nso|map)$')" || bad "a build output is in the repo"
test -z "$( { git ls-files; git ls-files --others --exclude-standard; } | grep -E '(^|/)breakout\.c$|/gen/')" || bad "translated C is in the repo"
test -z "$(find apps game tests ports -name build -type d 2> /dev/null)" || bad "build folders left in the repo"
test -z "$(find . -name __pycache__ -not -path './.git/*' 2> /dev/null)" || bad "__pycache__ left in the repo"

# 8. Only files in scope changed since base_sha (this ticket's folder and close files excluded)
allowed='^(ports/breakout/(breakout\.patch|README\.md)|translator/recomp\.py|translator/runtime/[a-z_]+\.[ch]|apps/breakout/(Makefile|source/[a-z0-9_]+\.[ch])|tests/switch-host/xlat_breakout(/(main\.c|generate\.sh|input\.h)|\.expected)|tests/switch-ps3-emulator/breakout_frames(/Makefile|\.expected)|tests/host/nx_framebuffer_test\.c|tests/big-endian/nx_framebuffer\.c|tools/breakout-reference\.py|docs/images/breakout-reference\.png|docs/(breakout|third-party|nxhello|switch-toolchain|translator|plan)\.md|\.pipeline/(backlog\.md|summaries/026-framebuffer-game\.md))$'
if test -n "$BASE" && git rev-parse -q --verify "$BASE^{commit}" > /dev/null; then
  changed=$( { git diff --name-only "$BASE" -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u)
  out=$(printf '%s\n' "$changed" | grep -vE "$allowed" | tr '\n' ' ' | sed 's/ *$//')
  test -z "$out" || bad "files outside scope: $out"
else
  bad "base_sha in $T/01-plan.md is not a commit"
fi

if test "$fail" = 0; then echo "ALL CHECKS PASSED"; rm -rf "$L"; else echo "CHECKS FAILED (logs in $L)"; exit 1; fi
