#!/usr/bin/env bash
# Installs the prebuilt ps3dev SDK and NVIDIA's Cg Toolkit 3.1 (Linux x86-64 only).
#   bash tools/ps3dev-setup.sh          installs to /opt/ps3dev and /opt/cg
#   PS3DEV_PREFIX=<dir> bash ...        installs to <dir>/ps3dev and <dir>/cg instead
# Nothing is installed in the repo. A second run makes no network request. See docs/toolchain.md.
set -euo pipefail

TAG=nightly-2026-12-16
SDK_URL=https://github.com/ps3dev/ps3dev/releases/download/$TAG/ps3dev-linux-X64.tar.gz
SDK_SHA256=9093810820d58b06f3d28bcce138962a3f84e9c825a60e6add3664a15cf1d700
CG_URL=https://developer.download.nvidia.com/cg/Cg_3.1/Cg-3.1_April2012_x86_64.tgz
CG_SHA256=e8ff01e6cc38d1b3fd56a083f5860737dbd2f319a39037528fb1a74a89ae9878
STAMP=.ps3dev-setup-stamp

PREFIX=${PS3DEV_PREFIX:-/opt}

die() { echo "ps3dev-setup: $*" >&2; exit 1; }

# Host guard first: the prebuilt tools only run on Linux x86-64.
os=$(uname -s)
arch=$(uname -m)
if [ "$os" != Linux ] || [ "$arch" != x86_64 ]; then
  die "this recipe needs Linux x86-64; this host is $os $arch"
fi

# What is already installed? A folder without a matching stamp is never touched.
need_sdk=1
need_cg=1
check() { # <name> <folder> <stamp text> -> sets the need_ variable, or stops
  local name=$1 dir=$2 want=$3
  if [ -e "$dir" ]; then
    if [ -f "$dir/$STAMP" ] && [ "$(cat "$dir/$STAMP")" = "$want" ]; then
      echo "$name: already installed ($dir)"
      return 1
    fi
    die "$dir exists but is not this recipe's install; remove it and run again"
  fi
  return 0
}
check ps3dev "$PREFIX/ps3dev" "$TAG $SDK_SHA256" && need_sdk=1 || need_sdk=0
check cg "$PREFIX/cg" "Cg-3.1_April2012 $CG_SHA256" && need_cg=1 || need_cg=0
if [ "$need_sdk" = 0 ] && [ "$need_cg" = 0 ]; then exit 0; fi

command -v curl > /dev/null || die "curl is not installed"
command -v sha256sum > /dev/null || die "sha256sum is not installed"

TMP=$(mktemp -d)
STAGE=
cleanup() { rm -rf "$TMP"; if [ -n "$STAGE" ]; then rm -rf "$STAGE"; fi; }
trap cleanup EXIT

download() { # <name> <url> <sha256> -> $TMP/<name>.tgz, verified
  echo "$1: downloading $2"
  local t0=$SECONDS
  curl -fsSL -o "$TMP/$1.tgz" "$2" || die "$1: download failed"
  echo "$1: downloaded in $((SECONDS - t0)) s"
  local got
  got=$(sha256sum "$TMP/$1.tgz" | awk '{print $1}')
  [ "$got" = "$3" ] || die "$1: SHA-256 mismatch (got $got, want $3)"
}
[ "$need_sdk" = 1 ] && download ps3dev "$SDK_URL" "$SDK_SHA256"
[ "$need_cg" = 1 ] && download cg "$CG_URL" "$CG_SHA256"

# Unpack next to the final place (same filesystem), so the last step is a rename.
mkdir -p "$PREFIX"
STAGE=$(mktemp -d "$PREFIX/.ps3dev-stage.XXXXXX")
if [ "$need_sdk" = 1 ]; then
  t0=$SECONDS
  tar -xzf "$TMP/ps3dev.tgz" -C "$STAGE"
  [ -x "$STAGE/ps3dev/ppu/bin/ppu-gcc" ] || die "ps3dev: the archive has no ppu/bin/ppu-gcc"
  echo "$TAG $SDK_SHA256" > "$STAGE/ps3dev/$STAMP"
  rm -f "$TMP/ps3dev.tgz"
  echo "ps3dev: unpacked in $((SECONDS - t0)) s"
fi
if [ "$need_cg" = 1 ]; then
  t0=$SECONDS
  mkdir "$STAGE/cg"
  tar -xzf "$TMP/cg.tgz" -C "$STAGE/cg"
  [ -f "$STAGE/cg/usr/lib64/libCg.so" ] || die "cg: the archive has no usr/lib64/libCg.so"
  echo "Cg-3.1_April2012 $CG_SHA256" > "$STAGE/cg/$STAMP"
  rm -f "$TMP/cg.tgz"
  echo "cg: unpacked in $((SECONDS - t0)) s"
fi

# Install only the libraries ldd reports missing for the prebuilt tools (checked in the staged copy).
cgdir=$PREFIX/cg
[ "$need_cg" = 1 ] && cgdir=$STAGE/cg
sdkdir=$PREFIX/ps3dev
[ "$need_sdk" = 1 ] && sdkdir=$STAGE/ps3dev
missing=$(
  export LD_LIBRARY_PATH="$cgdir/usr/lib64"
  find "$sdkdir/bin" "$sdkdir/ppu/bin" "$sdkdir/ppu/libexec" -type f -perm -u+x 2> /dev/null \
    | { cat; echo "$cgdir/usr/bin/cgc"; } | while read -r f; do ldd "$f" 2> /dev/null; done \
    | awk '/not found/ {print $1}' | sort -u
)
if [ -n "$missing" ]; then
  pkgs=
  for lib in $missing; do
    case $lib in
      libstdc++.so.6) p=libstdc++6 ;;
      libgcc_s.so.1) p=libgcc-s1 ;;
      libz.so.1) p=zlib1g ;;
      libgmp.so.10) p=libgmp10 ;;
      libmpfr.so.6) p=libmpfr6 ;;
      libmpc.so.3) p=libmpc3 ;;
      libisl.so.*) p=libisl23 ;;
      libexpat.so.1) p=libexpat1 ;;
      libzstd.so.1) p=libzstd1 ;;
      liblzma.so.5) p=liblzma5 ;;
      libtinfo.so.6 | libncurses.so.6) p=libncurses6 ;;
      libreadline.so.8) p=libreadline8 ;;
      libGL.so.1) p=libgl1 ;;
      libGLU.so.1) p=libglu1-mesa ;;
      libX11.so.6) p=libx11-6 ;;
      *) die "the prebuilt tools need $lib and this recipe has no package for it" ;;
    esac
    pkgs="$pkgs $p"
  done
  echo "installing missing libraries ($missing) with apt-get:$pkgs"
  # shellcheck disable=SC2086
  apt-get install -y --no-install-recommends $pkgs > "$TMP/apt.log" 2>&1 \
    || { apt-get update > "$TMP/apt.log" 2>&1 && apt-get install -y --no-install-recommends $pkgs >> "$TMP/apt.log" 2>&1; } \
    || { tail -n 20 "$TMP/apt.log" >&2; die "apt-get could not install:$pkgs"; }
fi

# Last step: rename into place.
if [ "$need_sdk" = 1 ]; then mv "$STAGE/ps3dev" "$PREFIX/ps3dev"; echo "ps3dev: installed in $PREFIX/ps3dev"; fi
if [ "$need_cg" = 1 ]; then mv "$STAGE/cg" "$PREFIX/cg"; echo "cg: installed in $PREFIX/cg"; fi
