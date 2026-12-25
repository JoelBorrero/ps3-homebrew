#!/usr/bin/env bash
# Generates xlat_maths's C (ticket 051; run by tools/host-lane.sh, and by tests/switch-ps3-emulator/maths_frames): copies
# tests/switch/maths into <out dir>/src and builds it there with devkitA64, checks that recomp.py --stats reports
# 'unsupported: 0', and translates the ELF with recomp.py --nx-map into <out dir>/maths.c, which main.c includes. Checks
# that this C has direct calls, and that the translator warns about note/note.c, a program with a useless pointer. Then
# links the same object with qemu/start.c against devkitA64's libm.a and libc.a, runs that under qemu-aarch64 into
# <out dir>/qemu.txt, and compares it with the expected file: newlib's own code is the reference, and it must not have
# changed. MATHS_INPUTS=<n> in the environment gives each function n numbers of a kind, not 2,000: the committed file does not hold
# then, so nothing is compared, and the caller compares with qemu.txt.
# Needs devkitPro at $DEVKITPRO (default /opt/devkitpro, the devkitpro-opt volume; see docs/switch-toolchain.md) and
# qemu-aarch64. Nothing is written in the repo: the ELFs, the map and the C hold newlib's code and build paths.
#   bash tests/switch-host/xlat_maths/generate.sh <out dir>
set -eu
test "$#" = 1 || { echo "usage: bash generate.sh <out dir>" >&2; exit 2; }
repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd -P)
out=$(cd "$1" && pwd -P)
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
gcc=$DEVKITPRO/devkitA64/bin/aarch64-none-elf-gcc
test -x "$gcc" || {
  echo "generate: no devkitA64 at $DEVKITPRO (mount the devkitpro-opt volume; see docs/switch-toolchain.md)" >&2
  exit 1
}
command -v qemu-aarch64 > /dev/null 2>&1 || { echo "generate: qemu-aarch64 not found" >&2; exit 1; }
# Only the sources: a stale build/ or ELF would be tested instead.
rm -rf "$out/src"
mkdir "$out/src"
cp -R "$repo/tests/switch/maths/Makefile" "$repo/tests/switch/maths/source" "$repo/tests/switch/maths/qemu" \
  "$repo/tests/switch/maths/note" "$out/src/"
make -C "$out/src" MATHS_INPUTS="${MATHS_INPUTS:-}" > "$out/make.log" 2>&1 || { cat "$out/make.log" >&2; exit 1; }
elf=$out/src/maths.elf
map=$out/src/build/maths.map
python3 "$repo/translator/recomp.py" --stats "$elf" --nx-map "$map" > "$out/stats.txt"
tail -n 1 "$out/stats.txt" | grep -qx 'unsupported: 0' || {
  echo "generate: recomp.py --stats does not report 'unsupported: 0':" >&2
  cat "$out/stats.txt" >&2
  exit 1
}
python3 "$repo/translator/recomp.py" "$elf" "$out/maths.c" --nx-map "$map"
grep -qE 'chunk_[0-9a-f]+\(cpu\); if \(cpu->pc != ' "$out/maths.c" || {
  echo "generate: no maths function is called directly (docs/translator.md, \"Maths and C calls (051)\")" >&2
  exit 1
}
arch=(-march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE) # the Makefile's
# The translator names the one function of note.c that works only when it is called by name, and no other.
"$gcc" -std=gnu11 -O2 -Wall -Wextra -Werror -fno-builtin "${arch[@]}" -specs="$DEVKITPRO/libnx/switch.specs" \
  -Wl,-Map,"$out/note.map" -o "$out/note.elf" "$out/src/note/note.c" -L"$DEVKITPRO/libnx/lib" -lnx -lm
python3 "$repo/translator/recomp.py" "$out/note.elf" "$out/note.c" --nx-map "$out/note.map" 2> "$out/note.txt"
case $(cat "$out/note.txt") in
  *$'\n'*) notes=more ;;
  'recomp: note: the program takes the address of expf, '*) notes=right ;;
  *) notes=none ;;
esac
test "$notes" = right || {
  echo "generate: the translator does not say that expf, and only expf, is no use through a pointer. It says:" >&2
  cat "$out/note.txt" >&2
  exit 1
}
# The reference. The Makefile's -march and -fPIE, so that -print-file-name gives the libm.a the ELF has.
"$gcc" -std=gnu11 -O2 -Wall -Wextra -Werror -fno-builtin "${arch[@]}" -c -o "$out/start.o" "$out/src/qemu/start.c"
"$gcc" "${arch[@]}" -nostartfiles -nostdlib -static -Wl,--gc-sections -o "$out/bare.elf" "$out/start.o" "$out/src/build/maths.o" \
  -Wl,--start-group "$("$gcc" "${arch[@]}" -print-file-name=libm.a)" "$("$gcc" "${arch[@]}" -print-file-name=libc.a)" \
  -lgcc -Wl,--end-group
qemu-aarch64 "$out/bare.elf" > "$out/qemu.txt"
if [ -z "${MATHS_INPUTS:-}" ]; then
  diff "$repo/tests/switch-host/xlat_maths.expected" "$out/qemu.txt" >&2 || {
    echo "generate: devkitA64's newlib does not give the expected file" >&2
    exit 1
  }
fi
