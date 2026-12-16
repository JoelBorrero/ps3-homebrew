#!/usr/bin/env bash
# Checks for ticket 003 (emulator lane spike). Run from anywhere in the repo:
#   PRIVATE_WORDS=<word list> bash .pipeline/003-emulator-lane-spike/checks.sh
# Prints one FAIL line per problem, then ALL CHECKS PASSED or CHECKS FAILED.
# Needs the network (one RPCS3 download, PSL1GHT and one RPCS3 source file from GitHub) and the PS3 SDK at /opt
# (tools/ps3dev-setup.sh). Takes a few minutes: RPCS3 compiles each program before running it.
# Check 7 greps a private word list kept outside the repo, because it names what it looks for. Unset or missing is a
# failure, never a pass. It prints file names only, never the matching text.
# Work happens under /var/tmp: RPCS3 refuses to run from a temporary location like /tmp.
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
REPO=$PWD
T=.pipeline/003-emulator-lane-spike
BASE=$(awk '/^base_sha:/ {print $2; exit}' "$T/01-plan.md")
WORDS=${PRIVATE_WORDS:-}
SHA=ac9b944fb2a3ee8100410792a3331752a4d046d5bae6979061e08dac0895c615
VER=0.0.44-20772-5a561078
COMMIT=5a56107830e2331ec1907661adea9be0ec016ac5
L=$(mktemp -d /var/tmp/checks003.XXXXXX)
export TMPDIR="$L/tmp"
fail=0
bad() { echo "FAIL: $*"; fail=1; }
section() { awk -v h="## $1" '$0 == h {s=1; next} /^## / {s=0} s' docs/rpcs3.md 2> /dev/null; }
listing() { (cd "$1" 2> /dev/null && find . | sort); }
mkdir -p "$TMPDIR" "$L/rec" "$L/aptE" "$L/badcurl" "$L/failcurl" "$L/notinst" "$L/fakeuname" "$L/fake" "$L/t" "$L/t2" \
  "$L/empty" "$L/p2" "$L/p2b" "$L/p4/rpcs3" "$L/p5/rpcs3" "$L/with space"

# 1. New files exist and are not empty; the scripts parse
for f in tools/rpcs3-setup.sh tools/rpcs3-run.sh tools/ps3-emulator-lane.sh docs/rpcs3.md \
  tests/ps3-emulator/lane_selftest/Makefile tests/ps3-emulator/lane_selftest/source/main.c \
  tests/ps3-emulator/lane_selftest.expected; do
  test -s "$f" || bad "missing or empty: $f"
done
for f in tools/rpcs3-setup.sh tools/rpcs3-run.sh tools/ps3-emulator-lane.sh; do
  if test -f "$f"; then bash -n "$f" || bad "$f does not parse"; fi
done

# 2. Setup, in temporary prefixes. Fakes record what they are asked to do.
CALLS="$L/calls"
for t in apt-get sudo curl; do
  printf '#!/bin/sh\necho "%s $*" >> "%s"\nexit 0\n' "$t" "$CALLS" > "$L/rec/$t"
done
printf '#!/bin/sh\necho "apt-get $*" >> "%s"\ncase "$1" in update) echo "E: Failed to fetch, test" ;; esac\nexit 0\n' "$CALLS" > "$L/aptE/apt-get"
cat > "$L/badcurl/curl" << EOF
#!/bin/sh
echo "curl \$*" >> "$CALLS"
while [ \$# -gt 0 ]; do [ "\$1" = -o ] && { echo 'not rpcs3' > "\$2"; shift; }; shift; done
exit 0
EOF
printf '#!/bin/sh\necho "curl $*" >> "%s"\nexit 22\n' "$CALLS" > "$L/failcurl/curl"
printf '#!/bin/sh\necho "unknown ok not-installed"\nexit 0\n' > "$L/notinst/dpkg-query"
cat > "$L/fakeuname/uname" << 'EOF'
#!/bin/sh
case "$*" in
  -m | --machine | -p | --processor | -i | --hardware-platform) echo aarch64 ;;
  '' | -s | --kernel-name) echo Linux ;;
  *) echo 'Linux aarch64' ;;
