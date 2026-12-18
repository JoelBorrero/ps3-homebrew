#!/usr/bin/env bash
# Checks for ticket 019 (Original drivers). Run inside the lanes container (ps3dev-opt at /opt):
#   PRIVATE_WORDS=<word list> bash .pipeline/019-original-drivers/checks.sh
# Prints one FAIL line per problem, then ALL CHECKS PASSED or CHECKS FAILED. The word list lives outside the repo.
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
REPO=$PWD
T=.pipeline/019-original-drivers
BASE=$(awk '/^base_sha:/ {print $2; exit}' "$T/01-plan.md")
WORDS=${PRIVATE_WORDS:-}
L=$(mktemp -d /var/tmp/checks019.XXXXXX)
export TMPDIR="$L/tmp" PYTHONDONTWRITEBYTECODE=1
mkdir -p "$TMPDIR"
fail=0
bad() { echo "FAIL: $*"; fail=1; }

# 1. Files exist
for f in tools/drivers.py tools/pack-preview.py tools/default-pack.py assets/packs/default/pack.txt \
  tests/host/kart_default_pack/main.c tests/host/kart_default_pack/generate.sh docs/images/drivers.png docs/drivers.md; do
  test -s "$f" || bad "missing or empty: $f"
done
for n in Bolt Dulce 'Vera Post' Basalt; do grep -q "=$n\$" assets/packs/default/pack.txt || bad "the default pack has no driver $n"; done
grep -qiE '=(Ember|Tide|Sunny|Moss|Gravel)$' assets/packs/default/pack.txt && bad "the default pack still holds a placeholder driver"

# 2. Generated files are what the scripts make
python3 -B tools/default-pack.py "$L/regen" > "$L/dp.log" 2>&1 || bad "tools/default-pack.py failed (log: $L/dp.log)"
for p in default example pack_test; do
  case $p in pack_test) dst=tests/kart/pack_test ;; *) dst=assets/packs/$p ;; esac
  diff -r "$L/regen/$p" "$dst" > "$L/dp-$p.diff" 2>&1 || bad "$dst is not what tools/default-pack.py makes ($L/dp-$p.diff)"
done
python3 -B tools/pack-preview.py assets/packs/default "$L/drivers.png" > "$L/pv.log" 2>&1 || bad "tools/pack-preview.py failed (log: $L/pv.log)"
cmp -s "$L/drivers.png" docs/images/drivers.png || bad "docs/images/drivers.png is not what tools/pack-preview.py makes"
python3 -B tools/make-pack.py --c-array tests/kart/pack_test "$L/pt.h" > "$L/mph.log" 2>&1 || bad "make-pack.py --c-array on the test pack failed (log: $L/mph.log)"
cmp -s "$L/pt.h" tests/kart/pack_test.h || bad "tests/kart/pack_test.h changed"
test -z "$(git ls-files 'tests/kart/default_pack*')" || bad "a generated default-pack header is committed"
python3 -B tools/make-pack.py tests/kart/pack_test "$L/pt.kpk" > /dev/null 2>&1 && cmp -s "$L/pt.kpk" tests/kart/pack_test.kpk || bad "tests/kart/pack_test.kpk changed"

# 3. Design checks
python3 -B tools/drivers.py --check > "$L/dc.log" 2>&1 || bad "tools/drivers.py --check failed (log: $L/dc.log)"

