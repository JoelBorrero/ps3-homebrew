#!/usr/bin/env bash
# Builds and translates the owner's store-buffering report (ticket 033; docs/translator.md, "On the PS3 (033)"):
#   bash tests/translator/sb-build.sh <out folder>
# Compiles tests/translator/libsrc/cthreads.c with -DCTHREADS_SB_REPORT (so it also prints the count of forbidden
# store-buffering outcomes) and the flags tests/translator/regenerate.sh uses for cthreads (CFLAGS_LIBC and
# CFLAGS_THREADS there: keep both in step), links it with a map, and translates it with recomp.py --map into
# <out folder>/cthreads.c. Used by `make pkg CTHREADS_SB_REPORT=1` in tests/ps3-emulator/xlat_cthreads. Needs
# aarch64-linux-gnu-gcc and python3 (the lanes container). The output is never committed: the committed
# generated/cthreads.c is regenerate.sh's, without the report.
set -eu

[ "$#" = 1 ] || { echo "usage: sb-build.sh <out folder>" >&2; exit 2; }
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
repo=$(cd "$here/../.." && pwd -P)
out=$1
for tool in aarch64-linux-gnu-gcc python3; do
  command -v "$tool" > /dev/null 2>&1 || { echo "sb-build: $tool not found; run: bash tools/cross-setup.sh" >&2; exit 2; }
done

CFLAGS_LIBC="-std=c11 -O2 -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -fno-stack-protector -mbranch-protection=none -fno-pic -fno-tree-vectorize"
CFLAGS_THREADS="-pthread -mno-outline-atomics"

W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
export PYTHONDONTWRITEBYTECODE=1
mkdir -p "$out"
# shellcheck disable=SC2086
aarch64-linux-gnu-gcc $CFLAGS_LIBC $CFLAGS_THREADS -DCTHREADS_SB_REPORT -c -o "$W/cthreads.o" "$repo/tests/translator/libsrc/cthreads.c"
# shellcheck disable=SC2086
aarch64-linux-gnu-gcc -static -no-pie $CFLAGS_THREADS -Wl,--build-id=none -Wl,-Map="$W/cthreads.map" -o "$W/cthreads.elf" "$W/cthreads.o"
python3 "$repo/translator/recomp.py" "$W/cthreads.elf" "$out/cthreads.c" --map "$W/cthreads.map"
echo "sb-build: $out/cthreads.c (CTHREADS_SB_REPORT)"
