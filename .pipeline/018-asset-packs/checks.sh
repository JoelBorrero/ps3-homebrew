#!/usr/bin/env bash
# Checks for ticket 018 (Asset packs). Run inside the lanes container (ps3dev-opt at /opt):
#   PRIVATE_WORDS=<word list> bash .pipeline/018-asset-packs/checks.sh
# Prints one FAIL line per problem, then ALL CHECKS PASSED or CHECKS FAILED. The private word list is kept outside the
# repo; unset or missing is a failure. It prints file names only. The RPCS3 check on the Mac is recorded in the report.
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
REPO=$PWD
T=.pipeline/018-asset-packs
BASE=$(awk '/^base_sha:/ {print $2; exit}' "$T/01-plan.md")
WORDS=${PRIVATE_WORDS:-}
L=$(mktemp -d /var/tmp/checks018.XXXXXX)
export TMPDIR="$L/tmp" PYTHONDONTWRITEBYTECODE=1
mkdir -p "$TMPDIR"
fail=0
bad() { echo "FAIL: $*"; fail=1; }

# 1. Files exist
for f in game/kart/include/kart/pack.h game/kart/src/pack.c tools/make-pack.py tools/default-pack.py \
  assets/packs/default/pack.txt assets/packs/example/pack.txt apps/kart/source/packs.c \
  apps/kart/shaders/kartlit.vcg apps/kart/shaders/kartlit.fcg tests/host/kart_pack_test.c tests/big-endian/kart_pack.c \
  tests/kart/pack_test.kpk tests/kart/pack_test.h tests/kart/pack_test/pack.txt \
  tests/ps3-emulator/kart_packs_frames/Makefile tests/ps3-emulator/kart_packs_frames.expected docs/packs.md; do
  test -s "$f" || bad "missing or empty: $f"
done

# 2. The generated files are what the scripts make
mkdir -p "$L/gen"
python3 tools/default-pack.py "$L/gen/regen" > "$L/dp.log" 2>&1 || bad "tools/default-pack.py failed (log: $L/dp.log)"
for p in default example pack_test; do
  case $p in pack_test) dst=tests/kart/pack_test ;; *) dst=assets/packs/$p ;; esac
  test -d "$L/gen/regen/$p" && { diff -r "$L/gen/regen/$p" "$dst" > "$L/dp-$p.diff" 2>&1 || bad "$dst is not what tools/default-pack.py makes ($L/dp-$p.diff)"; } \
    || bad "tools/default-pack.py made no $p folder"
done
python3 tools/make-pack.py tests/kart/pack_test "$L/pt.kpk" > "$L/mp.log" 2>&1 || bad "make-pack.py on tests/kart/pack_test failed (log: $L/mp.log)"
cmp -s "$L/pt.kpk" tests/kart/pack_test.kpk || bad "tests/kart/pack_test.kpk is not what make-pack.py builds"
python3 tools/make-pack.py --c-array tests/kart/pack_test "$L/pt.h" > "$L/mph.log" 2>&1 || bad "make-pack.py --c-array failed (log: $L/mph.log)"
cmp -s "$L/pt.h" tests/kart/pack_test.h || bad "tests/kart/pack_test.h is not what make-pack.py --c-array writes"
python3 tools/make-pack.py assets/packs/default "$L/d1.kpk" > /dev/null 2>&1 && python3 tools/make-pack.py assets/packs/default "$L/d2.kpk" > /dev/null 2>&1 \
  && cmp -s "$L/d1.kpk" "$L/d2.kpk" || bad "make-pack.py is not deterministic on the default pack"
( source tools/ps3dev-env.sh > /dev/null 2>&1; python3 tools/make-pack.py assets/packs/example "$L/ex.kpk" --pkg KPAK00001 "$L/ex.pkg" ) > "$L/pkg.log" 2>&1 \
  && test -s "$L/ex.pkg" || bad "make-pack.py --pkg made no package (log: $L/pkg.log)"
( source tools/ps3dev-env.sh > /dev/null 2>&1; pkg -l "$L/ex.pkg" ) > "$L/pkgl.log" 2>&1
for item in PARAM.SFO USRDIR/pack.kpk; do grep -q "$item" "$L/pkgl.log" || bad "the pack package does not hold $item (log: $L/pkgl.log)"; done
( source tools/ps3dev-env.sh > /dev/null 2>&1; mkdir -p "$L/x" && cd "$L/x" && pkg -x "$L/ex.pkg" > /dev/null 2>&1; f=$(find . -name PARAM.SFO | head -1); test -n "$f" && sfo -l "$f" ) > "$L/sfo.log" 2>&1
grep -q 'GD' "$L/sfo.log" || bad "the pack package's PARAM.SFO is not CATEGORY GD (log: $L/sfo.log)"
grep -q 'KPAK00001' "$L/sfo.log" || bad "the pack package's PARAM.SFO does not hold title id KPAK00001 (log: $L/sfo.log)"
( source tools/ps3dev-env.sh > /dev/null 2>&1; python3 tools/make-pack.py assets/packs/example "$L/ex2.kpk" --pkg HBKR00017 "$L/ex2.pkg" ) > /dev/null 2>&1 \
  && bad "make-pack.py --pkg accepted an APPID outside KPAK00001..KPAK99999"