# 4. Lanes
n=$( { find tests/host -mindepth 1 -maxdepth 1 -type f -name '*.c'; find tests/host -mindepth 1 -maxdepth 1 -type d; } | wc -l | tr -d ' ')
bash tools/host-lane.sh > "$L/host.log" 2>&1
tail -n 1 "$L/host.log" | grep -qx "host lane: $n passed, 0 failed" || bad "the host lane does not end 'host lane: $n passed, 0 failed' (log: $L/host.log)"
grep -qE '^PASS .*kart_default_pack' "$L/host.log" || bad "the host lane did not pass kart_default_pack"
bash tools/big-endian-lane.sh > "$L/be.log" 2>&1 || bad "the big-endian lane failed (log: $L/be.log)"
bash tools/ps3-emulator-lane.sh > "$L/ps3.log" 2>&1 || bad "the ps3-emulator lane failed (log: $L/ps3.log)"
for t in kart_frames kart_packs_frames; do grep -qE "^PASS .*$t\$" "$L/ps3.log" || bad "the ps3-emulator lane did not pass $t"; done
git diff --quiet "$BASE" -- tests/kart/replay1.h tests/kart/replay1_hash.h tests/ps3-emulator/kart_frames.expected || bad "017's replay, hash or kart_frames.expected changed"
grep -q 'Bolt, Dulce, Vera Post, Basalt' tests/ps3-emulator/kart_packs_frames.expected || bad "kart_packs_frames.expected does not list the four drivers"

# 5. The game builds, writing nothing in the repo
mkdir -p "$L/app" && printf 'include %s/apps/kart/Makefile\n' "$REPO" > "$L/app/Makefile"
before=$(git status --porcelain --untracked-files=all --ignored apps assets tools)
( source tools/ps3dev-env.sh > /dev/null 2>&1; unset PYTHONDONTWRITEBYTECODE; cd "$L/app" && make pkg > "$L/app.log" 2>&1 ) || bad "make pkg failed (log: $L/app.log)"
ls "$L/app"/*.pkg > /dev/null 2>&1 || bad "make pkg made no package"
test "$(git status --porcelain --untracked-files=all --ignored apps assets tools)" = "$before" || bad "building apps/kart wrote files in the repo"

# 6. Docs
for w in Bolt Dulce 'Vera Post' Basalt drivers.png drivers.py; do grep -q "$w" docs/drivers.md || bad "docs/drivers.md does not mention $w"; done

# 7. No personal data or email address; nothing built in the repo
if test -n "$WORDS" && test -f "$WORDS"; then
  hits=$(grep -rliEf "$WORDS" --exclude-dir=.git . | tr '\n' ' ')
  test -z "$hits" || bad "personal data in: $hits"
else
  bad "PRIVATE_WORDS is unset or not a file"
fi
hits=$(grep -rlE '[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[a-z]{2,}' --exclude-dir=.git . | tr '\n' ' ')
test -z "$hits" || bad "email address in: $hits"
test -z "$( { git ls-files; git ls-files --others --exclude-standard; } | grep -E '\.(elf|self|pkg|o)$')" || bad "a build output is in the repo"
test -z "$(find apps game tests assets -name build -type d 2> /dev/null)" || bad "build folders left in the repo"
test -z "$(find . -name __pycache__ -not -path './.git/*' 2> /dev/null)" || bad "__pycache__ left in the repo"

# 8. Only files in scope changed since base_sha (this ticket's folder, close files and the plan doc excluded)
allowed='^(tools/(drivers|pack-preview|default-pack)\.py|engine/ps3/video\.c|assets/packs/default/.+|apps/kart/Makefile|tests/host/kart_default_pack/(main\.c|generate\.sh)|tests/ps3-emulator/kart_packs_frames\.expected|docs/(drivers|kart|packs|plan)\.md|docs/images/drivers\.png|\.pipeline/(backlog\.md|summaries/019-original-drivers\.md))$'
if test -n "$BASE" && git rev-parse -q --verify "$BASE^{commit}" > /dev/null; then
  changed=$( { git diff --name-only "$BASE" -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u)
  out=$(printf '%s\n' "$changed" | grep -vE "$allowed" | tr '\n' ' ' | sed 's/ *$//')
  test -z "$out" || bad "files outside scope: $out"
else
  bad "base_sha in $T/01-plan.md is not a commit"
fi

if test "$fail" = 0; then echo "ALL CHECKS PASSED"; rm -rf "$L"; else echo "CHECKS FAILED (logs in $L)"; exit 1; fi