esac
EOF
chmod +x "$L"/rec/* "$L/aptE/apt-get" "$L/badcurl/curl" "$L/failcurl/curl" "$L/notinst/dpkg-query" "$L/fakeuname/uname"
setup() { # $1 log name, $2 prefix, $3 extra PATH (may be empty)
  : > "$CALLS"
  PATH="${3:+$3:}$PATH" RPCS3_PREFIX="$2" bash tools/rpcs3-setup.sh > "$L/$1.log" 2>&1
}
nocurl() { grep -q '^curl' "$CALLS" && bad "$1 called curl"; }
#    a) fresh install, real download and real apt-get: only rpcs3/ in the prefix, with AppRun
setup setup1 "$L/p1" '' || bad "a fresh install failed (log: $L/setup1.log)"
test "$(ls -A "$L/p1" 2> /dev/null)" = rpcs3 || bad "after a fresh install the prefix holds '$(ls -A "$L/p1" 2> /dev/null | tr '\n' ' ')', not only rpcs3"
test -x "$L/p1/rpcs3/AppRun" || bad "a fresh install has no executable rpcs3/AppRun"
#    b) second run: skip line, no curl
setup setup2 "$L/p1" "$L/rec" || bad "a second run failed (log: $L/setup2.log)"
grep -qx 'rpcs3: already installed' "$L/setup2.log" || bad "a second run does not print 'rpcs3: already installed'"
nocurl "a second run"
#    c) libegl1 missing: apt-get update, then apt-get install -y --no-install-recommends libegl1
setup setup3 "$L/p1" "$L/notinst:$L/rec"
u=$(grep -n 'apt-get update' "$CALLS" | head -1 | cut -d: -f1)
i=$(grep -n 'apt-get install' "$CALLS" | grep -- '-y' | grep -- '--no-install-recommends' | grep -w libegl1 | head -1 | cut -d: -f1)
{ test -n "$u" && test -n "$i" && test "$u" -lt "$i"; } \
  || bad "with libegl1 missing, setup does not run apt-get update, then apt-get install -y --no-install-recommends libegl1"
#    d) apt-get update fails: no install, non-zero
setup setup4 "$L/p1" "$L/notinst:$L/aptE:$L/rec" && bad "setup exited 0 after a failed apt-get update"
grep -q 'apt-get install' "$CALLS" && bad "setup ran apt-get install after a failed apt-get update"
#    e) bad checksum and failed download: non-zero, nothing left
setup setup5 "$L/p2" "$L/badcurl:$L/rec" && bad "setup exited 0 with a bad checksum"
grep -q '^curl' "$CALLS" || bad "the bad-checksum run never called curl"
test -z "$(ls -A "$L/p2")" || bad "a bad checksum left files in the prefix: $(ls -A "$L/p2" | tr '\n' ' ')"
setup setup6 "$L/p2b" "$L/failcurl:$L/rec" && bad "setup exited 0 when curl failed"
test -z "$(ls -A "$L/p2b")" || bad "a failed download left files in the prefix: $(ls -A "$L/p2b" | tr '\n' ' ')"
#    f) another machine: non-zero before any download
setup setup7 "$L/p3" "$L/fakeuname:$L/rec" && bad "setup on aarch64 exited 0"
nocurl "setup on aarch64"
test -z "$(ls -A "$L/p3" 2> /dev/null)" || bad "setup on aarch64 left files in the prefix"
grep -qiE 'x86-64|x86_64' "$L/setup7.log" || bad "setup on aarch64 does not name Linux x86-64"
#    g) rpcs3/ with no stamp, or a stamp with another SHA-256: non-zero, names the folder, changes nothing
echo 0000 > "$L/p5/rpcs3/.stamp"
for p in p4 p5; do
  before=$(listing "$L/$p")
  setup "setup-$p" "$L/$p" "$L/rec" && bad "setup exited 0 over $p/rpcs3 (no stamp or another SHA-256)"
  grep -qF "$L/$p/rpcs3" "$L/setup-$p.log" || bad "setup over $p/rpcs3 does not name the folder"
  nocurl "setup over $p/rpcs3"
  test "$before" = "$(listing "$L/$p")" || bad "setup over $p/rpcs3 changed the prefix"
done
#    h) a prefix under TMPDIR: non-zero, no curl, nothing created
setup setup8 "$TMPDIR/pfx" "$L/rec" && bad "setup exited 0 with a prefix under TMPDIR"
nocurl "setup with a prefix under TMPDIR"
test -z "$(ls -A "$TMPDIR/pfx" 2> /dev/null)" || bad "setup with a prefix under TMPDIR left files there"
rm -rf "$TMPDIR/pfx"
#    i) the pin
grep -qF "$SHA" tools/rpcs3-setup.sh || bad "tools/rpcs3-setup.sh does not pin SHA-256 $SHA"
grep -qF "rpcs3-v${VER}_linux64.AppImage" tools/rpcs3-setup.sh || bad "tools/rpcs3-setup.sh does not name build $VER"
grep -q 'sha256sum' tools/rpcs3-setup.sh || bad "tools/rpcs3-setup.sh does not use sha256sum"

# 3. Run script: the real RPCS3 on rsxtest, then fake RPCS3 programs
export RPCS3_PREFIX="$L/p1"
if bash tools/build-sample.sh "$L/w" > "$L/build.log" 2>&1; then
  self=$(awk '/^self: / {print $2}' "$L/build.log")
  RPCS3='' bash tools/rpcs3-run.sh "$self" 20 > "$L/real.log" 2>&1
  tail -n 1 "$L/real.log" | grep -qxE 'rpcs3: (ok|timeout)' || bad "the real RPCS3 on rsxtest.self does not end with ok or timeout (log: $L/real.log)"
else
  bad "tools/build-sample.sh failed (log: $L/build.log)"
fi
printf 'not a real program\n' > "$L/prog.self"
cp "$L/prog.self" "$L/with space/prog.self"
tty_fake() { # $1 name, $2 shell body run after the TTY folder exists
  printf '#!/bin/bash\nmkdir -p "$XDG_CACHE_HOME/rpcs3"\n%s\n' "$2" > "$L/fake/$1"
  chmod +x "$L/fake/$1"
}
tty_fake ok 'printf "first line\nsecond line\n" >> "$XDG_CACHE_HOME/rpcs3/TTY.log"; exit 0'
tty_fake silent 'exit 0'
tty_fake hang 'sleep 30'
tty_fake stubborn "trap '' TERM; while :; do sleep 1; done"
tty_fake seven 'exit 7'
tty_fake nofw 'echo "Reason: Firmware is missing" >&2; exit 134'
tty_fake ttyfw 'echo "Firmware is missing" >> "$XDG_CACHE_HOME/rpcs3/TTY.log"; exit 0'
tty_fake env "cp \"\$XDG_CONFIG_HOME/rpcs3/config.yml\" '$L/seen-config.yml' || exit 9
c=\"\$XDG_CONFIG_HOME/rpcs3/config.yml\"
grep -q 'Exit RPCS3 when process finishes: true' \"\$c\" || exit 9
test \"\$(grep -c 'Renderer: \"Null\"' \"\$c\")\" -ge 2 || exit 9
test \"\$QT_QPA_PLATFORM\" = offscreen || exit 9
test \"\$1\" = --headless || exit 9
case \"\$2\" in /*) ;; *) exit 9 ;; esac
test -f \"\$2\" || exit 9
exit 0"
run() { # $1 fake, $2 log, rest: arguments
  local f=$1 log=$2; shift 2
  RPCS3="$L/fake/$f" bash tools/rpcs3-run.sh "$@" > "$L/$log.log" 2>&1
}
last() { tail -n 1 "$L/$1.log"; }
tty() { awk '/^--- TTY ---$/ {s=1; next} /^--- end TTY ---$/ {s=0} s' "$L/$1.log"; }
run ok ok "$L/prog.self" || bad "a fake RPCS3 that exits 0 gives a non-zero exit (log: $L/ok.log)"
printf 'first line\nsecond line\n' | cmp -s - <(tty ok) || bad "the TTY lines are not exactly 'first line', 'second line' between the markers"
test "$(last ok)" = 'rpcs3: ok' || bad "a fake RPCS3 that exits 0 does not end with 'rpcs3: ok'"
run silent silent "$L/prog.self" || bad "a fake RPCS3 with no TTY output gives a non-zero exit"
grep -qx -- '--- TTY ---' "$L/silent.log" && grep -qx -- '--- end TTY ---' "$L/silent.log" && test -z "$(tty silent)" \
  || bad "a fake RPCS3 with no TTY output does not give empty markers"
test "$(last silent)" = 'rpcs3: ok' || bad "a fake RPCS3 with no TTY output does not end with 'rpcs3: ok'"
for f in hang stubborn; do
  run "$f" "$f" "$L/prog.self" 2
  rc=$?
  test "$rc" = 124 || bad "the $f fake RPCS3 gives exit $rc, not 124"
  test "$(last "$f")" = 'rpcs3: timeout' || bad "the $f fake RPCS3 does not end with 'rpcs3: timeout'"
done
run seven seven "$L/prog.self"
rc=$?
test "$rc" = 7 || bad "a fake RPCS3 that exits 7 gives exit $rc"
test "$(last seven)" = 'rpcs3: failed (exit 7)' || bad "a fake RPCS3 that exits 7 does not end with 'rpcs3: failed (exit 7)'"
run nofw nofw "$L/prog.self"
rc=$?
test "$rc" = 3 || bad "a fake RPCS3 with missing firmware gives exit $rc, not 3"
test "$(last nofw)" = 'rpcs3: firmware missing' || bad "a fake RPCS3 with missing firmware does not end with 'rpcs3: firmware missing'"
run ttyfw ttyfw "$L/prog.self" || bad "guest TTY text 'Firmware is missing' made the run fail"
test "$(last ttyfw)" = 'rpcs3: ok' || bad "guest TTY text 'Firmware is missing' changed the result"
run env env "$L/prog.self"
rc=$?
test "$rc" = 0 || bad "the config, environment or arguments RPCS3 gets are not as planned (exit $rc; log: $L/env.log)"
if curl -fsSL -o "$L/sys_prx.cpp" "https://raw.githubusercontent.com/RPCS3/rpcs3/$COMMIT/rpcs3/Emu/Cell/lv2/sys_prx.cpp"; then
  awk '/g_prx_list$/ {s=1} s && /^};/ {s=0} s' "$L/sys_prx.cpp" | grep -oE '\{ *"[^"]+", *0 *\}' \
    | sed -E 's/\{ *"([^"]+)".*/\1/' | sort > "$L/want-hle"
  sed -nE 's/^ *- *"?([^":]+):hle"?$/\1/p' "$L/seen-config.yml" 2> /dev/null | sort > "$L/got-hle"
  test "$(wc -l < "$L/want-hle")" = 76 || bad "expected 76 value-0 entries upstream, found $(wc -l < "$L/want-hle")"
  cmp -s "$L/want-hle" "$L/got-hle" || bad "the config's HLE list differs from RPCS3's g_prx_list at $COMMIT ($L/want-hle, $L/got-hle)"
