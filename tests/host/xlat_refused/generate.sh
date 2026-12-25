#!/usr/bin/env bash
# Writes what refused.py prints into <out dir>/refused_result.h, which main.c prints (ticket 051; run by tools/host-lane.sh).
# Needs python3 only.
#   bash tests/host/xlat_refused/generate.sh <out dir>
set -eu
test "$#" = 1 || { echo "usage: bash generate.sh <out dir>" >&2; exit 2; }
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
python3 -B "$here/refused.py" > "$1/refused.txt"
sed 's/.*/  "&\\n"/' "$1/refused.txt" > "$1/refused_result.h"
