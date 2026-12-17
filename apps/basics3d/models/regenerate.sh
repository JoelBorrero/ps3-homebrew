#!/usr/bin/env bash
# Converts the models of 3D Basics (cube.gltf, pyramid.gltf, written by make-models.py) with tools/assetc.py and
# writes apps/basics3d/source/models.h (cube_pmsh, pyramid_pmsh). Needs python3 only. The .pmsh files go to a
# temporary folder, never into the repo. Byte order: the .pmsh data in models.h is big-endian, the PS3's.
set -eu
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
repo=$(cd "$here/../../.." && pwd -P)
W=$(mktemp -d)
trap 'rm -rf "$W"' EXIT
conv() { PYTHONDONTWRITEBYTECODE=1 python3 -B "$repo/tools/assetc.py" "$@"; }
conv mesh "$here/cube.gltf" "$W/cube.pmsh"
conv mesh "$here/pyramid.gltf" "$W/pyramid.pmsh"
conv header "$repo/apps/basics3d/source/models.h" cube_pmsh="$W/cube.pmsh" pyramid_pmsh="$W/pyramid.pmsh"
