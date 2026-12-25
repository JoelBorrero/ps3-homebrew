#!/usr/bin/env bash
# Generates xlat_capture_replays's C (ticket 053; run by tools/host-lane.sh and by
# tests/switch-ps3-emulator/capture_replays/Makefile): ../xlat_capture/generate.sh with the replay program instead of the
# game. Needs what that script needs; writes only in <out dir>.
#   bash tests/switch-host/xlat_capture_replays/generate.sh <out dir>
set -eu
test "$#" = 1 || { echo "usage: bash generate.sh <out dir>" >&2; exit 2; }
exec bash "$(dirname "${BASH_SOURCE[0]}")/../xlat_capture/generate.sh" --replays "$1"
