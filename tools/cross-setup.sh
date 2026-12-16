#!/usr/bin/env bash
# Installs the ARM64 and big-endian 64-bit PowerPC Linux cross compilers and QEMU user mode (Ubuntu 24.04, x86-64).
#   bash tools/cross-setup.sh
# Installs five Ubuntu packages with apt-get (no version pinning: see docs/cross-toolchains.md). Nothing is
# installed in the repo. A second run makes no network request and prints "cross: already installed".
# CROSS_SETUP_OS_RELEASE=<file> replaces /etc/os-release (a test hook for checks).
set -euo pipefail

PKGS="gcc-powerpc64-linux-gnu libc6-dev-ppc64-cross gcc-aarch64-linux-gnu libc6-dev-arm64-cross qemu-user"

die() { echo "cross-setup: $*" >&2; exit 1; }

# Host guard first, before any network use.
os=$(uname -s)
arch=$(uname -m)
if [ "$os" != Linux ] || [ "$arch" != x86_64 ]; then
  die "this recipe needs Linux x86-64; this host is $os $arch"
fi
osr=${CROSS_SETUP_OS_RELEASE:-/etc/os-release}
id=$(. "$osr" > /dev/null 2>&1 && echo "${ID:-}") || id=
ver=$(. "$osr" > /dev/null 2>&1 && echo "${VERSION_ID:-}") || ver=
if [ "$id" != ubuntu ] || [ "$ver" != 24.04 ]; then
  die "this recipe needs Ubuntu 24.04; this host is ${id:-unknown} ${ver:-unknown}"
fi

installed() { # <package> -> 0 when dpkg reports "install ok installed"
  [ "$(dpkg-query -W -f='${Status}' "$1" 2> /dev/null || true)" = "install ok installed" ]
}
all_installed=1
for p in $PKGS; do installed "$p" || all_installed=0; done
if [ "$all_installed" = 1 ]; then
  echo "cross: already installed"
  exit 0
fi

# apt-get as root directly; otherwise through sudo -n, which drops the proxy variables, so pass them on.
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
  die "this needs root: run it as root, or install sudo with passwordless access"
fi

t0=$SECONDS
echo "cross: apt-get update"
rc=0
out=$(run_apt update 2>&1) || rc=$?
if [ "$rc" != 0 ] || printf '%s\n' "$out" | grep -qE 'Failed to fetch|^E:'; then
  printf '%s\n' "$out" | tail -n 20 >&2
  die "apt-get update failed"
fi
echo "cross: apt-get install $PKGS"
rc=0
out=$(run_apt install -y --no-install-recommends $PKGS 2>&1) || rc=$?
if [ "$rc" != 0 ]; then
  printf '%s\n' "$out" | tail -n 20 >&2
  die "apt-get install failed"
fi
echo "cross: installed in $((SECONDS - t0)) s"
for p in $PKGS; do
  echo "cross: $p $(dpkg-query -W -f='${Version}' "$p" 2> /dev/null || echo unknown)"
done
