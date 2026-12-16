#!/usr/bin/env bash
# Checks for ticket 003 (emulator lane spike). Run from anywhere in the repo:
#   PRIVATE_WORDS=<word list> bash .pipeline/003-emulator-lane-spike/checks.sh
# Prints one FAIL line per problem, then ALL CHECKS PASSED or CHECKS FAILED.
# Needs the network (one RPCS3 download, one PSL1GHT fetch) and the PS3 SDK at /opt (tools/ps3dev-setup.sh).
# Check 6 greps a private word list kept outside the repo, because it names what it looks for. Unset or missing is a
# failure, never a pass. It prints file names only, never the matching text.
# Work happens under /var/tmp, because RPCS3 refuses to run with its config in a temporary location like /tmp.
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
T=.pipeline/003-emulator-lane-spike
BASE=$(awk '/^base_sha:/ {print $2; exit}' "$T/01-plan.md")
WORDS=${PRIVATE_WORDS:-}
SHA=ac9b944fb2a3ee8100410792a3331752a4d046d5bae6979061e08dac0895c615
VER=0.0.44-20772-5a561078
L=$(mktemp -d /var/tmp/checks003.XXXXXX)
fail=0
bad() { echo "FAIL: $*"; fail=1; }
section() { awk -v h="## $1" '$0 == h {s=1; next} /^## / {s=0} s' docs/rpcs3.md 2> /dev/null; }
mkdir -p "$L/rec" "$L/badcurl" "$L/notinst" "$L/fakeuname" "$L/fake" "$L/home" "$L/p2" "$L/p4/rpcs3"

# 1. New files exist and are not empty; the scripts parse
for f in tools/rpcs3-setup.sh tools/rpcs3-run.sh docs/rpcs3.md; do
  test -s "$f" || bad "missing or empty: $f"
done
for f in tools/rpcs3-setup.sh tools/rpcs3-run.sh; do
  if test -f "$f"; then bash -n "$f" || bad "$f does not parse"; fi
done

# 2. Setup, in temporary prefixes. apt-get and sudo are always recording fakes.
CALLS="$L/calls"
for t in apt-get sudo curl; do
  printf '#!/bin/sh\necho "%s $*" >> "%s"\nexit 0\n' "$t" "$CALLS" > "$L/rec/$t"
done
cp "$L/rec/apt-get" "$L/rec/sudo" "$L/badcurl/"
cat > "$L/badcurl/curl" << EOF
#!/bin/sh
echo "curl \$*" >> "$CALLS"
while [ \$# -gt 0 ]; do [ "\$1" = -o ] && { echo 'not rpcs3' > "\$2"; shift; }; shift; done
exit 0
EOF
printf '#!/bin/sh\nexit 1\n' > "$L/notinst/dpkg-query"
cat > "$L/fakeuname/uname" << 'EOF'
#!/bin/sh
case "$*" in
  -m | --machine | -p | --processor | -i | --hardware-platform) echo aarch64 ;;
  '' | -s | --kernel-name) echo Linux ;;
  *) echo 'Linux aarch64' ;;