else
  bad "could not fetch sys_prx.cpp at $COMMIT"
fi
run ok space "$L/with space/prog.self" || bad "a program path with a space fails (log: $L/space.log)"
RPCS3='' RPCS3_PREFIX="$L/none" bash tools/rpcs3-run.sh "$L/prog.self" > "$L/norpcs3.log" 2>&1
rc=$?
test "$rc" = 2 || bad "with no RPCS3 the run script exited $rc, not 2"
grep -qF tools/rpcs3-setup.sh "$L/norpcs3.log" || bad "with no RPCS3 the run script does not name tools/rpcs3-setup.sh"
run ok noprog "$L/missing.self"
rc=$?
test "$rc" = 2 || bad "with a missing program the run script exited $rc, not 2"

# 4. The lane, with the real RPCS3
if bash tools/ps3-emulator-lane.sh > "$L/lane1.log" 2>&1; then
  tail -n 1 "$L/lane1.log" | grep -qx 'ps3-emulator lane: 1 passed, 0 failed' || bad "the lane does not end with 'ps3-emulator lane: 1 passed, 0 failed'"
else
  bad "the lane failed (log: $L/lane1.log)"
fi
bash tools/ps3-emulator-lane.sh > "$L/lane2.log" 2>&1
cmp -s "$L/lane1.log" "$L/lane2.log" || bad "the lane's output differs between two runs"
test -z "$(ls -A "$TMPDIR")" || bad "the lane left files in TMPDIR: $(ls -A "$TMPDIR" | tr '\n' ' ')"
grep -qE 'sysProcessExit\( *0 *\)' tests/ps3-emulator/lane_selftest/source/main.c || bad "the self-test does not call sysProcessExit(0)"
mk() { # $1 folder, $2 main.c body (empty: copy the self-test's), $3 expected text (empty: none)
  rm -rf "$1"; mkdir -p "$1/source"
  cp tests/ps3-emulator/lane_selftest/Makefile "$1/"
  if test -n "$2"; then printf '%s\n' "$2" > "$1/source/main.c"; else cp tests/ps3-emulator/lane_selftest/source/main.c "$1/source/"; fi
  test -n "$3" && printf '%s\n' "$3" > "$1.expected"
  return 0
}
lanefail() { # $1 test folder, $2 reason, rest: env
  local f=$1 r=$2; shift 2
  env "$@" bash tools/ps3-emulator-lane.sh "$f" > "$L/lanebad.log" 2>&1 && bad "the lane exited 0 for $(basename "$f")"
  grep -qE "^FAIL .*\($r\)" "$L/lanebad.log" || bad "the lane does not print 'FAIL ... ($r)' for $(basename "$f") (log: $L/lanebad-$(basename "$f").log)"
  cp "$L/lanebad.log" "$L/lanebad-$(basename "$f").log"
}
mk "$L/t/differs" '' 'not what it prints'
lanefail "$L/t/differs" output
grep -q '^[-+]' "$L/lanebad-differs.log" || bad "a test with different output shows no diff"
mk "$L/t/broken" 'int main(void) { return 0 }' 'x'
lanefail "$L/t/broken" build
mk "$L/t/noexit" '#include <stdio.h>
int main(void) { printf("noexit: up\n"); fflush(stdout); for (;;) { } }' 'noexit: up'
lanefail "$L/t/noexit" timeout PS3_TIMEOUT=20
lanefail "$L/t/nothere" missing
mk "$L/t2/noexp" '' ''
lanefail "$L/t2/noexp" 'no expected file'
PS3_TESTS_DIR="$L/empty" bash tools/ps3-emulator-lane.sh > /dev/null 2>&1 && bad "the lane exited 0 with no tests"
unset RPCS3_PREFIX

