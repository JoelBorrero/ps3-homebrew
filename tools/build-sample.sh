#!/usr/bin/env bash
# Builds one PSL1GHT sample into an ELF, a SELF and a PKG, against the SDK's bundled PSL1GHT.
#   bash tools/build-sample.sh <workdir> [sample]     sample defaults to samples/graphics/rsxtest
# The sample's sources come from PSL1GHT at the pinned commit, fetched with git into <workdir>/PSL1GHT. Needs
# tools/ps3dev-setup.sh to have run. Ends with the lines elapsed:, elf:, self: and pkg: (absolute paths).
set -euo pipefail

PSL1GHT_REPO=https://github.com/ps3dev/PSL1GHT.git
PSL1GHT_COMMIT=17aa4365e5697663491f524bab9027ffa03ff74c

die() { echo "build-sample: $*" >&2; exit 1; }
[ $# -ge 1 ] || die "usage: build-sample.sh <workdir> [sample]"
sample=${2:-samples/graphics/rsxtest}

# Always, since ppu-gcc on PATH does not mean that the rest of the SDK's environment is set.
# shellcheck source=tools/ps3dev-env.sh
source "$(dirname "${BASH_SOURCE[0]}")/ps3dev-env.sh"
command -v ppu-gcc > /dev/null 2>&1 || die "ppu-gcc not found; run tools/ps3dev-setup.sh first"

mkdir -p "$1"
work=$(cd "$1" && pwd -P)
src=$work/PSL1GHT

if [ -e "$src" ]; then
  have=$(git -C "$src" rev-parse HEAD 2> /dev/null || true)
  [ "$have" = "$PSL1GHT_COMMIT" ] || die "$src is at '${have:-no commit}', not $PSL1GHT_COMMIT; remove it and run again"
  echo "PSL1GHT: reusing $src"
else
  tmp=$work/PSL1GHT.tmp
  rm -rf "$tmp"
  git init -q "$tmp"
  git -C "$tmp" fetch -q --depth 1 "$PSL1GHT_REPO" "$PSL1GHT_COMMIT" || { rm -rf "$tmp"; die "git fetch failed"; }
  git -C "$tmp" checkout -q FETCH_HEAD
  [ "$(git -C "$tmp" rev-parse HEAD)" = "$PSL1GHT_COMMIT" ] || { rm -rf "$tmp"; die "fetched the wrong commit"; }
  mv "$tmp" "$src"
fi

dir=$src/$sample
[ -f "$dir/Makefile" ] || die "no Makefile in $dir"
name=$(basename "$dir")

# PSL1GHT stays pointed at the SDK (see ps3dev-env.sh); only the sample's sources come from the clone.
t0=$SECONDS
make -C "$dir" pkg
echo "elapsed: $((SECONDS - t0)) s"
echo "elf: $dir/$name.elf"
echo "self: $dir/$name.self"
echo "pkg: $dir/$name.pkg"
