#!/usr/bin/env bash
# Checks for ticket 004 (cross toolchains and the big-endian lane). Run from anywhere in the repo:
#   PRIVATE_WORDS=<word list> bash .pipeline/004-switch-and-cross-toolchains/checks.sh
# Prints one FAIL line per problem, then ALL CHECKS PASSED or CHECKS FAILED.
# Needs the five packages installed (tools/cross-setup.sh) and the PS3 SDK at /opt (tools/ps3dev-setup.sh).
# Check 8 greps a private word list kept outside the repo, because it names what it looks for. Unset or missing is a
# failure, never a pass. It prints file names only, never the matching text.
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
T=.pipeline/004-switch-and-cross-toolchains
BASE=$(awk '/^base_sha:/ {print $2; exit}' "$T/01-plan.md")
WORDS=${PRIVATE_WORDS:-}
PKGS="gcc-powerpc64-linux-gnu libc6-dev-ppc64-cross gcc-aarch64-linux-gnu libc6-dev-arm64-cross qemu-user"
L=$(mktemp -d)
fail=0
bad() { echo "FAIL: $*"; fail=1; }
section() { awk -v h="## $1" '$0 == h {s=1; next} /^## / {s=0} s' docs/cross-toolchains.md 2> /dev/null; }
mkdir -p "$L/tmp" "$L/rec" "$L/notinst" "$L/aptE" "$L/fakeuname" "$L/t" "$L/empty" "$L/t/pair"

# 1. New files exist and are not empty; the scripts parse
for f in tools/cross-setup.sh tools/big-endian-lane.sh tests/big-endian/lane_selftest.c docs/cross-toolchains.md; do
  test -s "$f" || bad "missing or empty: $f"
done
for f in tools/cross-setup.sh tools/big-endian-lane.sh; do
  if test -f "$f"; then bash -n "$f" || bad "$f does not parse"; fi
done

# 2. Setup, with recording fakes so no real apt-get, sudo or curl runs
CALLS="$L/calls"
for t in apt-get sudo curl; do
  printf '#!/bin/sh\necho "%s $*" >> "%s"\nexit 0\n' "$t" "$CALLS" > "$L/rec/$t"
done
printf '#!/bin/sh\nexit 1\n' > "$L/notinst/dpkg-query"
printf '#!/bin/sh\necho "apt-get $*" >> "%s"\ncase "$1" in update) echo "E: Failed to fetch, test" ;; esac\nexit 0\n' "$CALLS" > "$L/aptE/apt-get"
cat > "$L/fakeuname/uname" << 'EOF'
#!/bin/sh
case "$*" in
  -m | --machine | -p | --processor | -i | --hardware-platform) echo aarch64 ;;
  '' | -s | --kernel-name) echo Linux ;;
  *) echo 'Linux aarch64' ;;