# 5. docs/rpcs3.md
for h in Result Evidence 'How the lane works' Limits 'Checklist for the Mac' 'Linux setup' 'Updating RPCS3'; do
  grep -qx "## $h" docs/rpcs3.md 2> /dev/null || bad "docs/rpcs3.md has no '## $h'"
done
grep -qF "$SHA" docs/rpcs3.md 2> /dev/null || bad "docs/rpcs3.md does not give the SHA-256"
grep -qF "$VER" docs/rpcs3.md 2> /dev/null || bad "docs/rpcs3.md does not give build $VER"
section Evidence | grep -qF 'Firmware is missing' || bad "docs/rpcs3.md: Evidence does not quote 'Firmware is missing'"
section Evidence | grep -qF 'lane_selftest: done' || bad "docs/rpcs3.md: Evidence does not show the self-test's TTY"
section 'Checklist for the Mac' | grep -qE '^1\. ' || bad "docs/rpcs3.md: Checklist for the Mac is not a numbered list"
hits=$(grep -rliE 'https?://[^ )>]*(sony|playstation)' docs/rpcs3.md tools/rpcs3-setup.sh tools/rpcs3-run.sh \
  tools/ps3-emulator-lane.sh tests/ps3-emulator 2> /dev/null | tr '\n' ' ')
