#!/usr/bin/env bash
# Checks for ticket 017 (Kart racer v0.1). Run inside the lanes container (ps3dev-opt at /opt):
#   PRIVATE_WORDS=<word list> bash .pipeline/017-kart-racer/checks.sh
# Prints one FAIL line per problem, then ALL CHECKS PASSED or CHECKS FAILED. The private word list is kept outside the
# repo; unset or missing is a failure. It prints file names only. The RPCS3 check on the Mac is recorded in the report.
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
T=.pipeline/017-kart-racer
BASE=$(awk '/^base_sha:/ {print $2; exit}' "$T/01-plan.md")
WORDS=${PRIVATE_WORDS:-}
L=$(mktemp -d /var/tmp/checks017.XXXXXX)
export TMPDIR="$L/tmp" PYTHONDONTWRITEBYTECODE=1
mkdir -p "$TMPDIR"
fail=0
bad() { echo "FAIL: $*"; fail=1; }

# 1. Files exist
for f in game/kart/src/track.c game/kart/src/kart.c game/kart/src/race.c game/kart/src/replay.c \
  apps/kart/Makefile tests/host/kart_replay_test.c tests/host/kart_laps_test.c tests/host/kart_trig_test.c \
  tests/big-endian/kart_replay.c tests/kart/replay1.h tests/kart/replay1_hash.h tests/kart/autopilot.c game/kart/src/trig_table.c \
  tests/ps3-emulator/kart_frames/Makefile tests/ps3-emulator/kart_frames.expected docs/kart.md \
  tools/kart-trig.py tools/kart-replay.py; do
  test -s "$f" || bad "missing or empty: $f"
done
grep -q 'APPID.*HBKR00017' apps/kart/Makefile || bad "apps/kart/Makefile does not use APPID HBKR00017"

# 2. No float, double or libm in the race logic (comments stripped)
if ls game/kart/src/*.c > /dev/null 2>&1; then
  hits=$(cat game/kart/src/*.c game/kart/include/kart/*.h 2> /dev/null | sed 's://.*$::' | perl -0pe 's:/\*.*?\*/::gs' \
    | grep -nwE 'float|double|sinf?|cosf?|sqrtf?|atan2f?|powf?|fabsf?|floorf?|math\.h' | head -5)
  test -z "$hits" || bad "float or libm in game/kart: $hits"
fi

# 3. The committed tables and replay are what the scripts make
python3 tools/kart-trig.py > "$L/trig.out" || bad "tools/kart-trig.py failed"
cmp -s "$L/trig.out" game/kart/src/trig_table.c || bad "game/kart/src/trig_table.c is not what tools/kart-trig.py prints"
mkdir -p "$L/rp"
python3 tools/kart-replay.py "$L/rp" > "$L/replay.log" 2>&1 || bad "tools/kart-replay.py failed (log: $L/replay.log)"
for f in replay1.h replay1_hash.h; do cmp -s "$L/rp/$f" "tests/kart/$f" || bad "tests/kart/$f is not what tools/kart-replay.py writes"; done

# 3b. No float at all, and no undefined behaviour in the replay and laps tests
for f in game/kart/src/*.c; do
  gcc -std=c11 -O2 -mgeneral-regs-only -Wall -Wextra -Werror -c "$f" -o "$L/nf.o" > "$L/nf.log" 2>&1 || bad "$f does not compile with -mgeneral-regs-only (log: $L/nf.log)"
done
for t in kart_replay_test kart_laps_test; do
  gcc -std=c11 -O1 -fsanitize=undefined -fno-sanitize-recover -I engine/include "tests/host/$t.c" -o "$L/$t" > "$L/$t.blog" 2>&1 \
    && "$L/$t" > "$L/$t.ubsan" 2>&1 || bad "$t fails under UBSan (logs: $L/$t.blog, $L/$t.ubsan)"
done

# 4. Lanes: host, big-endian and ps3-emulator, all tests
n=$( { find tests/host -mindepth 1 -maxdepth 1 -type f -name '*.c'; find tests/host -mindepth 1 -maxdepth 1 -type d; } | wc -l | tr -d ' ')
bash tools/host-lane.sh > "$L/host.log" 2>&1
tail -n 1 "$L/host.log" | grep -qx "host lane: $n passed, 0 failed" || bad "the host lane does not end 'host lane: $n passed, 0 failed' (log: $L/host.log)"
for t in kart_replay_test kart_laps_test kart_trig_test; do grep -qE "^PASS .*$t" "$L/host.log" || bad "host lane did not pass $t"; done
bash tools/big-endian-lane.sh > "$L/be.log" 2>&1 || bad "the big-endian lane failed (log: $L/be.log)"
grep -qE '^PASS .*kart_replay' "$L/be.log" || bad "the big-endian lane did not pass kart_replay"
bash tools/ps3-emulator-lane.sh > "$L/ps3.log" 2>&1 || bad "the ps3-emulator lane failed (log: $L/ps3.log)"
grep -qE '^PASS .*kart_frames$' "$L/ps3.log" || bad "the ps3-emulator lane did not pass kart_frames"

# 5. The same hash everywhere
h=$(sed -n 's/.*KART_REPLAY1_HASH 0x\([0-9a-f]\{16\}\)ULL.*/\1/p' tests/kart/replay1_hash.h)
test -n "$h" || bad "tests/kart/replay1_hash.h has no KART_REPLAY1_HASH 0x<16 hex digits>ULL"
grep -q "kart: hash $h" tests/ps3-emulator/kart_frames.expected || bad "kart_frames.expected does not hold the hash in replay1_hash.h"