esac
EOF
chmod +x "$L"/rec/* "$L"/badcurl/* "$L/notinst/dpkg-query" "$L/fakeuname/uname"
#    a) fresh install (the real download): only rpcs3/ in the prefix, with AppRun
: > "$CALLS"
mkdir -p "$L/rec-nocurl" && cp "$L/rec/apt-get" "$L/rec/sudo" "$L/rec-nocurl/"
PATH="$L/rec-nocurl:$PATH" RPCS3_PREFIX="$L/p1" bash tools/rpcs3-setup.sh > "$L/setup1.log" 2>&1 \
  || bad "a fresh install failed (log: $L/setup1.log)"
test "$(ls -A "$L/p1" 2> /dev/null)" = rpcs3 || bad "after a fresh install the prefix holds '$(ls -A "$L/p1" 2> /dev/null | tr '\n' ' ')', not only rpcs3/"
test -x "$L/p1/rpcs3/AppRun" || bad "a fresh install has no executable rpcs3/AppRun"
#    b) second run: skip line, no curl
: > "$CALLS"
PATH="$L/rec:$PATH" RPCS3_PREFIX="$L/p1" bash tools/rpcs3-setup.sh > "$L/setup2.log" 2>&1 || bad "a second run failed (log: $L/setup2.log)"
grep -qx 'rpcs3: already installed' "$L/setup2.log" || bad "a second run does not print 'rpcs3: already installed'"
grep -q '^curl' "$CALLS" && bad "a second run called curl"
#    c) libegl1 missing: apt-get update, then apt-get install -y --no-install-recommends libegl1
: > "$CALLS"
PATH="$L/notinst:$L/rec:$PATH" RPCS3_PREFIX="$L/p1" bash tools/rpcs3-setup.sh > "$L/setup3.log" 2>&1
u=$(grep -n 'apt-get update' "$CALLS" | head -1 | cut -d: -f1)
i=$(grep -n 'apt-get install' "$CALLS" | grep -- '-y' | grep -- '--no-install-recommends' | grep -w libegl1 | head -1 | cut -d: -f1)
if ! { test -n "$u" && test -n "$i" && test "$u" -lt "$i"; }; then
  bad "with libegl1 missing, setup does not run apt-get update, then apt-get install -y --no-install-recommends libegl1"
fi
#    d) bad checksum: fails, prefix stays empty
: > "$CALLS"
PATH="$L/badcurl:$PATH" RPCS3_PREFIX="$L/p2" bash tools/rpcs3-setup.sh > "$L/setup4.log" 2>&1 && bad "setup exited 0 with a bad checksum"
grep -q '^curl' "$CALLS" || bad "the bad-checksum run never called curl"
test -z "$(ls -A "$L/p2")" || bad "a bad checksum left files in the prefix: $(ls -A "$L/p2" | tr '\n' ' ')"
#    e) another machine: fails before any download, installs nothing
: > "$CALLS"
PATH="$L/fakeuname:$L/rec:$PATH" RPCS3_PREFIX="$L/p3" bash tools/rpcs3-setup.sh > "$L/setup5.log" 2>&1 && bad "setup on aarch64 exited 0"
grep -q '^curl' "$CALLS" && bad "setup on aarch64 called curl"
test -z "$(ls -A "$L/p3" 2> /dev/null)" || bad "setup on aarch64 left files in the prefix"
grep -qiE 'x86-64|x86_64' "$L/setup5.log" || bad "setup on aarch64 does not name Linux x86-64"
#    f) an rpcs3/ folder with no stamp: fails, names the folder, no curl
: > "$CALLS"
PATH="$L/rec:$PATH" RPCS3_PREFIX="$L/p4" bash tools/rpcs3-setup.sh > "$L/setup6.log" 2>&1 && bad "setup exited 0 over an rpcs3/ folder with no stamp"
grep -qF "$L/p4/rpcs3" "$L/setup6.log" || bad "setup over an rpcs3/ folder with no stamp does not name the folder"
grep -q '^curl' "$CALLS" && bad "setup over an rpcs3/ folder with no stamp called curl"
#    g) the pin
grep -qF "$SHA" tools/rpcs3-setup.sh || bad "tools/rpcs3-setup.sh does not pin SHA-256 $SHA"
grep -qF "rpcs3-v${VER}_linux64.AppImage" tools/rpcs3-setup.sh || bad "tools/rpcs3-setup.sh does not name build $VER"
grep -q 'sha256sum' tools/rpcs3-setup.sh || bad "tools/rpcs3-setup.sh does not use sha256sum"

# 3. Run script: the real RPCS3 without firmware, then fake RPCS3 programs
if bash tools/build-sample.sh "$L/w" > "$L/build.log" 2>&1; then
  elf=$(awk '/^elf: / {print $2}' "$L/build.log")
  HOME="$L/home" XDG_CACHE_HOME='' XDG_CONFIG_HOME='' RPCS3='' RPCS3_TTY_LOG='' RPCS3_PREFIX="$L/p1" \
    bash tools/rpcs3-run.sh "$elf" > "$L/real.log" 2>&1
  rc=$?
  test "$rc" = 3 || bad "the real RPCS3 without firmware exited $rc, not 3 (log: $L/real.log)"
  tail -n 1 "$L/real.log" | grep -qx 'rpcs3: firmware missing' || bad "the real RPCS3 without firmware does not end with 'rpcs3: firmware missing'"
else
  bad "tools/build-sample.sh failed (log: $L/build.log)"
fi
printf 'not a real program\n' > "$L/prog.elf"
export RPCS3_TTY_LOG="$L/tty.log"
printf '#!/bin/sh\necho "first line" >> "$RPCS3_TTY_LOG"\necho "second line" >> "$RPCS3_TTY_LOG"\nexit 0\n' > "$L/fake/ok"
printf '#!/bin/sh\nsleep 30\n' > "$L/fake/hang"
printf '#!/bin/sh\nexit 7\n' > "$L/fake/seven"
chmod +x "$L"/fake/*
echo 'old line' > "$RPCS3_TTY_LOG"
RPCS3="$L/fake/ok" bash tools/rpcs3-run.sh "$L/prog.elf" > "$L/ok.log" 2>&1 || bad "a fake RPCS3 that exits 0 gives a non-zero exit (log: $L/ok.log)"
awk '/^--- TTY ---$/ {s=1; next} /^--- end TTY ---$/ {s=0} s' "$L/ok.log" > "$L/ok.tty"
printf 'first line\nsecond line\n' | cmp -s - "$L/ok.tty" || bad "the TTY lines of this run are not exactly 'first line', 'second line' between the markers"
tail -n 1 "$L/ok.log" | grep -qx 'rpcs3: ok' || bad "a fake RPCS3 that exits 0 does not end with 'rpcs3: ok'"
RPCS3="$L/fake/hang" bash tools/rpcs3-run.sh "$L/prog.elf" 2 > "$L/hang.log" 2>&1
rc=$?
test "$rc" = 124 || bad "a hanging fake RPCS3 exited $rc, not 124"
tail -n 1 "$L/hang.log" | grep -qx 'rpcs3: timeout' || bad "a hanging fake RPCS3 does not end with 'rpcs3: timeout'"
RPCS3="$L/fake/seven" bash tools/rpcs3-run.sh "$L/prog.elf" > "$L/seven.log" 2>&1
rc=$?
test "$rc" = 7 || bad "a fake RPCS3 that exits 7 gives exit $rc"
tail -n 1 "$L/seven.log" | grep -qx 'rpcs3: failed (exit 7)' || bad "a fake RPCS3 that exits 7 does not end with 'rpcs3: failed (exit 7)'"
unset RPCS3_TTY_LOG
RPCS3='' RPCS3_PREFIX="$L/none" bash tools/rpcs3-run.sh "$L/prog.elf" > "$L/norpcs3.log" 2>&1
rc=$?
test "$rc" = 2 || bad "with no RPCS3 the run script exited $rc, not 2"
grep -qF tools/rpcs3-setup.sh "$L/norpcs3.log" || bad "with no RPCS3 the run script does not name tools/rpcs3-setup.sh"
RPCS3="$L/fake/ok" bash tools/rpcs3-run.sh "$L/missing.elf" > /dev/null 2>&1
rc=$?
test "$rc" = 2 || bad "with a missing program the run script exited $rc, not 2"

# 4. docs/rpcs3.md
for h in Result Evidence 'Checklist for the Mac' 'Headless from a session on the Mac' 'Linux setup' 'Updating RPCS3'; do
  grep -qx "## $h" docs/rpcs3.md 2> /dev/null || bad "docs/rpcs3.md has no '## $h'"
done
grep -qF "$SHA" docs/rpcs3.md 2> /dev/null || bad "docs/rpcs3.md does not give the SHA-256"
grep -qF "$VER" docs/rpcs3.md 2> /dev/null || bad "docs/rpcs3.md does not give build $VER"
section Evidence | grep -qF 'Firmware is missing' || bad "docs/rpcs3.md: Evidence does not quote 'Firmware is missing'"
section 'Checklist for the Mac' | grep -qE '^1\. ' || bad "docs/rpcs3.md: Checklist for the Mac is not a numbered list"
section 'Headless from a session on the Mac' | grep -qF 'tools/rpcs3-run.sh' || bad "docs/rpcs3.md: the headless section does not give tools/rpcs3-run.sh"
section 'Headless from a session on the Mac' | grep -qi 'unverified' || bad "docs/rpcs3.md: the headless section is not marked unverified"
hits=$(grep -liE 'https?://[^ )>]*(sony|playstation)' docs/rpcs3.md tools/rpcs3-setup.sh tools/rpcs3-run.sh 2> /dev/null | tr '\n' ' ')
test -z "$hits" || bad "a URL on a Sony or PlayStation host in: $hits"

# 5. AGENTS.md and the licence row
row=$(grep -E '^\| PS3 emulator \|' AGENTS.md)
printf '%s\n' "$row" | grep -qF '`bash tools/rpcs3-run.sh <program>`' || bad "AGENTS.md: the PS3 emulator row lacks the run command"
printf '%s\n' "$row" | grep -qF 'set by 003' && bad "AGENTS.md: the PS3 emulator row still says 'set by 003'"
grep -qF docs/rpcs3.md AGENTS.md || bad "AGENTS.md does not name docs/rpcs3.md"
test "$(awk '/^## Toolchain$/ {t=1; next} /^## / {t=0} t && NF' AGENTS.md | wc -l)" -le 5 || bad "AGENTS.md Toolchain section has more than 5 lines"
grep -E '^\|' docs/third-party.md | grep -i rpcs3 | grep -F 'GPL-2.0' | grep -qiF 'not in the repo' \
  || bad "docs/third-party.md has no RPCS3 row with GPL-2.0 and 'not in the repo'"

# 6. No personal data or email address (file names only); no binaries, firmware or build output in the repo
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
  case "$f" in *.o | *.a | *.so | *.elf | *.self | *.pkg | *.gz | *.tgz | *.AppImage | *.PUP | *.pup) out="$out $f"; continue ;; esac
  test "$(head -c 4 "$f" | od -An -tx1 | tr -d ' \n')" = 7f454c46 && out="$out $f"
done < <( { git ls-files; git ls-files --others --exclude-standard; } | sort -u)
test -z "$out" || bad "binaries, firmware or build output in the repo:$out"

# 7. Only files in scope changed since base_sha (this ticket's folder excluded)
allowed='^(tools/rpcs3-(setup|run)\.sh|docs/(rpcs3|third-party)\.md|AGENTS\.md)$'
if test -n "$BASE" && git rev-parse -q --verify "$BASE^{commit}" > /dev/null; then
  changed=$( { git diff --name-only "$BASE" -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u)
  out=$(printf '%s\n' "$changed" | grep -vE "$allowed" | tr '\n' ' ' | sed 's/ *$//')
  test -z "$out" || bad "files outside scope: $out"
else
  bad "base_sha in $T/01-plan.md is not a commit"
fi

if test "$fail" = 0; then echo "ALL CHECKS PASSED"; rm -rf "$L"; else echo "CHECKS FAILED (logs in $L)"; exit 1; fi
