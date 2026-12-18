#!/usr/bin/env bash
# Generates kart_default_pack's header (ticket 019; run by tools/host-lane.sh): builds the built-in default pack,
# assets/packs/default, with tools/make-pack.py --c-array into <out dir>/default_pack.h (default_kpk[] and
# default_kpk_size), which main.c includes. Nothing is written in the repo (python3 -B: no __pycache__).
#   bash tests/host/kart_default_pack/generate.sh <out dir>
set -eu
test "$#" = 1 || { echo "usage: bash generate.sh <out dir>" >&2; exit 2; }
repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd -P)
python3 -B "$repo/tools/make-pack.py" --c-array "$repo/assets/packs/default" "$1/default_pack.h"