esac
EOF
chmod +x "$L"/rec/* "$L/notinst/dpkg-query" "$L/aptE/apt-get" "$L/fakeuname/uname"
#    a) installed: skip line, no apt-get, sudo or curl
: > "$CALLS"
PATH="$L/rec:$PATH" bash tools/cross-setup.sh > "$L/setup1.log" 2>&1 || bad "setup with the packages installed failed (log: $L/setup1.log)"
grep -q 'cross: already installed' "$L/setup1.log" || bad "setup does not print 'cross: already installed'"
test -s "$CALLS" && bad "setup with the packages installed ran: $(tr '\n' ';' < "$CALLS")"
#    b) nothing installed: apt-get update, then the install of all five packages
: > "$CALLS"
PATH="$L/notinst:$L/rec:$PATH" bash tools/cross-setup.sh > "$L/setup2.log" 2>&1
u=$(grep -n '^apt-get update' "$CALLS" | head -1 | cut -d: -f1)
i=$(grep -n '^apt-get install' "$CALLS" | grep -- '-y' | grep -- '--no-install-recommends' | head -1 | cut -d: -f1)
if test -n "$u" && test -n "$i" && test "$u" -lt "$i"; then
  for p in $PKGS; do sed -n "${i}p" "$CALLS" | grep -qw -- "$p" || bad "the install does not name $p"; done
else
  bad "with nothing installed, setup does not run apt-get update, then apt-get install -y --no-install-recommends"
fi
#    c) apt-get update prints an E: line: setup fails and installs nothing
: > "$CALLS"
PATH="$L/notinst:$L/aptE:$L/rec:$PATH" bash tools/cross-setup.sh > "$L/setup3.log" 2>&1 && bad "setup exited 0 after a failed apt-get update"
grep -q '^apt-get install' "$CALLS" && bad "setup ran apt-get install after a failed apt-get update"
#    d) another host or release: stops before any apt-get
: > "$CALLS"
PATH="$L/fakeuname:$L/rec:$PATH" bash tools/cross-setup.sh > "$L/setup4.log" 2>&1 && bad "setup on another host exited 0"
grep -qiE 'x86-64|x86_64' "$L/setup4.log" || bad "setup on another host does not name Linux x86-64"
printf 'ID=ubuntu\nVERSION_ID="22.04"\n' > "$L/os-release"
PATH="$L/rec:$PATH" CROSS_SETUP_OS_RELEASE="$L/os-release" bash tools/cross-setup.sh > "$L/setup5.log" 2>&1 \
  && bad "setup on Ubuntu 22.04 exited 0"
grep -qF '24.04' "$L/setup5.log" || bad "setup on Ubuntu 22.04 does not name Ubuntu 24.04"
test -s "$CALLS" && bad "setup on another host or release ran: $(tr '\n' ';' < "$CALLS")"

# 3. The lane passes, is repeatable, cleans up, and reports each kind of failure
n=$( { ls -d tests/big-endian/*.c; find tests/big-endian -mindepth 1 -maxdepth 1 -type d; } 2> /dev/null | wc -l)
if TMPDIR="$L/tmp" bash tools/big-endian-lane.sh > "$L/lane1.log" 2>&1; then
  tail -n 1 "$L/lane1.log" | grep -qx "big-endian lane: $n passed, 0 failed" \
    || bad "the lane does not end with 'big-endian lane: $n passed, 0 failed'"
else
  bad "the lane failed (log: $L/lane1.log)"
fi
TMPDIR="$L/tmp" bash tools/big-endian-lane.sh > "$L/lane2.log" 2>&1
cmp -s "$L/lane1.log" "$L/lane2.log" || bad "the lane's output differs between two runs"
test -z "$(ls -A "$L/tmp")" || bad "the lane left files in TMPDIR"
printf 'int main(void) { return 1; }\n' > "$L/t/exits_one.c"
printf 'int main(void) { return 0 }\n' > "$L/t/no_build.c"
printf 'int main(void) { volatile int x = 0; for (;;) x++; }\n' > "$L/t/loops.c"
printf '#include <stdio.h>\nint main(void) { puts("hello"); return 0; }\n' > "$L/t/says_hello.c"
printf 'bye\n' > "$L/t/says_hello.expected"
lanefail() { # $1 test, $2 reason, rest: env
  local f=$1 r=$2; shift 2
  env "$@" bash tools/big-endian-lane.sh "$f" > "$L/lanebad.log" 2>&1 && bad "the lane exited 0 for $(basename "$f")"
  grep -qE "^FAIL .*\($r\)" "$L/lanebad.log" || bad "the lane does not print 'FAIL ... ($r)' for $(basename "$f")"
}
lanefail "$L/t/exits_one.c" 'exit 1'
lanefail "$L/t/no_build.c" build
lanefail "$L/t/loops.c" timeout BE_TIMEOUT=2
lanefail "$L/t/says_hello.c" output
lanefail "$L/t/missing.c" missing
printf 'int f(void) { return 0; }\n' > "$L/t/pair/a.c"
printf 'int f(void);\nint main(void) { return f(); }\n' > "$L/t/pair/main.c"
bash tools/big-endian-lane.sh "$L/t/pair" > "$L/lanepair.log" 2>&1 || bad "a folder test with two files fails (log: $L/lanepair.log)"
printf '#include <math.h>\nint main(void) { volatile double x = 2.0; return sqrt(x) > 1.0 ? 0 : 1; }\n' > "$L/t/uses_libm.c"
BE_LDLIBS=-lm bash tools/big-endian-lane.sh "$L/t/uses_libm.c" > "$L/lanem.log" 2>&1 || bad "a test with BE_LDLIBS=-lm fails (log: $L/lanem.log)"
BE_TESTS_DIR="$L/empty" bash tools/big-endian-lane.sh > /dev/null 2>&1 && bad "the lane exited 0 with no tests"
BE_CC=/nonexistent/gcc bash tools/big-endian-lane.sh > "$L/nocc.log" 2>&1 && bad "the lane exited 0 with no compiler"
grep -qF 'tools/cross-setup.sh' "$L/nocc.log" || bad "with no compiler, the lane does not name tools/cross-setup.sh"

# 4. The self-test fails on little-endian machines, through its byte-order assertion
if gcc -std=c11 -O2 -o "$L/self-host" tests/big-endian/lane_selftest.c > /dev/null 2>&1; then
  "$L/self-host" > "$L/self-host.log" 2>&1 && bad "the self-test passes on x86-64"
  grep -q '^byte order:' "$L/self-host.log" || bad "on x86-64 the self-test does not print its 'byte order:' line"
else
  bad "the self-test does not build with the host's gcc"
fi
if aarch64-linux-gnu-gcc -std=c11 -O2 -static -o "$L/self-a64" tests/big-endian/lane_selftest.c > /dev/null 2>&1; then
  qemu-aarch64 "$L/self-a64" > "$L/self-a64.log" 2>&1 && bad "the self-test passes on ARM64"
  grep -q '^byte order:' "$L/self-a64.log" || bad "on ARM64 the self-test does not print its 'byte order:' line"
else
  bad "the self-test does not build with aarch64-linux-gnu-gcc"
fi

# 5. docs/cross-toolchains.md matches the packages and the compilers
for h in Packages Hosts 'Install time' 'Type sizes' 'Big-endian lane' 'ARM64 programs' 'Switch homebrew toolchain'; do
  grep -qx "## $h" docs/cross-toolchains.md 2> /dev/null || bad "docs/cross-toolchains.md has no '## $h'"
done
for p in $PKGS; do
  v=$(dpkg-query -W -f='${Version}' "$p" 2> /dev/null)
  if test -z "$v"; then bad "package $p is not installed"; continue; fi
  section Packages | grep -E '^\|' | grep -F "$p" | grep -qF "$v" || bad "docs/cross-toolchains.md: Packages has no row for $p at $v"
done
section Hosts | grep -qF pkg.devkitpro.org || bad "docs/cross-toolchains.md: Hosts does not name pkg.devkitpro.org"
section Hosts | grep -qi 'docker hub' || bad "docs/cross-toolchains.md: Hosts does not name Docker Hub"
section 'Install time' | grep -qE '[0-9]+ ?s\b' || bad "docs/cross-toolchains.md: Install time gives no seconds"
section 'Type sizes' | grep -qxF '| Type | ppu-gcc | powerpc64-linux-gnu-gcc | aarch64-linux-gnu-gcc |' \
  || bad "docs/cross-toolchains.md: no type table header as planned"
section 'Type sizes' | grep -qi 'double-double' || bad "docs/cross-toolchains.md: Type sizes does not explain the long double difference"
dm() { case "$1" in
  ppu-gcc) ( unset PS3DEV PSL1GHT LD_LIBRARY_PATH; source tools/ps3dev-env.sh && ppu-gcc -x c -dM -E - < /dev/null ) 2> /dev/null ;;
  *) "$1" -x c -dM -E - < /dev/null 2> /dev/null ;;
esac; }
CC="ppu-gcc powerpc64-linux-gnu-gcc aarch64-linux-gnu-gcc"
for c in $CC; do dm "$c" > "$L/dm-$c"; test -s "$L/dm-$c" || bad "$c -dM -E failed"; done
val() { awk -v k="$2" '$2 == k {print $3}' "$L/dm-$1"; }
for pair in 'pointer:__SIZEOF_POINTER__' 'long:__SIZEOF_LONG__' 'int:__SIZEOF_INT__' 'long long:__SIZEOF_LONG_LONG__' \
  'size_t:__SIZEOF_SIZE_T__' 'long double:__SIZEOF_LONG_DOUBLE__'; do
  t=${pair%%:*}; row="| $t |"
  for c in $CC; do row="$row $(val "$c" "${pair#*:}") bytes |"; done
  section 'Type sizes' | grep -qxF "$row" || bad "docs/cross-toolchains.md: the '$t' row is not '$row'"
done
row='| char |'; for c in $CC; do grep -q '__CHAR_UNSIGNED__' "$L/dm-$c" && row="$row unsigned |" || row="$row signed |"; done
section 'Type sizes' | grep -qxF "$row" || bad "docs/cross-toolchains.md: the 'char' row is not '$row'"
row='| byte order |'; for c in $CC; do
  grep -qx '#define __BYTE_ORDER__ __ORDER_BIG_ENDIAN__' "$L/dm-$c" && row="$row big-endian |" || row="$row little-endian |"
done
section 'Type sizes' | grep -qxF "$row" || bad "docs/cross-toolchains.md: the 'byte order' row is not '$row'"

# 6. AGENTS.md: lane command and Toolchain section
grep -E '^\| Big-endian \|' AGENTS.md | grep -qF '`bash tools/big-endian-lane.sh`' || bad "AGENTS.md: the Big-endian row lacks the lane command"
grep -E '^\| Big-endian \|' AGENTS.md | grep -qF 'set by 004' && bad "AGENTS.md: the Big-endian row still says 'set by 004'"
awk '/^## Toolchain$/ {t=1; next} /^## / {t=0} t && NF' AGENTS.md > "$L/toolchain"
for k in tools/ps3dev-setup.sh tools/ps3dev-env.sh tools/cross-setup.sh docs/cross-toolchains.md; do
  grep -qF "$k" "$L/toolchain" || bad "AGENTS.md Toolchain section does not mention $k"
done
test "$(wc -l < "$L/toolchain")" -le 5 || bad "AGENTS.md Toolchain section has more than 5 lines"

# 7. Licence rows
grep -E '^\|' docs/third-party.md | grep -qiE 'cross' || bad "docs/third-party.md has no row for the cross toolchains"
grep -E '^\|' docs/third-party.md | grep -qi 'qemu' || bad "docs/third-party.md has no row for QEMU"
test "$(grep -ciF 'not in the repo' docs/third-party.md)" -ge 5 || bad "docs/third-party.md new rows do not say 'not in the repo'"

# 8. No personal data or email address (file names only); no binaries or build output in the repo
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
  case "$f" in *.o | *.a | *.so | *.elf | *.self | *.pkg | *.gz | *.tgz) out="$out $f"; continue ;; esac
  test "$(head -c 4 "$f" | od -An -tx1 | tr -d ' \n')" = 7f454c46 && out="$out $f"
done < <( { git ls-files; git ls-files --others --exclude-standard; } | sort -u)
test -z "$out" || bad "binaries or build output in the repo:$out"

# 9. Only files in scope changed since base_sha (this ticket's folder excluded)
allowed='^(tools/(cross-setup|big-endian-lane)\.sh|tests/big-endian/lane_selftest\.c|docs/(cross-toolchains|third-party)\.md|AGENTS\.md)$'
if test -n "$BASE" && git rev-parse -q --verify "$BASE^{commit}" > /dev/null; then
  changed=$( { git diff --name-only "$BASE" -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u)
  out=$(printf '%s\n' "$changed" | grep -vE "$allowed" | tr '\n' ' ' | sed 's/ *$//')
  test -z "$out" || bad "files outside scope: $out"
else
  bad "base_sha in $T/01-plan.md is not a commit"
fi

if test "$fail" = 0; then echo "ALL CHECKS PASSED"; rm -rf "$L"; else echo "CHECKS FAILED (logs in $L)"; exit 1; fi
