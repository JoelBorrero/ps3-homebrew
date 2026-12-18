#!/usr/bin/env bash
# Checks for ticket 025 (Switch hello world on PS3). Run inside the lanes container with ps3dev-opt at /opt and
# devkitPro's volume at /opt/devkitpro (see 01-plan.md):
#   PRIVATE_WORDS=<word list> bash .pipeline/025-switch-hello-on-ps3/checks.sh
# Prints one FAIL line per problem, then ALL CHECKS PASSED or CHECKS FAILED. The private word list is kept outside the
# repo; unset or missing is a failure. It prints file names only. The RPCS3 picture check on the Mac is not here: the
# main session records it in the implementation report.
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
T=.pipeline/025-switch-hello-on-ps3
BASE=$(awk '/^base_sha:/ {print $2; exit}' "$T/01-plan.md")
WORDS=${PRIVATE_WORDS:-}
L=$(mktemp -d /var/tmp/checks025.XXXXXX)
export TMPDIR="$L/tmp" PYTHONDONTWRITEBYTECODE=1 DEVKITPRO=/opt/devkitpro
mkdir -p "$TMPDIR"
fail=0
bad() { echo "FAIL: $*"; fail=1; }

# 1. Files exist; the expected TTY output is the planned one
for f in apps/nxhello/Makefile apps/nxhello/source/main.c apps/nxhello/source/guest.c apps/nxhello/source/draw.c apps/nxhello/source/console.c apps/nxhello/source/console.h \
  tests/switch-ps3-emulator/nxhello_frames/Makefile tests/switch-ps3-emulator/nxhello_frames.expected \
  tests/host/nx_console_test.c tools/nxhello-reference.py docs/images/nxhello-reference.png docs/nxhello.md; do
  test -s "$f" || bad "missing or empty: $f"
done
printf 'hello from libnx\npress + to exit\n\033[4;1Hframe 0\033[4;1Hframe 1\033[4;1Hframe 2\nnxhello: done after 3 frames\n' \
  | cmp -s - tests/switch-ps3-emulator/nxhello_frames.expected || bad "nxhello_frames.expected is not the planned output"
grep -q 'switch-ps3-emulator' AGENTS.md || bad "AGENTS.md's lane table has no switch-ps3-emulator lane"
grep -q 'APPID.*HBKR00025' apps/nxhello/Makefile || bad "apps/nxhello/Makefile does not use APPID HBKR00025"
grep -q 'rt_out_hook' translator/runtime/runtime.c || bad "runtime.c has no rt_out_hook"
for h in rt_nx_host_buttons rt_nx_host_running rt_nx_host_present rt_nx_host_exit; do
  grep -q "$h" translator/runtime/guest.h || bad "guest.h does not declare $h"
done

# 2. Lanes: switch-ps3-emulator, switch-host, host, ps3-emulator
PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh > "$L/swps3.log" 2>&1 || bad "the switch-ps3-emulator lane failed (log: $L/swps3.log)"
grep -qE '^PASS .*nxhello_frames$' "$L/swps3.log" || bad "the switch-ps3-emulator lane did not pass nxhello_frames"
HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh > "$L/swh.log" 2>&1
tail -n 1 "$L/swh.log" | grep -qx 'host lane: 1 passed, 0 failed' || bad "the switch-host lane does not pass (log: $L/swh.log)"
n=$( { find tests/host -mindepth 1 -maxdepth 1 -type f -name '*.c'; find tests/host -mindepth 1 -maxdepth 1 -type d; } | wc -l | tr -d ' ')
bash tools/host-lane.sh > "$L/host.log" 2>&1
tail -n 1 "$L/host.log" | grep -qx "host lane: $n passed, 0 failed" || bad "the host lane does not end 'host lane: $n passed, 0 failed' (log: $L/host.log)"
grep -qE '^PASS .*nx_console_test' "$L/host.log" || bad "the host lane did not pass nx_console_test"
bash tools/ps3-emulator-lane.sh > "$L/ps3.log" 2>&1 || bad "the ps3-emulator lane failed (log: $L/ps3.log)"
grep -q 'nxhello' "$L/ps3.log" && bad "the ps3-emulator lane runs an nxhello test (it must not need devkitPro)"

