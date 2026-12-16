#!/usr/bin/env bash
# Checks for ticket 010 (Hello PS3). Run from anywhere in the repo:
#   PRIVATE_WORDS=<word list> bash .pipeline/010-hello-ps3/checks.sh
# Prints one FAIL line per problem, then ALL CHECKS PASSED or CHECKS FAILED.
# Needs the PS3 SDK (tools/ps3dev-setup.sh) and RPCS3 (tools/rpcs3-setup.sh). Takes a few minutes.
# Check 6 greps a private word list kept outside the repo, because it names what it looks for. Unset or missing is a
# failure, never a pass. It prints file names only, never the matching text.
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
REPO=$PWD
T=.pipeline/010-hello-ps3
BASE=$(awk '/^base_sha:/ {print $2; exit}' "$T/01-plan.md")
WORDS=${PRIVATE_WORDS:-}
L=$(mktemp -d /var/tmp/checks010.XXXXXX)
export TMPDIR="$L/tmp"
fail=0
bad() { echo "FAIL: $*"; fail=1; }
mkdir -p "$TMPDIR" "$L/t" "$L/empty"

# 1. New files exist and are not empty; the scripts parse
for f in engine/include/engine/segments.h engine/src/segments.c tests/host/segments_test.c tools/host-lane.sh \
  apps/hello/Makefile apps/hello/source/main.c tests/ps3-emulator/hello_frames/Makefile \
  tests/ps3-emulator/hello_frames.expected docs/hello-ps3.md; do
  test -s "$f" || bad "missing or empty: $f"
done
for f in tools/host-lane.sh tools/ps3-emulator-lane.sh; do
  if test -f "$f"; then bash -n "$f" || bad "$f does not parse"; fi
done

# 2. Host lane
if bash tools/host-lane.sh > "$L/host1.log" 2>&1; then
  tail -n 1 "$L/host1.log" | grep -qx 'host lane: 1 passed, 0 failed' || bad "the host lane does not end with 'host lane: 1 passed, 0 failed'"
else
  bad "the host lane failed (log: $L/host1.log)"
fi
(cd / && bash "$REPO/tools/host-lane.sh") > "$L/host2.log" 2>&1
tail -n 1 "$L/host2.log" | grep -qx 'host lane: 1 passed, 0 failed' || bad "the host lane run from / does not pass (log: $L/host2.log)"
bash tools/host-lane.sh > "$L/host3.log" 2>&1
cmp -s "$L/host1.log" "$L/host3.log" || bad "the host lane's output differs between two runs"
test -z "$(ls -A "$TMPDIR")" || bad "the host lane left files in TMPDIR"
printf 'int main(void) { return 1; }\n' > "$L/t/exits_one.c"
printf 'int main(void) { return 0 }\n' > "$L/t/no_build.c"
printf 'int main(void) { volatile int x = 0; for (;;) x++; }\n' > "$L/t/loops.c"
printf '#include <stdio.h>\nint main(void) { puts("hello"); return 0; }\n' > "$L/t/says_hello.c"
printf 'bye\n' > "$L/t/says_hello.expected"
hostfail() { # $1 test, $2 reason, rest: env
  local f=$1 r=$2; shift 2
  env "$@" bash tools/host-lane.sh "$f" > "$L/hostbad.log" 2>&1 && bad "the host lane exited 0 for $(basename "$f")"
  grep -qE "^FAIL .*\($r\)" "$L/hostbad.log" || bad "the host lane does not print 'FAIL ... ($r)' for $(basename "$f")"
}
hostfail "$L/t/exits_one.c" 'exit 1'
hostfail "$L/t/no_build.c" build
hostfail "$L/t/loops.c" timeout HOST_TIMEOUT=2
hostfail "$L/t/says_hello.c" output
grep -q '^[-+]bye\|^[-+]hello' "$L/hostbad.log" || bad "the host lane shows no diff for different output"
hostfail "$L/t/missing.c" missing
HOST_TESTS_DIR="$L/empty" bash tools/host-lane.sh > /dev/null 2>&1 && bad "the host lane exited 0 with no tests"
grep -qE '#include *<(ppu-|rsx/|sys/|io/|sysutil/|lv2/)' engine/src/segments.c engine/include/engine/segments.h \
  && bad "segments includes a PS3 header"
gcc -std=c11 -Wall -Wextra -Werror -I engine/include -c engine/src/segments.c -o "$L/segments.o" 2> "$L/seg.log" \
  || bad "engine/src/segments.c does not build alone with gcc (log: $L/seg.log)"

