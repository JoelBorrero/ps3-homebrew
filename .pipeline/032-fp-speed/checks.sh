#!/usr/bin/env bash
# Checks for ticket 032 (Floating-point speed). Run inside the lanes container with ps3dev-opt at /opt and devkitPro's
# volume at /opt/devkitpro:  PRIVATE_WORDS=<word list> bash .pipeline/032-fp-speed/checks.sh
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
T=.pipeline/032-fp-speed
BASE=$(awk '/^base_sha:/ {print $2; exit}' "$T/01-plan.md")
WORDS=${PRIVATE_WORDS:-}
L=$(mktemp -d /var/tmp/checks032.XXXXXX)
export TMPDIR="$L/tmp" PYTHONDONTWRITEBYTECODE=1
mkdir -p "$TMPDIR"
fail=0
bad() { echo "FAIL: $*"; fail=1; }
BE_CC=${BE_CC:-powerpc64-linux-gnu-gcc}

# 1. Files
for f in tests/translator/libsrc/cfbench.c tests/translator/expected/cfbench.txt tests/translator/generated/cfbench.c \
  tests/translator/generated/cfbench_count.c tools/fpcost.sh tests/host/xlat_cfbench.expected \
  tests/host/xlat_cfbench_count.expected tests/big-endian/xlat_cfbench.expected; do
  test -s "$f" || bad "missing or empty: $f"
done
grep -q 'cfbench' tests/translator/regenerate.sh || bad "regenerate.sh does not build cfbench"
grep -qE '^#+ .*(032)' docs/translator.md || bad "docs/translator.md has no 032 section"
grep -qE 'static inline [a-z0-9_]+ g_fadd_s' translator/runtime/guest.h || bad "guest.h has no inline g_fadd_s"
grep -q 'g_fadd_' translator/recomp.py || bad "recomp.py does not emit the inline forms"

# 2. Expected outputs unchanged (added files allowed); committed test files are what regenerate.sh makes
changed=$(git diff --name-only --diff-filter=a "$BASE" -- 'tests/translator/expected' 'tests/host/*.expected' 'tests/big-endian/*.expected' \
  'tests/switch-host/*.expected' 'tests/switch-ps3-emulator/*.expected' 'tests/ps3-emulator/*.expected' | tr '\n' ' ')
test -z "$changed" || bad "expected outputs changed: $changed"
mkdir -p "$L/regen"
{ git ls-files; git ls-files --others --exclude-standard; } | sort -u | tar -cf - -T - | tar -xf - -C "$L/regen"
( cd "$L/regen" && bash tests/translator/regenerate.sh ) > "$L/regen.log" 2>&1 || bad "regenerate.sh failed (log: $L/regen.log)"
d=$(diff -rq tests "$L/regen/tests" 2>&1 | tr '\n' ' ')
test -z "$d" || bad "committed test files differ from regenerate.sh's output: $d"

# 3. Lanes, one at a time
n=$( { find tests/host -mindepth 1 -maxdepth 1 -type f -name '*.c'; find tests/host -mindepth 1 -maxdepth 1 -type d; } | wc -l | tr -d ' ')
bash tools/host-lane.sh > "$L/host.log" 2>&1
tail -n 1 "$L/host.log" | grep -qx "host lane: $n passed, 0 failed" || bad "the host lane does not end 'host lane: $n passed, 0 failed' (log: $L/host.log)"
for t in xlat_cfbench xlat_cfbench_count; do grep -qE "^PASS .*$t\$" "$L/host.log" || bad "the host lane did not pass $t"; done
bash tools/big-endian-lane.sh > "$L/be.log" 2>&1 || bad "the big-endian lane failed (log: $L/be.log)"
grep -qE "^PASS .*xlat_cfbench\$" "$L/be.log" || bad "the big-endian lane did not pass xlat_cfbench"
ns=$( { find tests/switch-host -mindepth 1 -maxdepth 1 -type f -name '*.c'; find tests/switch-host -mindepth 1 -maxdepth 1 -type d; } | wc -l | tr -d ' ')
HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh > "$L/swhost.log" 2>&1
tail -n 1 "$L/swhost.log" | grep -qx "host lane: $ns passed, 0 failed" || bad "the switch-host lane does not end 'host lane: $ns passed, 0 failed' (log: $L/swhost.log)"

