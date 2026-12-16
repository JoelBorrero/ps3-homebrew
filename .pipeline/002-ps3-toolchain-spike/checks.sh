#!/usr/bin/env bash
# Checks for ticket 002 (PS3 toolchain spike). Run from anywhere in the repo:
#   bash .pipeline/002-ps3-toolchain-spike/checks.sh
# Prints one FAIL line per problem, then ALL CHECKS PASSED or CHECKS FAILED.
# Setup is tested in temporary prefixes, never in /opt; the fresh install downloads about 325 MB per run.
# Check 9 uses this session's private word list, kept outside the repo because it names what it looks for; a missing
# list is a failure, never a pass. It prints file names only, never the matching text.
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
T=.pipeline/002-ps3-toolchain-spike
WORDS=/tmp/claude-0/s/281676590120/scratchpad/t001/private-words.txt
L=$(mktemp -d)
fail=0
bad() { echo "FAIL: $*"; fail=1; }
dead=http://127.0.0.1:9
noproxy() { env HTTPS_PROXY=$dead https_proxy=$dead HTTP_PROXY=$dead http_proxy=$dead "$@"; }
section() { awk -v h="## $1" '$0 == h {s=1; next} /^## / {s=0} s' docs/toolchain.md 2> /dev/null; }
P=$(mktemp -d); Q=$(mktemp -d); R=$(mktemp -d); U=$(mktemp -d); W=$(cd "$(mktemp -d)" && pwd -P)
trap 'rm -rf "$P" "$Q" "$R" "$U" "$W"' EXIT
mkdir -p "$L/tmp" "$L/fakecurl" "$L/fakeuname"
# Runs a command with the env script sourced for prefix $P, from a clean environment.
withenv() { ( unset PS3DEV PSL1GHT LD_LIBRARY_PATH; export PS3DEV_PREFIX=$P; source tools/ps3dev-env.sh && "$@" ); }

# 1. New files exist and are not empty; the scripts parse
for f in tools/ps3dev-setup.sh tools/ps3dev-env.sh tools/build-sample.sh docs/toolchain.md; do
  test -s "$f" || bad "missing or empty: $f"
done
for f in tools/ps3dev-setup.sh tools/ps3dev-env.sh tools/build-sample.sh; do
  if test -f "$f"; then bash -n "$f" || bad "$f does not parse"; fi
done

# 2. Setup in temporary prefixes
#    a) fresh install: tools in place, the prefix holds only cg and ps3dev, nothing left in TMPDIR
if TMPDIR="$L/tmp" PS3DEV_PREFIX=$P bash tools/ps3dev-setup.sh > "$L/setup1.log" 2>&1; then
  test -x "$P/ps3dev/ppu/bin/ppu-gcc" || bad "fresh install has no ps3dev/ppu/bin/ppu-gcc"
  test -f "$P/cg/usr/lib64/libCg.so" || bad "fresh install has no cg/usr/lib64/libCg.so"
  test "$(ls -A "$P" | sort | tr '\n' ' ')" = "cg ps3dev " || bad "the prefix holds more than cg and ps3dev: $(ls -A "$P" | tr '\n' ' ')"
  test -z "$(ls -A "$L/tmp")" || bad "setup left files in TMPDIR"
  #  b) a second run makes no network request and says it skipped both parts
  noproxy env PS3DEV_PREFIX=$P bash tools/ps3dev-setup.sh > "$L/setup2.log" 2>&1 \
    || bad "a second run needs the network (log: $L/setup2.log)"
  { grep -q 'ps3dev: already installed' "$L/setup2.log" && grep -q 'cg: already installed' "$L/setup2.log"; } \
    || bad "a second run does not print both 'already installed' lines"
else
  bad "fresh install failed (log: $L/setup1.log)"