#    Exact geometry: an independent copy of the plan's rules, compared rectangle by rectangle
cat > "$L/golden.c" << 'EOF'
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "engine/segments.h"
static const char *SEGS[10] = {"abcdef", "bc", "abdeg", "abcdg", "bcfg", "acdfg", "acdefg", "abc", "abcdefg", "abcdfg"};
static int ref(uint32_t v, int32_t cx, int32_t cy, int32_t h, seg_rect *o) {
  char d[16]; int n = snprintf(d, sizeof d, "%u", (unsigned)v), k = 0;
  int32_t w = h / 2, t = h / 10 < 1 ? 1 : h / 10, g = h / 4, m = (h - t) / 2;
  int32_t W = n * w + (n - 1) * g, x0 = cx - W / 2, y0 = cy - h / 2;
  for (int i = 0; i < n; i++) {
    int32_t x = x0 + i * (w + g);
    for (const char *s = SEGS[d[i] - '0']; *s; s++) {
      seg_rect r;
      switch (*s) {
        case 'a': r = (seg_rect){x, y0, w, t}; break;
        case 'b': r = (seg_rect){x + w - t, y0, t, m + t}; break;
        case 'c': r = (seg_rect){x + w - t, y0 + m, t, h - m}; break;
        case 'd': r = (seg_rect){x, y0 + h - t, w, t}; break;
        case 'e': r = (seg_rect){x, y0 + m, t, h - m}; break;
        case 'f': r = (seg_rect){x, y0, t, m + t}; break;
        default: r = (seg_rect){x, y0 + m, w, t}; break;
      }
      o[k++] = r;
    }
  }
  return k;
}
int main(void) {
  static const uint32_t V[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 47, 60, 300, 999, 1000, 65535, 123456789, 4294967295u};
  static const int32_t H[] = {10, 11, 19, 57, 72, 108, 10000};
  static const int32_t C[][2] = {{0, 0}, {640, 360}, {-5, 7}};
  int bad = 0;
  for (size_t a = 0; a < sizeof V / sizeof V[0]; a++)
    for (size_t b = 0; b < sizeof H / sizeof H[0]; b++)
      for (size_t c = 0; c < 3; c++) {
        seg_rect want[80], got[80];
        int n = ref(V[a], C[c][0], C[c][1], H[b], want);
        int k = seg_layout(V[a], C[c][0], C[c][1], H[b], got, 80);
        if (k != n || memcmp(want, got, sizeof(seg_rect) * (size_t)n) != 0) {
          printf("mismatch: value %u, digit_h %d, centre (%d, %d)\n", (unsigned)V[a], (int)H[b], (int)C[c][0], (int)C[c][1]);
          bad = 1;
        }
        if (n > 0 && seg_layout(V[a], C[c][0], C[c][1], H[b], got, n - 1) != -1) { printf("max %d accepted for %u\n", n - 1, (unsigned)V[a]); bad = 1; }
      }
  seg_rect s[4], z[4];
  memset(s, 0x5a, sizeof s); memcpy(z, s, sizeof s);
  if (seg_layout(8, 0, 0, 9, s, 4) != -1 || seg_layout(8, 0, 0, 10001, s, 4) != -1 || seg_layout(8, 0, 0, 72, s, 4) != -1
      || seg_layout(8, 0, 0, 72, NULL, 80) != -1 || memcmp(s, z, sizeof s) != 0) { printf("error cases wrong\n"); bad = 1; }
  if (!bad) printf("golden: ok\n");
  return bad;
}
EOF
if gcc -std=c11 -Wall -Wextra -I engine/include -o "$L/golden" "$L/golden.c" engine/src/segments.c 2> "$L/golden-build.log"; then
  "$L/golden" > "$L/golden.log" 2>&1 || bad "seg_layout differs from the plan's geometry: $(head -3 "$L/golden.log" | tr '\n' ';')"
else
  bad "the golden geometry test does not build against engine/src/segments.c (log: $L/golden-build.log)"
fi

# 3. PS3 emulator lane: the self-test and hello_frames
if bash tools/ps3-emulator-lane.sh > "$L/emu.log" 2>&1; then
  tail -n 1 "$L/emu.log" | grep -qx 'ps3-emulator lane: 2 passed, 0 failed' || bad "the emulator lane does not end with '2 passed, 0 failed'"
else
  bad "the emulator lane failed (log: $L/emu.log)"
fi
grep -qE '^PASS .*hello_frames$' "$L/emu.log" || bad "the emulator lane did not pass hello_frames"
printf 'hello: start\nhello: frame 60\nhello: frame 120\nhello: frame 180\nhello: frame 240\nhello: frame 300\nhello: done after 300 frames\n' \
  | cmp -s - tests/ps3-emulator/hello_frames.expected || bad "tests/ps3-emulator/hello_frames.expected is not the planned output"

