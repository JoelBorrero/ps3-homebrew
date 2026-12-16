#!/usr/bin/env bash
# Checks for ticket 002 (PS3 toolchain spike). Run from anywhere in the repo:
#   bash .pipeline/002-ps3-toolchain-spike/checks.sh
# Prints one FAIL line per problem, then ALL CHECKS PASSED or CHECKS FAILED.
# Check 2 downloads about 325 MB the first time it runs. Check 9 uses this session's private word list, kept outside
# the repo because it names what it looks for; a missing list is a failure, never a pass.
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
T=.pipeline/002-ps3-toolchain-spike
WORDS=/tmp/claude-0/s/281676590120/scratchpad/t001/private-words.txt
L=$(mktemp -d)
fail=0
bad() { echo "FAIL: $*"; fail=1; }

# 1. New files exist and are not empty; the scripts parse
for f in tools/ps3dev-setup.sh tools/ps3dev-env.sh tools/build-sample.sh docs/toolchain.md; do
  test -s "$f" || bad "missing or empty: $f"
done
for f in tools/ps3dev-setup.sh tools/ps3dev-env.sh tools/build-sample.sh; do
  if test -f "$f"; then bash -n "$f" || bad "$f does not parse"; fi
done

# 2. Setup runs; a second run works with the network cut off, so it skips every download
if bash tools/ps3dev-setup.sh > "$L/setup1.log" 2>&1; then
  dead=http://127.0.0.1:9
  env HTTPS_PROXY=$dead https_proxy=$dead HTTP_PROXY=$dead http_proxy=$dead \
    bash tools/ps3dev-setup.sh > "$L/setup2.log" 2>&1 || bad "a second setup run needs the network (log: $L/setup2.log)"
else
  bad "setup failed (log: $L/setup1.log)"
fi

# 3. Pinned versions, verified with sha256sum
grep -qF 'nightly-2026-12-16' tools/ps3dev-setup.sh || bad "setup does not pin nightly-2026-12-16"
test "$(grep -oE '\b[0-9a-f]{64}\b' tools/ps3dev-setup.sh | sort -u | wc -l)" -ge 2 || bad "setup does not pin two SHA-256 sums"
grep -qF 'sha256sum' tools/ps3dev-setup.sh || bad "setup does not verify with sha256sum"

# 4. The environment script makes ppu-gcc and cgcomp available
( source tools/ps3dev-env.sh && ppu-gcc --version > /dev/null && command -v cgcomp > /dev/null ) 2> /dev/null \
  || bad "after sourcing tools/ps3dev-env.sh, ppu-gcc does not run or cgcomp is not on PATH"

# 5. rsxtest builds from a fresh directory: PowerPC64 big-endian ELF, .self, .pkg, compiled shaders
W=$(mktemp -d)
if ( source tools/ps3dev-env.sh && bash tools/build-sample.sh "$W" ) > "$L/build.log" 2>&1; then
  d="$W/PSL1GHT/samples/graphics/rsxtest"
  test "$(head -c 6 "$d/rsxtest.elf" 2> /dev/null | od -An -tx1 | tr -d ' \n')" = 7f454c460202 \
    || bad "rsxtest.elf is not a 64-bit big-endian ELF"
  test "$(od -An -tx1 -j18 -N2 "$d/rsxtest.elf" 2> /dev/null | tr -d ' \n')" = 0015 || bad "rsxtest.elf is not PowerPC64"
  test -s "$d/rsxtest.self" || bad "no rsxtest.self"
  test -s "$d/rsxtest.pkg" || bad "no rsxtest.pkg"
  find "$d/build" -name '*.vpo' 2> /dev/null | grep -q . || bad "no compiled vertex shaders (.vpo) under build/"
  find "$d/build" -name '*.fpo' 2> /dev/null | grep -q . || bad "no compiled fragment shaders (.fpo) under build/"
else
  bad "build-sample.sh failed (log: $L/build.log)"
fi
rm -rf "$W"

# 6. docs/toolchain.md: headings, hosts, tag, and type sizes equal to what ppu-gcc reports
for h in Hosts Versions 'Build times' Shaders 'Type sizes' 'Building a sample'; do
  grep -qx "## $h" docs/toolchain.md 2> /dev/null || bad "docs/toolchain.md has no '## $h'"
