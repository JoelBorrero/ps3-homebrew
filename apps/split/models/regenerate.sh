#!/usr/bin/env bash
# Converts the models of 3D Basics (apps/basics3d/models/cube.gltf and pyramid.gltf) with tools/assetc.py and writes
# apps/split/source/models.h (cube_pmsh, pyramid_pmsh), the same bytes as apps/basics3d/source/models.h. Needs
# python3 only. The .pmsh files go to a temporary folder, never into the repo. Byte order: the .pmsh data in models.h
# is big-endian, the PS3's.
set -eu
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
repo=$(cd "$here/../../.." && pwd -P)
models=$repo/apps/basics3d/models
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
conv() { PYTHONDONTWRITEBYTECODE=1 python3 -B "$repo/tools/assetc.py" "$@"; }
conv mesh "$models/cube.gltf" "$W/cube.pmsh"
conv mesh "$models/pyramid.gltf" "$W/pyramid.pmsh"
conv header "$repo/apps/split/source/models.h" cube_pmsh="$W/cube.pmsh" pyramid_pmsh="$W/pyramid.pmsh"