# 4. The app: normal build, package, and a run that keeps going until the timeout
mkdir -p "$L/copy"
cp -r apps engine "$L/copy/"
rm -rf "$L/copy/apps/hello/build"
if ( unset PS3DEV PSL1GHT; source tools/ps3dev-env.sh && make -C "$L/copy/apps/hello" && make -C "$L/copy/apps/hello" pkg ) > "$L/app.log" 2>&1; then
  for f in hello.self hello.pkg hello.gnpdrm.pkg; do test -s "$L/copy/apps/hello/$f" || bad "the app build made no $f"; done
  bash tools/rpcs3-run.sh "$L/copy/apps/hello/hello.self" 20 > "$L/hello.log" 2>&1
  test "$(tail -n 1 "$L/hello.log")" = 'rpcs3: timeout' || bad "the normal hello.self does not run until the timeout (log: $L/hello.log)"
  awk '/^--- TTY ---$/ {s=1; next} /^--- end TTY ---$/ {s=0} s' "$L/hello.log" > "$L/hello.tty"
  grep -qx 'hello: start' "$L/hello.tty" || bad "the normal build does not print 'hello: start'"
  grep -qx 'hello: frame 60' "$L/hello.tty" || bad "the normal build does not print 'hello: frame 60'"
else
  bad "make or make pkg failed in a copy of apps/hello (log: $L/app.log)"
fi
grep -q 'sysUtilRegisterCallback' apps/hello/source/*.c || bad "the app does not register the sysutil callback"
grep -q 'BTN_START' apps/hello/source/*.c || bad "the app does not check BTN_START"
grep -qE 'sysProcessExit\( *0 *\)' apps/hello/source/*.c || bad "the app does not call sysProcessExit(0)"
grep -q 'seg_layout' apps/hello/source/*.c || bad "the app does not use seg_layout"
for v in 'TITLE[[:space:]]*:=[[:space:]]*Hello PS3' 'APPID[[:space:]]*:=[[:space:]]*HBKR00010' 'CONTENTID[[:space:]]*:=[[:space:]]*UP0001-HBKR00010_00-0000000000000000'; do
  grep -qE "$v" apps/hello/Makefile || bad "apps/hello/Makefile lacks '$v'"
done
grep -q 'PS3_REPO' tools/ps3-emulator-lane.sh || bad "tools/ps3-emulator-lane.sh does not export PS3_REPO"

# 5. Docs, AGENTS.md, licence row
for h in Build 'What it shows' 'RPCS3 on the Mac' 'On a PS3 with HEN' Checklist; do
  grep -qx "## $h" docs/hello-ps3.md 2> /dev/null || bad "docs/hello-ps3.md has no '## $h'"
done
row=$(grep -E '^\| Host \|' AGENTS.md)
printf '%s\n' "$row" | grep -qF '`bash tools/host-lane.sh`' || bad "AGENTS.md: the Host row lacks the lane command"
printf '%s\n' "$row" | grep -qF 'set by the first ticket' && bad "AGENTS.md: the Host row still says 'set by the first ticket'"
test "$(awk '/^## Toolchain$/ {t=1; next} /^## / {t=0} t && NF' AGENTS.md | wc -l)" -le 5 || bad "AGENTS.md Toolchain section has more than 5 lines"
prow=$(grep -E '^\|' docs/third-party.md | grep -i psl1ght)
printf '%s\n' "$prow" | grep -q rsxtest || bad "docs/third-party.md: the PSL1GHT row does not name rsxtest"
grep -E '^\|' docs/third-party.md | grep -q ICON0 || bad "docs/third-party.md does not mention ICON0"

# 6. No personal data or email address (file names only); no binaries or build output in the repo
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
test -z "$out" || bad "binaries or build output in the repo:$out"
test -z "$(find apps tests engine -name build -type d 2> /dev/null)" || bad "build folders left in the repo: $(find apps tests engine -name build -type d | tr '\n' ' ')"
test -z "$(find apps tests engine \( -name '*.self' -o -name '*.elf' -o -name '*.pkg' \) 2> /dev/null)" || bad "build outputs left in the repo folder"

# 7. Only files in scope changed since base_sha (this ticket's folder excluded)
allowed='^(engine/include/engine/segments\.h|engine/src/segments\.c|tests/host/segments_test\.c|tools/(host-lane|ps3-emulator-lane)\.sh|apps/hello/(Makefile|source/(main|video)\.c|source/video\.h)|tests/ps3-emulator/(hello_frames/Makefile|hello_frames\.expected)|docs/(hello-ps3|third-party)\.md|AGENTS\.md)$'
if test -n "$BASE" && git rev-parse -q --verify "$BASE^{commit}" > /dev/null; then
  changed=$( { git diff --name-only "$BASE" -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u)
  out=$(printf '%s\n' "$changed" | grep -vE "$allowed" | tr '\n' ' ' | sed 's/ *$//')
  test -z "$out" || bad "files outside scope: $out"
else
  bad "base_sha in $T/01-plan.md is not a commit"
fi

cd "$REPO" || true
if test "$fail" = 0; then echo "ALL CHECKS PASSED"; rm -rf "$L"; else echo "CHECKS FAILED (logs in $L)"; exit 1; fi
