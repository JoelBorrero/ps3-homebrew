#!/usr/bin/env bash
# Regenerates tests/assets/generated/assets.h from the test inputs with tools/assetc.py (needs python3 only).
# The inputs themselves come from tests/assets/make-inputs.py.
set -eu
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
repo=$(cd "$here/../.." && pwd -P)
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
conv() { PYTHONDONTWRITEBYTECODE=1 python3 -B "$repo/tools/assetc.py" "$@"; }
conv tex "$here/rgba.png" "$W/rgba.ptex"
conv tex "$here/palette.png" "$W/palette.ptex"
conv tex "$here/grey-alpha.png" "$W/grey-alpha.ptex"
conv tex "$here/filters.png" "$W/filters.ptex"
conv tex "$here/filters-rgb.png" "$W/filters-rgb.ptex"
conv mesh "$here/triangle.gltf" "$W/triangle.pmsh"
conv mesh "$here/quad.glb" "$W/quad.pmsh"
mkdir -p "$here/generated"
conv header "$here/generated/assets.h" \
  rgba_ptex="$W/rgba.ptex" palette_ptex="$W/palette.ptex" grey_alpha_ptex="$W/grey-alpha.ptex" \
  filters_ptex="$W/filters.ptex" filters_rgb_ptex="$W/filters-rgb.ptex" \
  triangle_pmsh="$W/triangle.pmsh" quad_pmsh="$W/quad.pmsh"
