#!/usr/bin/env bash
# Installs RPCS3 (a PS3 emulator) for the PS3 emulator lane: the pinned Linux x86-64 AppImage, unpacked, to
# $RPCS3_PREFIX/rpcs3 (default /opt). Run once:   bash tools/rpcs3-setup.sh
# Also makes sure the Ubuntu package libegl1 is installed (RPCS3 needs it). A second run makes no network request and
# prints "rpcs3: already installed". The prefix must not be under /tmp or $TMPDIR: RPCS3 refuses to run from a
# temporary location. No firmware is downloaded or needed. See docs/rpcs3.md.
set -euo pipefail

VERSION=0.0.44-20772-5a561078
COMMIT=5a56107830e2331ec1907661adea9be0ec016ac5
APPIMAGE=rpcs3-v0.0.44-20772-5a561078_linux64.AppImage
URL=https://github.com/RPCS3/rpcs3-binaries-linux/releases/download/build-$COMMIT/$APPIMAGE
SHA256=ac9b944fb2a3ee8100410792a3331752a4d046d5bae6979061e08dac0895c615

die() { echo "rpcs3-setup: $*" >&2; exit 1; }

# Host guard first, before any network use.
os=$(uname -s)
arch=$(uname -m)
if [ "$os" != Linux ] || [ "$arch" != x86_64 ]; then
  die "this recipe needs Linux x86-64; this host is $os $arch"
fi

prefix=${RPCS3_PREFIX:-/opt}
dest=$prefix/rpcs3
under() { # <path> <folder> -> 0 when path is the folder or inside it
  local p f
  p=$(realpath -m -- "$1")
  f=$(realpath -m -- "$2")
  [ "$p" = "$f" ] || [ "${p#"$f"/}" != "$p" ]
}
for tmpdir in /tmp "${TMPDIR:-}"; do
  if [ -n "$tmpdir" ] && under "$prefix" "$tmpdir"; then
    die "$prefix is under $tmpdir, a temporary location where RPCS3 refuses to run; use another RPCS3_PREFIX"
  fi
done

# libegl1, on every run. apt-get as root directly; otherwise through sudo -n, which drops the proxy variables.
if [ "$(dpkg-query -W -f='${Status}' libegl1 2> /dev/null || true)" != "install ok installed" ]; then
  export DEBIAN_FRONTEND=noninteractive
  if [ "$(id -u)" = 0 ]; then
    run_apt() { apt-get "$@"; }
  elif command -v sudo > /dev/null; then
    pass=(DEBIAN_FRONTEND=noninteractive)
    for v in http_proxy https_proxy no_proxy HTTP_PROXY HTTPS_PROXY NO_PROXY; do
      if [ -n "${!v:-}" ]; then pass+=("$v=${!v}"); fi
    done
    run_apt() { sudo -n env "${pass[@]}" apt-get "$@"; }
  else
    die "libegl1 is missing and this needs root: run as root, or install sudo with passwordless access"
  fi
  echo "rpcs3: apt-get update"
  rc=0
  out=$(run_apt update 2>&1) || rc=$?
  if [ "$rc" != 0 ] || printf '%s\n' "$out" | grep -qE 'Failed to fetch|^E:'; then
    printf '%s\n' "$out" | tail -n 20 >&2
    die "apt-get update failed"
  fi
  echo "rpcs3: apt-get install libegl1"
  rc=0
  out=$(run_apt install -y --no-install-recommends libegl1 2>&1) || rc=$?
  if [ "$rc" != 0 ]; then
    printf '%s\n' "$out" | tail -n 20 >&2
    die "apt-get install libegl1 failed"
  fi
fi

if [ -e "$dest" ]; then
  if [ -f "$dest/.stamp" ] && [ "$(cat "$dest/.stamp")" = "$SHA256" ]; then
    echo "rpcs3: already installed"
    exit 0
  fi
  die "$dest exists but is not this install (no stamp, or another SHA-256); move it away and run again"
fi

# Download, check, unpack. Any failure removes what this run made (including a prefix it created).
dl=
tmp=
made_prefix=0
cleanup() {
  [ -z "$dl" ] || rm -rf "$dl"
  [ -z "$tmp" ] || rm -rf "$tmp"
  if [ "$made_prefix" = 1 ] && [ ! -e "$dest" ]; then rmdir "$prefix" 2> /dev/null || true; fi
}
trap cleanup EXIT
if [ ! -d "$prefix" ]; then
  mkdir -p "$prefix" || die "cannot create $prefix"
  made_prefix=1
fi
dl=$(mktemp -d)
t0=$SECONDS
echo "rpcs3: downloading $APPIMAGE"
curl -fsSL -o "$dl/$APPIMAGE" "$URL" || die "download failed: $URL"
got=$(sha256sum "$dl/$APPIMAGE" | awk '{print $1}')
[ "$got" = "$SHA256" ] || die "SHA-256 of the download is $got, not $SHA256"
chmod +x "$dl/$APPIMAGE"
tmp=$(mktemp -d "$prefix/.rpcs3-setup.XXXXXX")
# --appimage-extract writes squashfs-root, which can be a symlink to the real folder (AppDir): move the real one.
(cd "$tmp" && "$dl/$APPIMAGE" --appimage-extract > /dev/null 2> "$dl/extract.log") \
  || { tail -n 5 "$dl/extract.log" >&2; die "unpacking the AppImage failed"; }
root=$(realpath "$tmp/squashfs-root")
[ -d "$root" ] && [ ! -L "$root" ] && [ -x "$root/AppRun" ] || die "the AppImage has no AppRun"
printf '%s\n' "$SHA256" > "$root/.stamp"
# -T: when another setup has finished meanwhile, the move fails instead of putting this install inside that one.
if ! mv -T "$root" "$dest" 2> "$dl/mv.log"; then
  if [ "$(cat "$dest/.stamp" 2> /dev/null)" = "$SHA256" ]; then echo "rpcs3: already installed"; exit 0; fi
  cat "$dl/mv.log" >&2
  die "cannot move the install to $dest"
fi
echo "rpcs3: installed $VERSION in $((SECONDS - t0)) s"