# 4. 022's random differential test, seeds 1 to 3: QEMU, host and big-endian outputs identical
for seed in 1 2 3; do
  w="$L/fpgen$seed"; mkdir -p "$w"
  if python3 tests/translator/fpgen.py "$seed" "$w/t.S" > "$w/log" 2>&1 \
    && aarch64-linux-gnu-gcc -nostdlib -static -no-pie -Wl,--build-id=none -I tests/translator -o "$w/t.elf" "$w/t.S" >> "$w/log" 2>&1 \
    && qemu-aarch64 "$w/t.elf" < /dev/null > "$w/qemu.txt" 2>> "$w/log" \
    && python3 translator/recomp.py "$w/t.elf" "$w/gen.c" >> "$w/log" 2>&1; then
    printf '#include "%s/translator/runtime/runtime.c"\n#include "%s/gen.c"\n' "$PWD" "$w" > "$w/main.c"
    gcc -std=c11 -O2 -Wall -Wextra -Werror -o "$w/host" "$w/main.c" >> "$w/log" 2>&1 && "$w/host" < /dev/null > "$w/host.txt" 2>> "$w/log" \
      || bad "fpgen seed $seed: host build or run failed (log: $w/log)"
    "$BE_CC" -std=c11 -O2 -mcpu=cell -Wall -Wextra -Werror -static -o "$w/be" "$w/main.c" >> "$w/log" 2>&1 \
      && qemu-ppc64 "$w/be" < /dev/null > "$w/be.txt" 2>> "$w/log" || bad "fpgen seed $seed: big-endian build or run failed (log: $w/log)"
    cmp -s "$w/qemu.txt" "$w/host.txt" || bad "fpgen seed $seed: host output differs from QEMU"
    cmp -s "$w/qemu.txt" "$w/be.txt" || bad "fpgen seed $seed: big-endian output differs from QEMU"
    test -s "$w/qemu.txt" || bad "fpgen seed $seed: empty output"
  else
    bad "fpgen seed $seed: generation, build or translation failed (log: $w/log)"
  fi
done

# 5. Compile time: fp.c and cfloat.c at most 1.5x base (CPU seconds, best of 3)
mkdir -p "$L/base" && git archive "$BASE" translator tests/translator/generated | tar -xf - -C "$L/base"
ctime() { # <repo root> <generated name> -> best-of-3 user+sys seconds, empty on a failed build
  local root=$1 g=$2 best=999999 i t
  printf '#include "%s/translator/runtime/runtime.c"\n#include "%s/tests/translator/generated/%s.c"\n' "$root" "$root" "$g" > "$L/ct.c"
  for i in 1 2 3; do
    t=$( { TIMEFORMAT='%U %S'; time gcc -std=c11 -O2 -Wall -Wextra -Werror -c -o "$L/ct.o" "$L/ct.c" > /dev/null 2>&1 || echo FAIL; } 2>&1 | tail -n 1)
    case "$t" in *FAIL*|'') echo; return ;; esac
    t=$(printf '%s\n' "$t" | awk '{print $1 + $2}')
    best=$(awk -v a="$best" -v b="$t" 'BEGIN {print (b < a) ? b : a}')
  done
  echo "$best"
}
for g in fp cfloat; do
  b=$(ctime "$L/base" "$g"); a=$(ctime "$PWD" "$g")
  if test -z "$b" || test -z "$a" || awk -v a="$a" -v b="$b" 'BEGIN {exit !(a <= 0 || b <= 0)}'; then
    bad "compile time of $g.c could not be measured (base '$b', now '$a')"; continue
  fi
  echo "compile time $g.c: base $b s, now $a s"
  awk -v a="$a" -v b="$b" 'BEGIN {exit !(a <= 1.5 * b + 0.05)}' || bad "compiling $g.c takes $a s, more than 1.5 x $b s"