test -z "$hits" || bad "a URL on a Sony or PlayStation host in: $hits"

# 6. AGENTS.md and the licence row
row=$(grep -E '^\| PS3 emulator \|' AGENTS.md)
printf '%s\n' "$row" | grep -qF '`bash tools/ps3-emulator-lane.sh`' || bad "AGENTS.md: the PS3 emulator row lacks the lane command"
printf '%s\n' "$row" | grep -qF 'set by 003' && bad "AGENTS.md: the PS3 emulator row still says 'set by 003'"
grep -qF docs/rpcs3.md AGENTS.md || bad "AGENTS.md does not name docs/rpcs3.md"
awk '/^## Toolchain$/ {t=1; next} /^## / {t=0} t && NF' AGENTS.md > "$L/toolchain"
grep -qF tools/rpcs3-setup.sh "$L/toolchain" || bad "AGENTS.md Toolchain section does not name tools/rpcs3-setup.sh"
test "$(wc -l < "$L/toolchain")" -le 5 || bad "AGENTS.md Toolchain section has more than 5 lines"
grep -E '^\|' docs/third-party.md | grep -i rpcs3 | grep -F 'GPL-2.0' | grep -qiF 'not in the repo' \
  || bad "docs/third-party.md has no RPCS3 row with GPL-2.0 and 'not in the repo'"

