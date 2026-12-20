#!/usr/bin/env bash
# Generates xlat_entry's result (ticket 028; run by tools/host-lane.sh): gen.py writes a small ARM64 ELF that enters
# code through each kind of entry point and then jumps into the middle of a function through a pointer the analysis
# cannot see; recomp.py translates it; the host's gcc builds the C with the runtime and runs it. It must print one
# line per entry kind, then stop with exit 3 and 'recomp: no code at 0x<the missed address>' on stderr. What it saw
# goes into <out dir>/entry_result.h, which main.c prints (so the lane's test exits 0). Needs python3 and gcc only.
#   bash tests/host/xlat_entry/generate.sh <out dir>
set -eu
test "$#" = 1 || { echo "usage: bash generate.sh <out dir>" >&2; exit 2; }
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
repo=$(cd "$here/../../.." && pwd -P)
out=$(cd "$1" && pwd -P)
CC=${HOST_CC:-gcc}
missed=$(python3 "$here/gen.py" "$out/entry.elf")
python3 "$repo/translator/recomp.py" "$out/entry.elf" "$out/entry.c"
python3 "$repo/translator/recomp.py" --stats "$out/entry.elf" > "$out/stats.txt"
printf '#include "%s/translator/runtime/runtime.c"\n#include "entry.c"\n' "$repo" > "$out/run.c"
"$CC" -std=c11 -O2 -Wall -Wextra -Werror -I "$out" "$out/run.c" -lm -o "$out/entry"
rc=0
"$out/entry" < /dev/null > "$out/stdout.txt" 2> "$out/stderr.txt" || rc=$?
test "$rc" = 3 || { echo "generate: the program exited $rc, not 3" >&2; cat "$out/stdout.txt" "$out/stderr.txt" >&2; exit 1; }
want="recomp: no code at 0x$missed"
test "$(cat "$out/stderr.txt")" = "$want" || {
  echo "generate: stderr is not '$want':" >&2; cat "$out/stderr.txt" >&2; exit 1; }
python3 - "$out" "$rc" <<'PY'
import sys
out, rc = sys.argv[1], sys.argv[2]
lines = ['entered: ' + l for l in open(out + '/stdout.txt').read().splitlines()]
lines.append('missed entry: exit %s, %s' % (rc, open(out + '/stderr.txt').read().strip()))
lines += ['stats: ' + l for l in open(out + '/stats.txt').read().splitlines() if l.startswith(('entries:', 'functions'))]
with open(out + '/entry_result.h', 'w') as f:
    f.write('#define XLAT_ENTRY_RESULT \\\n')
    f.write(''.join('  "%s\\n" \\\n' % l.replace('\\', '\\\\').replace('"', '\\"') for l in lines))
    f.write('  ""\n')
PY