# 6. The package builds (through a wrapper folder, as the lane builds)
mkdir -p "$L/pkg" && printf 'include %s/apps/kart/Makefile\n' "$PWD" > "$L/pkg/Makefile"
before=$(git status --porcelain --untracked-files=all --ignored apps/kart)
( source tools/ps3dev-env.sh > /dev/null 2>&1; cd "$L/pkg" && make pkg > "$L/pkg.log" 2>&1 ) || bad "make pkg failed (log: $L/pkg.log)"
ls "$L/pkg"/*.pkg > /dev/null 2>&1 || bad "make pkg made no package"
test "$(git status --porcelain --untracked-files=all --ignored apps/kart)" = "$before" || bad "building apps/kart wrote files in the repo"

# 7. Docs
for w in 'Cross' 'SELECT' 'replay'; do grep -q "$w" docs/kart.md || bad "docs/kart.md does not mention $w"; done

# 8. No personal data or email address; nothing built in the repo
if test -n "$WORDS" && test -f "$WORDS"; then
  hits=$(grep -rliEf "$WORDS" --exclude-dir=.git . | tr '\n' ' ')
  test -z "$hits" || bad "personal data in: $hits"
else
  bad "PRIVATE_WORDS is unset or not a file"
fi
hits=$(grep -rlE '[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[a-z]{2,}' --exclude-dir=.git . | tr '\n' ' ')
test -z "$hits" || bad "email address in: $hits"
test -z "$( { git ls-files; git ls-files --others --exclude-standard; } | grep -E '\.(elf|self|pkg|o)$')" || bad "a build output is in the repo"
test -z "$(find apps game tests -name build -type d 2> /dev/null)" || bad "build folders left in the repo"
test -z "$(find . -name __pycache__ -not -path './.git/*' 2> /dev/null)" || bad "__pycache__ left in the repo"

# 9. Only files in scope changed since base_sha (this ticket's folder excluded)
allowed='^(game/kart/(include/kart/[a-z0-9_]+\.h|src/[a-z0-9_]+\.c)|tools/kart-(trig|replay)\.py|apps/kart/(Makefile|source/[a-z0-9_]+\.[ch])|tests/host/kart_[a-z0-9_]+_test\.c|tests/big-endian/kart_replay(\.c|\.expected)|tests/kart/(replay1\.h|replay1_hash\.h|autopilot\.c)|tests/ps3-emulator/kart_frames(/Makefile|\.expected)|docs/kart\.md)$'
if test -n "$BASE" && git rev-parse -q --verify "$BASE^{commit}" > /dev/null; then
  changed=$( { git diff --name-only "$BASE" -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u)
  out=$(printf '%s\n' "$changed" | grep -vE "$allowed" | tr '\n' ' ' | sed 's/ *$//')
  test -z "$out" || bad "files outside scope: $out"
else
  bad "base_sha in $T/01-plan.md is not a commit"
fi

if test "$fail" = 0; then echo "ALL CHECKS PASSED"; rm -rf "$L"; else echo "CHECKS FAILED (logs in $L)"; exit 1; fi
