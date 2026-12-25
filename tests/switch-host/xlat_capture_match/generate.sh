#!/usr/bin/env bash
# Generates xlat_capture_match's C (ticket 053; run by tools/host-lane.sh): the same as xlat_capture's.
#   bash tests/switch-host/xlat_capture_match/generate.sh <out dir>
set -eu
exec bash "$(dirname "${BASH_SOURCE[0]}")/../xlat_capture/generate.sh" "$@"
