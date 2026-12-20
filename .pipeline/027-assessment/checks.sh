#!/usr/bin/env bash
# Checks for ticket 027 (Assessment). Run inside the lanes container with ps3dev-opt at /opt and devkitPro's volume
# at /opt/devkitpro:  PRIVATE_WORDS=<word list> bash .pipeline/027-assessment/checks.sh
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
REPO=$PWD
T=.pipeline/027-assessment
BASE=$(awk '/^base_sha:/ {print $2; exit}' "$T/01-plan.md")
WORDS=${PRIVATE_WORDS:-}
L=$(mktemp -d /var/tmp/checks027.XXXXXX)
export TMPDIR="$L/tmp" PYTHONDONTWRITEBYTECODE=1
mkdir -p "$TMPDIR"
fail=0
bad() { echo "FAIL: $*"; fail=1; }

# 1. Files
for f in docs/assessment.md tests/switch-host/xlat_breakout_count/main.c tests/switch-host/xlat_breakout_count/generate.sh \
  tests/switch-host/xlat_breakout_count.expected; do test -s "$f" || bad "missing or empty: $f"; done
grep -q -- "--count" translator/recomp.py || bad "recomp.py has no --count option"

# 2. Without --count, generated C is unchanged from base_sha's recompiler. Both translate the same ELF: builds in
#    different folders differ in their GNU build-id note (backlog 024). base_sha's translator/ is unpacked whole so
#    any module recomp.py imports comes from base_sha too.
mkdir -p "$L/base"
git archive "$BASE" translator | tar -x -C "$L/base" || bad "cannot unpack base_sha's translator/"
for t in xlat_nxhello xlat_breakout; do
  mkdir -p "$L/new/$t"
  bash tests/switch-host/$t/generate.sh "$L/new/$t" > "$L/new-$t.log" 2>&1 || bad "$t generate.sh failed (log: $L/new-$t.log)"
  case $t in
    xlat_nxhello) c=nxhello.c elf=hello/hello.elf map=hello/build/hello.map ;;
    *) c=breakout.c elf=src/switch-breakout.elf map=src/build/switch-breakout.map ;;
  esac
  python3 "$L/base/translator/recomp.py" "$L/new/$t/$elf" "$L/old-$c" --nx-map "$L/new/$t/$map" > "$L/old-$t.log" 2>&1 \
    || bad "base_sha's recomp.py failed on $t (log: $L/old-$t.log)"
  if test -s "$L/old-$c" && test -s "$L/new/$t/$c"; then
    cmp -s "$L/old-$c" "$L/new/$t/$c" || bad "$t: $c differs from base_sha's without --count"
  else
    bad "$t: $c missing on one side (logs: $L/old-$t.log, $L/new-$t.log)"
  fi
done

# 3. Lanes
n=$( { find tests/host -mindepth 1 -maxdepth 1 -type f -name '*.c'; find tests/host -mindepth 1 -maxdepth 1 -type d; } | wc -l | tr -d ' ')
bash tools/host-lane.sh > "$L/host.log" 2>&1
tail -n 1 "$L/host.log" | grep -qx "host lane: $n passed, 0 failed" || bad "the host lane does not end 'host lane: $n passed, 0 failed' (log: $L/host.log)"
ns=$( { find tests/switch-host -mindepth 1 -maxdepth 1 -type f -name '*.c'; find tests/switch-host -mindepth 1 -maxdepth 1 -type d; } | wc -l | tr -d ' ')
HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh > "$L/swhost.log" 2>&1
tail -n 1 "$L/swhost.log" | grep -qx "host lane: $ns passed, 0 failed" || bad "the switch-host lane does not end 'host lane: $ns passed, 0 failed' (log: $L/swhost.log)"
grep -qE '^PASS .*xlat_breakout_count' "$L/swhost.log" || bad "the switch-host lane did not pass xlat_breakout_count"

# 4. apps/breakout builds with and without the profile, writing nothing in the repo
before=$(git status --porcelain --untracked-files=all --ignored apps ports third_party tests translator tools)
for p in 0 1; do
  mkdir -p "$L/app$p" && printf 'include %s/apps/breakout/Makefile\n' "$REPO" > "$L/app$p/Makefile"
  if test $p = 1; then pe="BREAKOUT_PROFILE=1"; else pe="-u BREAKOUT_PROFILE"; fi
  ( source tools/ps3dev-env.sh > /dev/null 2>&1; cd "$L/app$p" && env $pe make > "$L/app$p.log" 2>&1 ) || bad "apps/breakout build $p failed (log: $L/app$p.log)"
done
e0=$(ls "$L"/app0/*.elf 2> /dev/null | head -1); e1=$(ls "$L"/app1/*.elf 2> /dev/null | head -1)
if test -n "$e0" && test -n "$e1"; then
  grep -qa 'breakout: profile' "$e1" || bad "the profiling build has no 'breakout: profile' string"
  grep -qa 'breakout: profile' "$e0" && bad "the default build contains the profiling string"
else
  bad "apps/breakout builds left no ELF"
fi
test "$(git status --porcelain --untracked-files=all --ignored apps ports third_party tests translator tools)" = "$before" || bad "building apps/breakout wrote files in the repo"

# 5. The report
for h in 'Measurements' 'PS3 estimate' 'Completeness' 'SDL2' 'Verdict' 'Owner'; do
  grep -qiE "^#+ .*$h" docs/assessment.md || bad "docs/assessment.md has no section heading containing '$h'"
done
grep -qE '^\*\*Verdict:\*\* (go|go, conditional|no-go)$' docs/assessment.md || bad "docs/assessment.md has no '**Verdict:** go|go, conditional|no-go' line"

# 6. No personal data; nothing built in the repo
if test -n "$WORDS" && test -f "$WORDS"; then
  hits=$(grep -rliEf "$WORDS" --exclude-dir=.git . | tr '\n' ' ')
  test -z "$hits" || bad "personal data in: $hits"
else
  bad "PRIVATE_WORDS is unset or not a file"
fi
hits=$(grep -rlE '[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[a-z]{2,}' --exclude-dir=.git --exclude-dir=third_party . | tr '\n' ' ')
test -z "$hits" || bad "email address in: $hits"
test -z "$( { git ls-files; git ls-files --others --exclude-standard; } | grep -E '\.(elf|self|pkg|o|nro|nso|map)$|/gen/')" || bad "a build output is in the repo"

# 7. Scope
allowed='^(translator/recomp\.py|translator/runtime/[a-z_]+\.[ch]|tests/switch-host/xlat_breakout_count(/(main\.c|generate\.sh)|\.expected)|apps/breakout/(Makefile|source/[a-z0-9_]+\.[ch])|docs/(assessment|translator|breakout|plan)\.md|\.pipeline/(backlog\.md|summaries/027-assessment\.md))$'
changed=$( { git diff --name-only "$BASE" -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u)
out=$(printf '%s\n' "$changed" | grep -vE "$allowed" | tr '\n' ' ' | sed 's/ *$//')
test -z "$out" || bad "files outside scope: $out"

if test "$fail" = 0; then echo "ALL CHECKS PASSED"; rm -rf "$L"; else echo "CHECKS FAILED (logs in $L)"; exit 1; fi
