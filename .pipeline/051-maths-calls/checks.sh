# The checks of ticket 051, read by tools/checks.sh, which runs the lanes and the common checks.
#   PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh 051-maths-calls'

SCOPE=(translator/recomp.py translator/runtime/libc.c translator/runtime/files.c translator/runtime/guest.h
  translator/runtime/runtime.c
  tests/translator/src/simd4.S tests/translator/fpgen.py tests/translator/regenerate.sh
  tests/translator/generated/simd4.c tests/translator/expected/simd4.txt
  'tests/host/xlat_simd4*' 'tests/big-endian/xlat_simd4*' 'tests/host/nx_libc_test*' 'tests/big-endian/nx_libc_test*'
  'tests/host/xlat_refused*'
  'tests/switch/maths/*' 'tests/switch-host/xlat_maths*' 'tests/switch-ps3-emulator/maths_frames*'
  docs/translator.md docs/third-party.md)
REMOVED_TESTS=()
NO_EXPECTED=()
CHANGED_EXPECTED=()
PACKAGES=()
# The tests of ps3-emulator that compile translator/runtime. switch-ps3-emulator always runs whole.
PS3_TESTS=(heap_budget xlat_cthreads xlat_cthreads_lse)

ticket_before() {
  local name
  # The functions that the plan names, each with its hash.
  for name in powf expf hypotf sqrtf atan2f fmodf tanhf atanf sqrt atan2 lroundf logf log2f exp2f floorf ceilf roundf truncf \
    cbrtf pow exp log hypot fmod tanh atan asinf acosf strcspn srand; do
    grep -qE "^$name [0-9a-f]{16}\$" tests/switch-host/xlat_maths.expected || bad "xlat_maths does not test $name"
  done
  return 0
}