# 3. The build without devkitPro fails with a message naming the volume; the package builds with it
REPO=$PWD
before=$(git status --porcelain --untracked-files=all --ignored apps/nxhello)
for d in novol pkg; do mkdir -p "$L/$d" && printf 'include %s/apps/nxhello/Makefile\n' "$REPO" > "$L/$d/Makefile"; done
( source tools/ps3dev-env.sh > /dev/null 2>&1; cd "$L/novol" && DEVKITPRO=/nonexistent make > "$L/novol.log" 2>&1 ) \
  && bad "make in apps/nxhello succeeded without devkitPro"
grep -q 'devkitpro-opt' "$L/novol.log" || bad "make without devkitPro does not name the devkitpro-opt volume (log: $L/novol.log)"
( source tools/ps3dev-env.sh > /dev/null 2>&1; cd "$L/pkg" && make pkg > "$L/pkg.log" 2>&1 ) || bad "make pkg failed (log: $L/pkg.log)"
ls "$L/pkg"/*.pkg > /dev/null 2>&1 || bad "make pkg made no package"
test "$(git status --porcelain --untracked-files=all --ignored apps/nxhello)" = "$before" || bad "building apps/nxhello wrote files in the repo"

# 4. The reference script draws the committed image
python3 tools/nxhello-reference.py draw "$L/ref.png" > "$L/ref.log" 2>&1 || bad "nxhello-reference.py draw failed (log: $L/ref.log)"
cmp -s "$L/ref.png" docs/images/nxhello-reference.png || bad "docs/images/nxhello-reference.png is not what the script draws"
python3 tools/nxhello-reference.py check docs/images/nxhello-reference.png > "$L/chk.log" 2>&1 || bad "check of the reference against itself fails (log: $L/chk.log)"

# 5. Docs
grep -q 'rt_out_hook' docs/translator.md || bad "docs/translator.md does not describe rt_out_hook"
grep -q 'START' docs/nxhello.md || bad "docs/nxhello.md does not give the controls"

# 6. No personal data or email address; nothing built or generated from a libnx program in the repo
if test -n "$WORDS" && test -f "$WORDS"; then
  hits=$(grep -rliEf "$WORDS" --exclude-dir=.git . | tr '\n' ' ')
  test -z "$hits" || bad "personal data in: $hits"
else
  bad "PRIVATE_WORDS is unset or not a file"
fi
hits=$(grep -rlE '[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[a-z]{2,}' --exclude-dir=.git . | tr '\n' ' ')
test -z "$hits" || bad "email address in: $hits"
test -z "$( { git ls-files; git ls-files --others --exclude-standard; } | grep -E '(nxhello\.c|\.elf|\.self|\.nro|\.nacp|\.map|\.pkg)$')" \
  || bad "a build output or generated file is in the repo"
test -z "$(find apps tests translator -name build -type d 2> /dev/null)" || bad "build folders left in the repo"
test -z "$(find . -name __pycache__ -not -path './.git/*' 2> /dev/null)" || bad "__pycache__ left in the repo"

# 7. Only files in scope changed since base_sha (this ticket's folder excluded); 023's and 024's tests unchanged
allowed='^(translator/runtime/(nx|runtime|libc)\.c|translator/runtime/guest\.h|apps/nxhello/(Makefile|source/(main|guest|draw|console)\.c|source/(draw|console)\.h)|tests/switch-ps3-emulator/nxhello_frames(/Makefile|\.expected)|tests/host/nx_console_test\.c|tools/nxhello-reference\.py|docs/images/nxhello-reference\.png|docs/(nxhello|translator)\.md|AGENTS\.md)$'
if test -n "$BASE" && git rev-parse -q --verify "$BASE^{commit}" > /dev/null; then
  changed=$( { git diff --name-only "$BASE" -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u)
  out=$(printf '%s\n' "$changed" | grep -vE "$allowed" | tr '\n' ' ' | sed 's/ *$//')
  test -z "$out" || bad "files outside scope: $out"
  for f in tests/translator tests/switch-host tests/switch; do git diff --quiet "$BASE" -- "$f" || bad "$f changed"; done
else
  bad "base_sha in $T/01-plan.md is not a commit"
fi

if test "$fail" = 0; then echo "ALL CHECKS PASSED"; rm -rf "$L"; else echo "CHECKS FAILED (logs in $L)"; exit 1; fi