# 3. The reader: no float, sanitizers
gcc -std=c11 -O2 -mgeneral-regs-only -Wall -Wextra -Werror -I engine/include -c game/kart/src/pack.c -o "$L/pack.o" > "$L/nf.log" 2>&1 || bad "pack.c does not compile with -mgeneral-regs-only (log: $L/nf.log)"
gcc -std=c11 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover -I engine/include tests/host/kart_pack_test.c -lm -o "$L/kpt" > "$L/kpt.blog" 2>&1 \
  && "$L/kpt" > "$L/kpt.log" 2>&1 || bad "kart_pack_test fails under ASan and UBSan (logs: $L/kpt.blog, $L/kpt.log)"

# 4. Lanes: host, big-endian, ps3-emulator, all tests
n=$( { find tests/host -mindepth 1 -maxdepth 1 -type f -name '*.c'; find tests/host -mindepth 1 -maxdepth 1 -type d; } | wc -l | tr -d ' ')
bash tools/host-lane.sh > "$L/host.log" 2>&1
tail -n 1 "$L/host.log" | grep -qx "host lane: $n passed, 0 failed" || bad "the host lane does not end 'host lane: $n passed, 0 failed' (log: $L/host.log)"
grep -qE '^PASS .*kart_pack_test' "$L/host.log" || bad "the host lane did not pass kart_pack_test"
bash tools/big-endian-lane.sh > "$L/be.log" 2>&1 || bad "the big-endian lane failed (log: $L/be.log)"
grep -qE '^PASS .*kart_pack' "$L/be.log" || bad "the big-endian lane did not pass kart_pack"
bash tools/ps3-emulator-lane.sh > "$L/ps3.log" 2>&1 || bad "the ps3-emulator lane failed (log: $L/ps3.log)"
for t in kart_frames kart_packs_frames; do grep -qE "^PASS .*$t\$" "$L/ps3.log" || bad "the ps3-emulator lane did not pass $t"; done
git diff --quiet "$BASE" -- tests/kart/replay1.h tests/kart/replay1_hash.h tests/ps3-emulator/kart_frames.expected || bad "017's replay, hash or kart_frames.expected changed"
grep -q 'kart: packs 2' tests/ps3-emulator/kart_packs_frames.expected || bad "kart_packs_frames.expected does not say 'kart: packs 2'"
for k in KPAK90002 KPAK90003 KPAK90004 KPAK90005; do grep -q "$k" tests/ps3-emulator/kart_packs_frames.expected || bad "kart_packs_frames.expected has no skip line for $k"; done

# 5. The game's package builds, and the build writes nothing in the repo
mkdir -p "$L/app" && printf 'include %s/apps/kart/Makefile\n' "$REPO" > "$L/app/Makefile"
before=$(git status --porcelain --untracked-files=all --ignored apps assets tools)
( source tools/ps3dev-env.sh > /dev/null 2>&1; unset PYTHONDONTWRITEBYTECODE; cd "$L/app" && make pkg > "$L/app.log" 2>&1 ) || bad "make pkg failed (log: $L/app.log)"
ls "$L/app"/*.pkg > /dev/null 2>&1 || bad "make pkg made no package"
test "$(git status --porcelain --untracked-files=all --ignored apps assets tools)" = "$before" || bad "building apps/kart wrote files in the repo"

# 6. Docs
for w in KPAK make-pack.py pack.txt cosmetic; do grep -q "$w" docs/packs.md || bad "docs/packs.md does not mention $w"; done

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

# 8. Only files in scope changed since base_sha (this ticket's folder and the plan doc excluded)
allowed='^(game/kart/(include/kart/pack\.h|src/pack\.c)|tools/(make-pack|default-pack|assetc)\.py|assets/packs/(default|example)/.+|apps/kart/(Makefile|source/[a-z0-9_]+\.[ch]|shaders/[a-z0-9_]+\.[vf]cg)|tests/host/kart_pack_test\.c|tests/big-endian/kart_pack\.c|tests/kart/pack_test(\.kpk|\.h|/.+)|tests/ps3-emulator/kart_packs_frames(/Makefile|\.expected)|docs/(packs|kart|asset-converter|plan)\.md)$'
if test -n "$BASE" && git rev-parse -q --verify "$BASE^{commit}" > /dev/null; then
  changed=$( { git diff --name-only "$BASE" -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u)
  out=$(printf '%s\n' "$changed" | grep -vE "$allowed" | tr '\n' ' ' | sed 's/ *$//')
  test -z "$out" || bad "files outside scope: $out"
else
  bad "base_sha in $T/01-plan.md is not a commit"
fi

if test "$fail" = 0; then echo "ALL CHECKS PASSED"; rm -rf "$L"; else echo "CHECKS FAILED (logs in $L)"; exit 1; fi
