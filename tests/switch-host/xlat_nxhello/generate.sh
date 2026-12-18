#!/usr/bin/env bash
# Generates xlat_nxhello's C (ticket 024; run by tools/host-lane.sh): builds 005's libnx hello world
# (tests/switch/hello) with devkitA64 in <out dir> and translates it with recomp.py --nx-map into <out dir>/nxhello.c,
# which main.c includes. Needs devkitPro at $DEVKITPRO (default /opt/devkitpro, the devkitpro-opt volume; see
# docs/switch-toolchain.md). Nothing is written in the repo: the ELF, its map and the C carry newlib's build paths.
#   bash tests/switch-host/xlat_nxhello/generate.sh <out dir>
set -eu
test "$#" = 1 || { echo "usage: bash generate.sh <out dir>" >&2; exit 2; }
repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd -P)
out=$(cd "$1" && pwd -P)
export DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
test -x "$DEVKITPRO/devkitA64/bin/aarch64-none-elf-gcc" || {
  echo "generate: no devkitA64 at $DEVKITPRO (mount the devkitpro-opt volume; see docs/switch-toolchain.md)" >&2
  exit 1
}
# Only the sources: tools/switch-build.sh builds in place, and a stale build/ or ELF there would be tested instead.
rm -rf "$out/hello"
mkdir "$out/hello"
cp -R "$repo/tests/switch/hello/Makefile" "$repo/tests/switch/hello/source" "$out/hello/"
make -C "$out/hello" > "$out/make.log" 2>&1 || { cat "$out/make.log" >&2; exit 1; }
python3 "$repo/translator/recomp.py" "$out/hello/hello.elf" "$out/nxhello.c" --nx-map "$out/hello/build/hello.map"
