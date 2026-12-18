#!/usr/bin/env bash
# Build a libnx (Switch homebrew) project with devkitA64, inside devkitPro's Docker image pinned by digest (005).
#   bash tools/switch-build.sh <dir>        runs make in <dir>; prints the .elf and .nro sizes and the map file
#   bash tools/switch-build.sh clean <dir>  runs make clean in <dir>
# <dir> holds a libnx Makefile whose TARGET is fixed (see tests/switch/hello). The folder is always mounted at
# /project: the ELF's debug info holds that path, so the same sources give the same bytes only with that mount.
# Never pulls: a missing image exits 2 with the command to pull it. Exit 1: make failed. See docs/switch-toolchain.md.
# Works with macOS's bash 3.2.
set -u

IMAGE=devkitpro/devkita64@sha256:1fc388c3a0d34bd2045a6dadcb1020e069d5f876a187fd705de14b4440c00282
PLATFORM=linux/amd64

usage() {
  echo "usage: bash tools/switch-build.sh [clean] <dir>" >&2
  exit 2
}

mode=build
if test "$#" = 2 && test "$1" = clean; then
  mode=clean
  shift
fi
test "$#" = 1 || usage

if ! dir=$(CDPATH= cd -- "$1" > /dev/null 2>&1 && pwd -P); then
  echo "switch-build: no such folder: $1" >&2
  exit 2
fi
test -f "$dir/Makefile" || { echo "switch-build: no Makefile in $dir" >&2; exit 2; }

command -v docker > /dev/null 2>&1 || { echo "switch-build: docker not found; install Docker and start it" >&2; exit 2; }
docker info > /dev/null 2>&1 || { echo "switch-build: docker is not running; start it and try again" >&2; exit 2; }
if ! docker image inspect "$IMAGE" > /dev/null 2>&1; then
  echo "switch-build: image not present; pull it with: docker pull --platform $PLATFORM $IMAGE" >&2
  exit 2
fi

run_make() {
  docker run --rm --pull=never --platform "$PLATFORM" --user "$(id -u):$(id -g)" \
    -v "$dir:/project" -w /project "$IMAGE" make "$@"
}

if test "$mode" = clean; then
  run_make clean || { echo "switch-build: make clean failed in $dir" >&2; exit 1; }
  exit 0
fi

run_make || { echo "switch-build: make failed in $dir" >&2; exit 1; }

# The Makefile's TARGET names the outputs.
target=$(sed -nE 's/^TARGET[[:space:]]*:=[[:space:]]*([^[:space:]]+)[[:space:]]*$/\1/p' "$dir/Makefile" | head -n 1)
test -n "$target" || { echo "switch-build: no 'TARGET := <name>' line in $dir/Makefile" >&2; exit 1; }
for ext in elf nro; do
  f="$dir/$target.$ext"
  test -s "$f" || { echo "switch-build: make made no $target.$ext" >&2; exit 1; }
  echo "switch-build: $target.$ext $(wc -c < "$f" | tr -d ' ')"
done
test -s "$dir/build/$target.map" || { echo "switch-build: make made no build/$target.map" >&2; exit 1; }
echo "switch-build: $target.map"