done
for k in developer.download.nvidia.com release-assets.githubusercontent.com nightly-2026-12-16; do
  grep -qF "$k" docs/toolchain.md 2> /dev/null || bad "docs/toolchain.md does not mention $k"
done
m=$( (source tools/ps3dev-env.sh && ppu-gcc -dM -E - < /dev/null) 2> /dev/null )
P=$(echo "$m" | awk '$2 == "__SIZEOF_POINTER__" {print $3}')
G=$(echo "$m" | awk '$2 == "__SIZEOF_LONG__" {print $3}')
grep -qxF "| pointer | $P bytes |" docs/toolchain.md 2> /dev/null || bad "docs/toolchain.md: pointer row is not '$P bytes'"
grep -qxF "| long | $G bytes |" docs/toolchain.md 2> /dev/null || bad "docs/toolchain.md: long row is not '$G bytes'"
if echo "$m" | grep -qx '#define __BYTE_ORDER__ __ORDER_BIG_ENDIAN__'; then
  grep -qxF '| byte order | big-endian |' docs/toolchain.md 2> /dev/null || bad "docs/toolchain.md: byte order row"
else
  bad "ppu-gcc does not report big-endian"
fi

# 7. Licence rows
for n in ps3dev 'Cg Toolkit' PSL1GHT; do
  grep -qiE "^\| *$n" docs/third-party.md || bad "docs/third-party.md has no row for $n"
done
test "$(grep -ciF 'not in the repo' docs/third-party.md)" -ge 3 || bad "docs/third-party.md rows do not say 'not in the repo'"

# 8. AGENTS.md Toolchain section after Lanes, at most 4 lines, naming both tools; README step 1 pushes with -u
awk '/^## Toolchain$/ {t=1; next} /^## / {t=0} t && NF' AGENTS.md > "$L/toolchain"
grep -qx '## Toolchain' AGENTS.md || bad "AGENTS.md has no '## Toolchain'"
grep -qF 'tools/ps3dev-setup.sh' "$L/toolchain" && grep -qF 'tools/ps3dev-env.sh' "$L/toolchain" \
  || bad "AGENTS.md Toolchain section does not name both tools"
test "$(wc -l < "$L/toolchain")" -le 4 || bad "AGENTS.md Toolchain section has more than 4 lines"
awk '/^## Lanes$/ {l=NR} /^## Toolchain$/ {t=NR} END {exit !(l && t && t > l)}' AGENTS.md \
  || bad "AGENTS.md: '## Toolchain' is not after '## Lanes'"
awk '/^1\. \*\*Plan\*\*/ {p=1} p && /^2\. / {exit} p' .pipeline/README.md | grep -qF 'git push -u origin <branch>' \
  || bad ".pipeline/README.md step 1 does not say to push the branch with -u"

# 9. No personal data or email address; no SDK, Cg, PSL1GHT or build files tracked or waiting to be added
if test -f "$WORDS"; then
  hits=$(grep -rniEf "$WORDS" --exclude-dir=.git .)
  test -z "$hits" || bad "personal data: $hits"
else
  bad "word list $WORDS is not in this session"
fi
hits=$(grep -rnE '[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[a-z]{2,}' --exclude-dir=.git .)
test -z "$hits" || bad "email address: $hits"
out=$( { git ls-files; git ls-files --others --exclude-standard; } | sort -u \
  | grep -iE '\.(elf|self|pkg|vpo|fpo|o|a|so|tgz|gz)$|libcg|(^|/)(ps3dev|psl1ght|cg)/')
test -z "$out" || bad "SDK, Cg, PSL1GHT or build files in the repo: $out"

# 10. Only files in scope changed since base_sha (this ticket's folder excluded)
allowed='^(tools/(ps3dev-setup|ps3dev-env|build-sample)\.sh|docs/(toolchain|third-party)\.md|AGENTS\.md|\.pipeline/README\.md)$'
changed=$( { git diff --name-only 7570b6f -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u)
out=$(printf '%s\n' "$changed" | grep -vE "$allowed" | grep .)
test -z "$out" || bad "files outside scope: $out"

if test "$fail" = 0; then echo "ALL CHECKS PASSED"; rm -rf "$L"; else echo "CHECKS FAILED (logs in $L)"; exit 1; fi