fi
#    c) no network: fails and installs nothing
noproxy env PS3DEV_PREFIX=$Q bash tools/ps3dev-setup.sh > "$L/setup3.log" 2>&1 && bad "setup with no network exited 0"
test -z "$(ls -A "$Q")" || bad "setup with no network left files in its prefix"
#    d) bad checksum (a fake curl writes junk): fails and installs nothing
cat > "$L/fakecurl/curl" << 'EOF'
#!/bin/sh
out=
while [ $# -gt 0 ]; do
  case "$1" in -o) out=$2; shift ;; esac
  shift
done
if [ -n "$out" ]; then echo corrupt > "$out"; else echo corrupt; fi
EOF
chmod +x "$L/fakecurl/curl"
PATH="$L/fakecurl:$PATH" PS3DEV_PREFIX=$R bash tools/ps3dev-setup.sh > "$L/setup4.log" 2>&1 && bad "setup with a bad checksum exited 0"
test -z "$(ls -A "$R")" || bad "setup with a bad checksum left files in its prefix"
#    e) another host (a fake uname says aarch64), network cut off: the guard comes first, names Linux x86-64,
#       and nothing is installed
cat > "$L/fakeuname/uname" << 'EOF'
#!/bin/sh
case "$*" in
  -m | --machine | -p | --processor | -i | --hardware-platform) echo aarch64 ;;
  '' | -s | --kernel-name) echo Linux ;;
  *) echo 'Linux aarch64' ;;
esac
EOF
chmod +x "$L/fakeuname/uname"
noproxy env PATH="$L/fakeuname:$PATH" PS3DEV_PREFIX=$U bash tools/ps3dev-setup.sh > "$L/setup5.log" 2>&1 \
  && bad "setup on another host exited 0"
grep -qiE 'x86-64|x86_64' "$L/setup5.log" || bad "setup on another host does not name Linux x86-64 before any download"
test -z "$(ls -A "$U")" || bad "setup on another host left files in its prefix"

# 3. Pinned versions, verified with sha256sum
grep -qF 'nightly-2026-12-16' tools/ps3dev-setup.sh 2> /dev/null || bad "setup does not pin nightly-2026-12-16"
test "$(grep -oE '\b[0-9a-f]{64}\b' tools/ps3dev-setup.sh 2> /dev/null | sort -u | wc -l)" -ge 2 || bad "setup does not pin two SHA-256 sums"
grep -qF 'sha256sum' tools/ps3dev-setup.sh 2> /dev/null || bad "setup does not verify with sha256sum"

# 4. From a clean environment and under set -u, the env script sets PS3DEV and PSL1GHT to the prefix's ps3dev/,
#    makes ppu-gcc run and puts cgcomp on PATH
withenv bash -uc 'test "$PS3DEV" = "$PS3DEV_PREFIX/ps3dev" && test "$PSL1GHT" = "$PS3DEV"' > /dev/null 2>&1 \
  || bad "tools/ps3dev-env.sh does not set PS3DEV and PSL1GHT to \$PS3DEV_PREFIX/ps3dev"
( unset PS3DEV PSL1GHT LD_LIBRARY_PATH; set -u; export PS3DEV_PREFIX=$P; source tools/ps3dev-env.sh \
  && ppu-gcc --version && command -v cgcomp ) > /dev/null 2>&1 \
  || bad "under set -u, tools/ps3dev-env.sh does not make ppu-gcc run and cgcomp available"

