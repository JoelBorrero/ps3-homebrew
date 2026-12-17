#!/usr/bin/env bash
# Regenerates the translator's committed test files (see docs/translator.md):
#   tests/translator/generated/<name>.c     the translator's output for tests/translator/src/<name>.S
#   tests/translator/expected/<name>.txt    the original's stdout under qemu-aarch64 (it must exit 0)
#   tests/{host,big-endian}/xlat_<name>/main.c and xlat_<name>.expected, the lane tests
# Needs aarch64-linux-gnu-gcc and qemu-aarch64 (tools/cross-setup.sh) and python3; run it in the lanes container.
# It finds the repo from its own location, so it also works in a copy. The .elf files are built in a temporary
# folder and never kept.
set -eu

here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
repo=$(cd "$here/../.." && pwd -P)
cd "$repo"

PROGS="arith logic muldiv branch loops"
for tool in aarch64-linux-gnu-gcc qemu-aarch64 python3; do
  command -v "$tool" > /dev/null 2>&1 || { echo "regenerate: $tool not found; run: bash tools/cross-setup.sh" >&2; exit 2; }
done

W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
export PYTHONDONTWRITEBYTECODE=1

mkdir -p tests/translator/generated tests/translator/expected
for p in $PROGS; do
  aarch64-linux-gnu-gcc -nostdlib -static -no-pie -Wl,--build-id=none -I tests/translator -o "$W/$p.elf" \
    "tests/translator/src/$p.S"
  rc=0
  timeout 60 qemu-aarch64 "$W/$p.elf" < /dev/null > "$W/$p.txt" || rc=$?
  if [ "$rc" != 0 ]; then
    echo "regenerate: $p exits $rc under qemu-aarch64" >&2
    exit 1
  fi
  python3 translator/recomp.py "$W/$p.elf" "tests/translator/generated/$p.c"
  cp "$W/$p.txt" "tests/translator/expected/$p.txt"
  for lane in host big-endian; do
    mkdir -p "tests/$lane/xlat_$p"
    printf '#include "../../../translator/runtime/runtime.c"\n#include "../../../tests/translator/generated/%s.c"\n' \
      "$p" > "tests/$lane/xlat_$p/main.c"
    cp "$W/$p.txt" "tests/$lane/xlat_$p.expected"
  done
  echo "regenerate: $p ($(wc -l < "$W/$p.txt") lines)"
done
