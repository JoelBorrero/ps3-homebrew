#!/usr/bin/env bash
# The cost of floating point on PowerPC (ticket 032; docs/translator.md, "Floating-point speed (032)"):
#   bash tools/fpcost.sh <work dir>
# Counts the 64-bit PowerPC instructions that xlat_cfbench (tests/translator/libsrc/cfbench.c, translated) executes
# under qemu-ppc64, built as the big-endian lane builds it (-std=c11 -O2 -mcpu=cell, -static): once with the
# translator (recomp.py and the runtime) of the base commit, taken with git archive, and once with the working
# tree's. Each run is `env -i qemu-ppc64 -one-insn-per-tb -d exec ./cfbench` from a fixed folder, with the log piped
# into grep -c '^Trace' (one Trace line per executed instruction; no log file is written). The count is checked
# first on a calibration program written here, whose exact count is known (it has bl, blr, mtctr/bctrl and a
# system call). The denominator is the number of guest FADD, FSUB, FMUL, FDIV and FCMP instructions cfbench runs,
# taken from the base commit's --count translation (its rt_fadd_*, rt_fsub_*, rt_fmul_*, rt_fdiv_* and rt_fcmp_*
# calls): the working tree's --count does not see the inline forms. Prints the start-up cost of an empty main, the
# bl calls into FP helpers in each build's objdump, then exactly:
#   before: <n>   after: <n>   fp_insns: <n>   saved_per_fp: <(before - after) / fp_insns>   ratio: <before / after>
# Environment: FPCOST_BASE (default 17b96d2, 032's base_sha), FPCOST_CAP (largest count a run may reach, default
# 40000000), BE_CC (default powerpc64-linux-gnu-gcc). Needs git, gcc, python3, aarch64-linux-gnu-gcc, qemu-aarch64,
# the BE compiler, powerpc64-linux-gnu-objdump and qemu-ppc64 (the lanes container). Nothing is written in the repo.
set -eu
set -o pipefail
test "$#" = 1 || { echo "usage: bash tools/fpcost.sh <work dir>" >&2; exit 2; }
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
repo=$(cd "$here/.." && pwd -P)
BASE=${FPCOST_BASE:-17b96d2}
CAP=${FPCOST_CAP:-40000000}
BE_CC=${BE_CC:-powerpc64-linux-gnu-gcc}
BE_OBJDUMP=${BE_OBJDUMP:-powerpc64-linux-gnu-objdump}
for tool in git gcc python3 aarch64-linux-gnu-gcc qemu-aarch64 "$BE_CC" "$BE_OBJDUMP" qemu-ppc64; do
  command -v "$tool" > /dev/null 2>&1 || { echo "fpcost: $tool not found" >&2; exit 2; }
done
mkdir -p "$1"
w=$(cd "$1" && pwd -P)
rm -rf "$w/base" "$w/now" "$w/run" "$w/cal" "$w/elf"
mkdir -p "$w/base" "$w/now" "$w/run" "$w/cal" "$w/elf"
die() { echo "fpcost: $*" >&2; exit 1; }

# count <binary>: PPC64 instructions executed, from the fixed folder $w/run, under an empty environment
count() {
  local n
  cp "$1" "$w/run/cfbench"
  n=$(cd "$w/run" && env -i qemu-ppc64 -one-insn-per-tb -d exec -D /dev/stderr ./cfbench 2>&1 > /dev/null \
    | grep -c '^Trace') || die "qemu-ppc64 or the count failed for $1"
  rm -f "$w/run/cfbench"
  test "$n" -gt 0 && test "$n" -le "$CAP" || die "$1 ran $n instructions (the cap is $CAP)"
  echo "$n"
}

# 1. Calibration: 4 + 3 x 8 + 3 = 31 instructions (64-bit ELFv1: _start is a function descriptor)
cat > "$w/cal/cal.S" << 'EOF'
  .section ".opd", "aw"
  .align 3
  .globl _start
_start:
  .quad ._start, .TOC.@tocbase, 0
  .text
._start:
  bl 1f              # 1
1:
  mflr 9             # 2
  addi 9, 9, g - 1b  # 3
  li 30, 3           # 4
2:
  bl f               # each of 3 iterations: 8
  mtctr 9
  bctrl
  addi 30, 30, -1
  cmpdi 30, 0
  bne 2b
  li 0, 1            # exit(0): 3
  li 3, 0
  sc
f:
  blr
g:
  blr
EOF
"$BE_CC" -nostdlib -static -o "$w/cal/cal" "$w/cal/cal.S" || die "the calibration program does not build"
n=$(count "$w/cal/cal")
test "$n" = 31 || die "the calibration program counts $n instructions, not 31"
echo "calibration: 31 instructions counted as $n"
printf 'int main(void)\n{\n  return 0;\n}\n' > "$w/cal/empty.c"
"$BE_CC" -std=c11 -O2 -mcpu=cell -static -o "$w/cal/empty" "$w/cal/empty.c" || die "the empty program does not build"
echo "startup (an empty main): $(count "$w/cal/empty")"