# 5. rsxtest builds in a fresh folder; a second run on the same folder works
magic() { head -c "$2" "$1" 2> /dev/null | od -An -tx1 | tr -d ' \n'; }
if withenv bash tools/build-sample.sh "$W" > "$L/build1.log" 2>&1; then
  d="$W/PSL1GHT/samples/graphics/rsxtest"
  test "$(magic "$d/rsxtest.elf" 6)" = 7f454c460202 || bad "rsxtest.elf is not a 64-bit big-endian ELF"
  test "$(od -An -tx1 -j18 -N2 "$d/rsxtest.elf" 2> /dev/null | tr -d ' \n')" = 0015 || bad "rsxtest.elf is not PowerPC64"
  test "$(magic "$d/rsxtest.self" 4)" = 53434500 || bad "rsxtest.self does not start with the SELF magic"
  test "$(magic "$d/rsxtest.pkg" 4)" = 7f504b47 || bad "rsxtest.pkg does not start with the PKG magic"
  find "$d/build" -name '*.vpo' -size +0c 2> /dev/null | grep -q . || bad "no non-empty .vpo under build/"
  find "$d/build" -name '*.fpo' -size +0c 2> /dev/null | grep -q . || bad "no non-empty .fpo under build/"
  grep -qE '^elapsed: [0-9]+ s$' "$L/build1.log" || bad "build-sample.sh does not print 'elapsed: <n> s'"
  for x in elf self pkg; do
    grep -qxF "$x: $d/rsxtest.$x" "$L/build1.log" || bad "build-sample.sh does not print '$x: $d/rsxtest.$x'"
  done
  withenv bash tools/build-sample.sh "$W" > "$L/build2.log" 2>&1 \
    || bad "a second build-sample.sh run on the same folder failed (log: $L/build2.log)"
else
  bad "build-sample.sh failed (log: $L/build1.log)"
fi

# 6. docs/toolchain.md matches the scripts and the compiler
for h in Hosts Versions 'Build times' Shaders 'Type sizes' 'Building a sample'; do
  grep -qx "## $h" docs/toolchain.md 2> /dev/null || bad "docs/toolchain.md has no '## $h'"
done
for k in github.com release-assets.githubusercontent.com developer.download.nvidia.com; do
  section Hosts | grep -E '^\|' | grep -qF "$k" || bad "docs/toolchain.md: no Hosts table row for $k"
done
section Hosts | grep -qF D14 || bad "docs/toolchain.md: the Hosts section does not cite D14"
section Versions | grep -qF 'nightly-2026-12-16' || bad "docs/toolchain.md: Versions does not give the tag"
for s in $(grep -oE '\b[0-9a-f]{64}\b' tools/ps3dev-setup.sh 2> /dev/null | sort -u); do
  section Versions | grep -qF "$s" || bad "docs/toolchain.md: Versions does not give the setup script's sum $s"
done
c=$(grep -oE '\b[0-9a-f]{40}\b' tools/build-sample.sh 2> /dev/null | sort -u)
test "$(printf '%s' "$c" | grep -c .)" = 1 || bad "build-sample.sh does not pin exactly one 40-character commit"
test -n "$c" && { section Versions | grep -qF "$c" || bad "docs/toolchain.md: Versions does not give the PSL1GHT commit"; }
V=$(withenv sh -c 'ppu-gcc -dumpfullversion 2> /dev/null || ppu-gcc -dumpversion' 2> /dev/null)
test -n "$V" && section Versions | grep -qF "$V" || bad "docs/toolchain.md: Versions does not give the ppu-gcc version (${V:-unknown})"
section 'Type sizes' | grep -qxF '| Type | ppu-gcc |' || bad "docs/toolchain.md: no '| Type | ppu-gcc |' table under Type sizes"
m=$(withenv sh -c 'ppu-gcc -x c -dM -E - < /dev/null' 2> /dev/null)
if test -n "$m"; then
  for pair in 'pointer:__SIZEOF_POINTER__' 'long:__SIZEOF_LONG__' 'int:__SIZEOF_INT__' \
    'long long:__SIZEOF_LONG_LONG__' 'size_t:__SIZEOF_SIZE_T__'; do
    t=${pair%%:*}; n=$(echo "$m" | awk -v k="${pair#*:}" '$2 == k {print $3}')
    if test -z "$n"; then bad "ppu-gcc does not report ${pair#*:}"; continue; fi
    section 'Type sizes' | grep -qxF "| $t | $n bytes |" || bad "docs/toolchain.md: the '$t' row is not '| $t | $n bytes |'"
  done
  if echo "$m" | grep -qx '#define __BYTE_ORDER__ __ORDER_BIG_ENDIAN__'; then
    section 'Type sizes' | grep -qxF '| byte order | big-endian |' || bad "docs/toolchain.md: no '| byte order | big-endian |' row"
  else
    bad "ppu-gcc does not report big-endian"
  fi
