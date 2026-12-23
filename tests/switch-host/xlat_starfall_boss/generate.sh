#!/usr/bin/env bash
# Generates xlat_starfall_boss's C (ticket 040; run by tools/host-lane.sh): xlat_starfall/generate.sh with upstream's
# developer tools compiled in, which the released build never has. Needs what that script needs; writes only in <out dir>.
#   bash tests/switch-host/xlat_starfall_boss/generate.sh <out dir>
set -eu
test "$#" = 1 || { echo "usage: bash generate.sh <out dir>" >&2; exit 2; }
exec bash "$(dirname "${BASH_SOURCE[0]}")/../xlat_starfall/generate.sh" --dev-tools "$1"