# 7. No personal data or email address (file names only); no binaries, firmware or build output in the repo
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
    *.o | *.a | *.so | *.elf | *.self | *.pkg | *.gz | *.tgz | *.AppImage | *.PUP | *.pup | */build/* | build/*) out="$out $f"; continue ;;
  esac
  test "$(head -c 4 "$f" | od -An -tx1 | tr -d ' \n')" = 7f454c46 && out="$out $f"
done < <( { git ls-files; git ls-files --others --exclude-standard; } | sort -u)
test -z "$out" || bad "binaries, firmware or build output in the repo:$out"

# 8. Only files in scope changed since base_sha (this ticket's folder excluded)
allowed='^(tools/(rpcs3-setup|rpcs3-run|ps3-emulator-lane)\.sh|docs/(rpcs3|third-party)\.md|AGENTS\.md|tests/ps3-emulator/(lane_selftest/Makefile|lane_selftest/source/main\.c|lane_selftest\.expected))$'
if test -n "$BASE" && git rev-parse -q --verify "$BASE^{commit}" > /dev/null; then
  changed=$( { git diff --name-only "$BASE" -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u)
  out=$(printf '%s\n' "$changed" | grep -vE "$allowed" | tr '\n' ' ' | sed 's/ *$//')
  test -z "$out" || bad "files outside scope: $out"
else
  bad "base_sha in $T/01-plan.md is not a commit"
fi

cd "$REPO" || true
if test "$fail" = 0; then echo "ALL CHECKS PASSED"; rm -rf "$L"; else echo "CHECKS FAILED (logs in $L)"; exit 1; fi