# Jobs that do not depend on each other, 6 at once: the processors of a complete run, whose lanes are over by then. Each has a folder outside the repo, and has
# passed when it leaves a file there named ok. Nothing made from a libnx program stays: the folder is removed.
ticket_after() {
  local work name
  work=$(mktemp -d) || { bad "no work folder"; return 0; }
  mkdir "$work/base" && git archive "$BASE" translator | tar xf - -C "$work/base" || bad "cannot read the base's translator"

  # The base's translator and this one give the same C for the same ELF.
  job_same() { # <test of the switch-host lane>
    local elf map
    bash "tests/switch-host/$1/generate.sh" "$OUT" || return 1
    elf=$(find "$OUT" -name '*.elf' | LC_ALL=C sort | head -n 1) map=$(find "$OUT" -name '*.map' | LC_ALL=C sort | head -n 1)
    python3 "$WORK/base/translator/recomp.py" "$elf" "$OUT/of-base.c" --nx-map "$map" || return 1
    python3 translator/recomp.py "$elf" "$OUT/of-ticket.c" --nx-map "$map" || return 1
    cmp "$OUT/of-base.c" "$OUT/of-ticket.c"
  }
  # xlat_maths with 100,000 numbers of each kind against QEMU's newlib.
  job_maths() { # x86-64 or ppc64
    MATHS_INPUTS=100000 bash tests/switch-host/xlat_maths/generate.sh "$OUT" || return 1
    build "$1" "$OUT/maths.c" && run "$1" > "$OUT/out.txt" || return 1
    test "$(wc -l < "$OUT/out.txt")" -eq "$(wc -l < tests/switch-host/xlat_maths.expected)" && cmp "$OUT/qemu.txt" "$OUT/out.txt"
  }
  # The random test of the instruction forms, on both byte orders, against QEMU.
  job_forms() { # <seed>
    python3 tests/translator/fpgen.py "$1" "$OUT/forms.S" || return 1
    aarch64-linux-gnu-gcc -nostdlib -static -no-pie -Wl,--build-id=none -I tests/translator -o "$OUT/forms.elf" "$OUT/forms.S" &&
      qemu-aarch64 "$OUT/forms.elf" > "$OUT/qemu.txt" && test "$(wc -l < "$OUT/qemu.txt")" -gt 9000 || return 1
    python3 translator/recomp.py "$OUT/forms.elf" "$OUT/forms.c" || return 1
    build x86-64 "$OUT/forms.c" && run x86-64 | cmp "$OUT/qemu.txt" - || return 1
    build ppc64 "$OUT/forms.c" && run ppc64 | cmp "$OUT/qemu.txt" -
  }
  # The PowerPC instructions of a call: 64 calls between two calls of rand, less those of the same loop without the call.
  job_cost() {
    local marker
    printf '%s\n' '#include <math.h>' '#include <stdio.h>' '#include <stdlib.h>' 'static volatile float result;' \
      '#define EACH(e) rand(); for (int i = 0; i < 64; i++) { result = e; }' \
      'int main(void)' '{' '  static float a[64];' '  unsigned s = 12345;' \
      '  for (int i = 0; i < 64; i++) { s = s * 1103515245u + 12345u; a[i] = (float)(s >> 16) / 16384.0f; }' \
      '  EACH(a[i]) EACH(sqrtf(a[i])) EACH(tanhf(a[i])) rand();' '  puts("end");' '  return 0;' '}' > "$OUT/cost.c"
    switch_program cost || return 1
    printf '%s\n' '#include "guest.h"' '__attribute__((noipa)) void rt_c_rand(guest_cpu *cpu, uint64_t at);' > "$OUT/marker.h"
    build ppc64 "$OUT/cost.c.out" -mcpu=cell -include "$OUT/marker.h" || return 1
    marker=$(powerpc64-linux-gnu-nm "$OUT/ppc64" | awk '$3 == "rt_c_rand" { print $1 }')
    marker=$(powerpc64-linux-gnu-objdump -s -j .opd --start-address="0x$marker" --stop-address="$(printf '0x%x' $((0x$marker + 8)))" \
      "$OUT/ppc64" | tail -n 1 | awk '{ print $2 $3 }')
    env -i "$(command -v qemu-ppc64)" -one-insn-per-tb -d exec -D /dev/stderr "$OUT/ppc64" 2>&1 > /dev/null |
      awk -F/ -v m="$marker" '/^Trace/ { n++; if ($2 == m) { print n; n = 0 } }' > "$OUT/counts"
    awk 'NR > 1 { n[NR - 1] = $1 } END { s = (n[2] - n[1]) / 64; t = (n[3] - n[1]) / 64
      printf "sqrtf %.0f, tanhf %.0f PowerPC instructions a call\n", s, t
      exit !(NR == 4 && s > 50 && s <= 350 && t > 50 && t <= 1300) }' "$OUT/counts"
  }
  # A maths function that is only used through a pointer is named when the program is translated.
  job_note() {
    printf '%s\n' '#include <math.h>' '#include <stdio.h>' 'static float (*const table[])(float) = {expf, tanhf, sinf};' \
      'int main(int n, char **v)' '{' '  (void)v;' '  puts(tanhf((float)n) > table[n & 1](1) ? "yes" : "no");' '  return 0;' '}' > "$OUT/note.c"
    switch_program note || return 1
    grep 'recomp: note: ' "$OUT/said" > "$OUT/notes"
    test "$(wc -l < "$OUT/notes")" -eq 1 && grep -q 'the address of expf,' "$OUT/notes"
  }

  switch_program() { # <name>: $OUT/<name>.c for libnx, translated into $OUT/<name>.c.out; what the translator says is in $OUT/said
    local kit=/opt/devkitpro arch='-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE'
    # shellcheck disable=SC2086
    DEVKITPRO=$kit $kit/devkitA64/bin/aarch64-none-elf-gcc -O2 -fno-builtin -fno-tree-vectorize $arch -specs=$kit/libnx/switch.specs \
      -Wl,-Map,"$OUT/$1.map" -o "$OUT/$1.elf" "$OUT/$1.c" -L$kit/libnx/lib -lnx -lm || return 1
    python3 translator/recomp.py "$OUT/$1.elf" "$OUT/$1.c.out" --nx-map "$OUT/$1.map" 2> "$OUT/said"
  }
  build() { # x86-64 or ppc64, <generated C>, more options...
    local cpu=$1 from=$2 gcc=gcc
    shift 2
    test "$cpu" = x86-64 || gcc='powerpc64-linux-gnu-gcc -static'
    printf '#include "runtime.c"\n#include "%s"\n' "$from" > "$OUT/$cpu.c"
    $gcc -std=c11 -O2 -I translator/runtime "$@" -o "$OUT/$cpu" "$OUT/$cpu.c"
  }
  run() { if test "$1" = x86-64; then "$OUT/x86-64"; else qemu-ppc64 "$OUT/ppc64"; fi; }
  job() { # <kind> <argument>
    OUT=$WORK/$1.$2
    mkdir "$OUT" && "job_$1" "$2" > "$OUT.log" 2>&1 && touch "$OUT.ok"
    rm -rf "$OUT"
  }
  export -f job job_same job_maths job_forms job_cost job_note switch_program build run
  {
    printf 'maths ppc64\nmaths x86-64\nforms 1\nforms 2\nforms 3\ncost sqrtf\nnote expf\n'
    # Every program of the lane that the base has; breakout_count is breakout.
    for name in nxhello breakout sdlaudio sdlcolours sdlfiles sdlinput sdlrender sdlsave sdlsurface sdlview \
      sdlwindow starfall starfall_boss; do echo "same xlat_$name"; done
  } > "$work/jobs"
  WORK=$work PYTHONDONTWRITEBYTECODE=1 xargs -P "${JOBS:-6}" -L 1 bash -c 'job "$1" "$2"' _ < "$work/jobs"
  while read -r name; do
    name=${name/ /.}
    cp "$work/$name.log" "$LOGS/ticket.$name.log"
    test -e "$work/$name.ok" || bad "$name failed: $(tail -n 3 "$work/$name.log")"
  done < "$work/jobs"
  cat "$LOGS/ticket.cost.sqrtf.log"
  rm -rf "$work"
  return 0
}