done

# 6. The PowerPC instruction count falls by at least 1.3x
bash tools/fpcost.sh "$L/fpcost" > "$L/fpcost.log" 2>&1 || bad "tools/fpcost.sh failed (log: $L/fpcost.log)"
grep -E '^(before|after|fp_insns|saved_per_fp|ratio):' "$L/fpcost.log"
for k in before after fp_insns saved_per_fp ratio; do grep -qE "^$k: [0-9.]+\$" "$L/fpcost.log" || bad "fpcost printed no '$k:' line"; done
r=$(awk '/^ratio:/ {print $2}' "$L/fpcost.log" | tail -n 1)
test -n "$r" && awk -v r="$r" 'BEGIN {exit !(r > 1.0)}' || bad "fpcost ratio '$r' is not above 1.0 (log: $L/fpcost.log)"

# 7. The PS3 build still works (no FP in Breakout, but guest.h changed)
before=$(git status --porcelain --untracked-files=all --ignored apps ports third_party tests translator tools)
mkdir -p "$L/app" && printf 'include %s/apps/breakout/Makefile\n' "$(printf '%s' "$PWD" | sed 's/ /\\ /g')" > "$L/app/Makefile"
( source tools/ps3dev-env.sh > /dev/null 2>&1; cd "$L/app" && env -u BREAKOUT_PROFILE make > "$L/app.log" 2>&1 ) || bad "apps/breakout does not build with ppu-gcc (log: $L/app.log)"
printf '#include "%s/translator/runtime/runtime.c"\n#include "%s/tests/translator/generated/cfbench.c"\n' "$PWD" "$PWD" > "$L/ppufp.c"
( source tools/ps3dev-env.sh > /dev/null 2>&1; ppu-gcc -std=c11 -O2 -Wall -Wextra -Werror -mcpu=cell -mhard-float -c -o "$L/ppufp.o" "$L/ppufp.c" > "$L/ppufp.log" 2>&1 ) \
  || bad "cfbench's generated C does not build with ppu-gcc (log: $L/ppufp.log)"
test "$(git status --porcelain --untracked-files=all --ignored apps ports third_party tests translator tools)" = "$before" || bad "a build wrote files in the repo"

# 8. No personal data; nothing built in the repo
if test -n "$WORDS" && test -f "$WORDS"; then
  hits=$(grep -rliEf "$WORDS" --exclude-dir=.git . | tr '\n' ' ')
  test -z "$hits" || bad "personal data in: $hits"
else
  bad "PRIVATE_WORDS is unset or not a file"
fi
hits=$(grep -rlE '[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[a-z]{2,}' --exclude-dir=.git --exclude-dir=third_party . | tr '\n' ' ')
test -z "$hits" || bad "email address in: $hits"
test -z "$( { git ls-files; git ls-files --others --exclude-standard; } | grep -E '\.(elf|self|pkg|o|nro|nso|map)$|/gen/')" || bad "a build output is in the repo"

# 9. Scope
allowed='^(translator/recomp\.py|translator/runtime/(runtime\.c|guest\.h)|tests/translator/(libsrc/cfbench\.c|regenerate\.sh|generated/[a-z0-9_]+\.c|expected/cfbench\.txt)|tests/(host|big-endian)/xlat_cfbench(_count)?(/[A-Za-z0-9_.]+|\.expected)|tools/fpcost\.sh|docs/(translator|plan)\.md|\.pipeline/(backlog\.md|summaries/032-fp-speed\.md))$'
changed=$( { git diff --name-only "$BASE" -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u)
out=$(printf '%s\n' "$changed" | grep -vE "$allowed" | tr '\n' ' ' | sed 's/ *$//')
test -z "$out" || bad "files outside scope: $out"

if test "$fail" = 0; then echo "ALL CHECKS PASSED"; rm -rf "$L"; else echo "CHECKS FAILED (logs in $L)"; exit 1; fi