# 2. cfbench's ELF and map, as tests/translator/regenerate.sh builds them (CFLAGS_LIBC)
CFLAGS_LIBC="-std=c11 -O2 -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -fno-stack-protector -mbranch-protection=none -fno-pic -fno-tree-vectorize"
# shellcheck disable=SC2086
aarch64-linux-gnu-gcc $CFLAGS_LIBC -c -o "$w/elf/cfbench.o" "$repo/tests/translator/libsrc/cfbench.c"
aarch64-linux-gnu-gcc -static -no-pie -Wl,--build-id=none -Wl,-Map="$w/elf/cfbench.map" -o "$w/elf/cfbench.elf" \
  "$w/elf/cfbench.o"
qemu-aarch64 "$w/elf/cfbench.elf" < /dev/null > "$w/elf/qemu.txt"
cmp -s "$w/elf/qemu.txt" "$repo/tests/translator/expected/cfbench.txt" || die "cfbench's output differs from expected"

# 3. The two translators, and the two big-endian builds
(cd "$repo" && git archive "$BASE" translator) | tar -xf - -C "$w/base"
mkdir -p "$w/now/translator" && cp -R "$repo/translator/." "$w/now/translator/"
export PYTHONDONTWRITEBYTECODE=1
declare -A total
for t in base now; do
  python3 "$w/$t/translator/recomp.py" "$w/elf/cfbench.elf" "$w/$t/cfbench.c" --map "$w/elf/cfbench.map"
  printf '#include "%s/translator/runtime/runtime.c"\n#include "%s/cfbench.c"\n' "$w/$t" "$w/$t" > "$w/$t/main.c"
  "$BE_CC" -std=c11 -O2 -mcpu=cell -Wall -Wextra -Werror -static -o "$w/$t/prog" "$w/$t/main.c" \
    || die "the $t build failed"
  qemu-ppc64 "$w/$t/prog" < /dev/null > "$w/$t/out.txt"
  cmp -s "$w/$t/out.txt" "$w/elf/qemu.txt" || die "the $t build's output differs from QEMU's"
  "$BE_OBJDUMP" -d "$w/$t/prog" > "$w/$t/prog.dis"
  # ELFv1 code symbols start with a dot; rt_fatal is not an FP helper
  calls=$(grep -oE '\sbl\s+[0-9a-f]+ <\.?(rt_f|f_)[A-Za-z0-9_.]*>' "$w/$t/prog.dis" | sed 's/.*<\.\{0,1\}\(.*\)>/\1/' \
    | grep -v '^rt_fatal$' | sort | uniq -c \
    | awk '{printf " %s %s", $2, $1; n += $1} END {printf " (total %d)", n}') || true
  echo "bl into FP helpers, $t:${calls}"
  total[$t]=$(count "$w/$t/prog")
done

# 4. The denominator: base's --count translation, run on the host
python3 "$w/base/translator/recomp.py" --count "$w/elf/cfbench.elf" "$w/base/cfbench_count.c" --map "$w/elf/cfbench.map"
cat > "$w/base/count.c" << EOF
#include "$w/base/translator/runtime/runtime.c"
#include "$w/base/cfbench_count.c"
#include <stdlib.h>
static void report(void)
{
  fflush(stdout);
  for (unsigned i = 0; i < rt_count_ncalls; i++)
    fprintf(stderr, "%s %llu\n", rt_count_call_names[i], (unsigned long long)rt_count_calls[i]);
}
__attribute__((constructor)) static void at_exit(void)
{
  atexit(report);
}
EOF
gcc -std=c11 -O2 -o "$w/base/count" "$w/base/count.c" -lm || die "the base --count build failed"
"$w/base/count" < /dev/null > /dev/null 2> "$w/base/calls.txt"
fp=$(awk '$1 ~ /^rt_f(add|sub|mul|div|cmp)_[sd]$/ {n += $2} END {print n + 0}' "$w/base/calls.txt")
test "$fp" -gt 0 || die "no FADD, FSUB, FMUL, FDIV or FCMP counted"
echo "base --count: $(awk '$1 ~ /^rt_f(add|sub|mul|div|cmp)_[sd]$/ {printf "%s %s ", $1, $2}' "$w/base/calls.txt")"

b=${total[base]} a=${total[now]}
echo "before: $b"
echo "after: $a"
echo "fp_insns: $fp"
awk -v b="$b" -v a="$a" -v f="$fp" 'BEGIN {printf "saved_per_fp: %.2f\n", (b - a) / f}'
awk -v b="$b" -v a="$a" 'BEGIN {printf "ratio: %.3f\n", b / a}'