else
  bad "ppu-gcc -dM -E failed"
fi

# 7. Licence rows
for n in ps3dev 'Cg Toolkit' PSL1GHT; do
  grep -qiE "^\| *$n" docs/third-party.md || bad "docs/third-party.md has no row for $n"
done
test "$(grep -ciF 'not in the repo' docs/third-party.md)" -ge 3 || bad "docs/third-party.md rows do not say 'not in the repo'"
grep -qF 'No entries yet' docs/third-party.md && bad "docs/third-party.md still says 'No entries yet'"

# 8. AGENTS.md Toolchain section; README step 1 pushes with -u
awk '/^## Toolchain$/ {t=1; next} /^## / {t=0} t && NF' AGENTS.md > "$L/toolchain"
grep -qx '## Toolchain' AGENTS.md || bad "AGENTS.md has no '## Toolchain'"
{ grep -qF 'tools/ps3dev-setup.sh' "$L/toolchain" && grep -qF 'tools/ps3dev-env.sh' "$L/toolchain"; } \
  || bad "AGENTS.md Toolchain section does not name both tools"
test "$(wc -l < "$L/toolchain")" -le 4 || bad "AGENTS.md Toolchain section has more than 4 lines"
grep -qiE 'at (container |session )?start|start-?up' "$L/toolchain" && bad "AGENTS.md Toolchain section says setup runs at start"
awk '/^## Lanes$/ {l=NR} /^## Toolchain$/ {t=NR} END {exit !(l && t && t > l)}' AGENTS.md \
  || bad "AGENTS.md: '## Toolchain' is not after '## Lanes'"
awk '/^1\. \*\*Plan\*\*/ {p=1} p && /^2\. / {exit} p' .pipeline/README.md | grep -qF 'git push -u origin <branch>' \
  || bad ".pipeline/README.md step 1 does not say to push the branch with -u"

# 9. No personal data or email address (file names only); no SDK, Cg, PSL1GHT or build files in the repo
if test -f "$WORDS"; then
  hits=$(grep -rliEf "$WORDS" --exclude-dir=.git . | tr '\n' ' ')
  test -z "$hits" || bad "personal data in: $hits"
else
  bad "word list $WORDS is not in this session"
fi
hits=$(grep -rlE '[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[a-z]{2,}' --exclude-dir=.git . | tr '\n' ' ')
test -z "$hits" || bad "email address in: $hits"
out=$( { git ls-files; git ls-files --others --exclude-standard; } | sort -u \
  | grep -iE '\.(elf|self|pkg|vpo|fpo|o|a|so|tgz|gz)$|libcg|(^|/)(ps3dev|psl1ght|cg)/' | tr '\n' ' ')
test -z "$out" || bad "SDK, Cg, PSL1GHT or build files in the repo: $out"

# 10. Only files in scope changed since base_sha (this ticket's folder excluded)
allowed='^(tools/(ps3dev-setup|ps3dev-env|build-sample)\.sh|docs/(toolchain|third-party)\.md|AGENTS\.md|\.pipeline/README\.md)$'
changed=$( { git diff --name-only 7570b6f -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u)
out=$(printf '%s\n' "$changed" | grep -vE "$allowed" | tr '\n' ' ' | sed 's/ *$//')
test -z "$out" || bad "files outside scope: $out"

if test "$fail" = 0; then echo "ALL CHECKS PASSED"; rm -rf "$L"; else echo "CHECKS FAILED (logs in $L)"; exit 1; fi
