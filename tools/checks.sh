#!/usr/bin/env bash
# The checks of one ticket: its lanes, the common checks and its own. Run in the lanes container, where
# tools/lanes-container.sh starts it:
#   PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh <NNN-slug>'
# The ticket's settings are in .pipeline/<NNN-slug>/checks.sh (see .pipeline/templates/checks.sh), its lanes and
# base_sha in 01-plan.md. The last line is ALL CHECKS PASSED (exit 0) or CHECKS FAILED (exit 1, or 2 when the checks
# could not start or go on). Environment: PRIVATE_WORDS (a file, one extended regular expression a line), CHECKS_LOGS
# (a folder outside the repo; default a new one in /var/tmp), JOBS (how many jobs at once, never above 6; default the
# container's processors), CHECKS_MEMORY (a folder on a memory disk, for ps3-emulator/saves_disk).
set -u

# Names of this script that the caller may also use, for a folder of its own: forget its values before the trap is set,
# and with them that they are exported. "made" and
# "made_memory" are only ever folders that mktemp made for this run.
unset -v made made_memory WORK L finished
made= made_memory= WORK= L= finished=
end() {
  local rc=$?
  trap - EXIT
  test -z "$made" || rm -rf "$made"
  test -z "$made_memory" || rm -rf "$made_memory"
  if test -n "$finished"; then exit "$rc"; fi
  echo "CHECKS FAILED${L:+ (logs in $L)}"
  if test "$rc" = 0; then rc=1; fi
  exit "$rc"
}
trap end EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

die() { echo "checks: $*" >&2; exit 2; }
has() { local x=$1 y; shift; for y in "$@"; do test "$x" != "$y" || return 0; done; return 1; } # <word> <list ...>
number() { case $1 in '' | *[!0-9]* | 0*) return 1 ;; esac; test "${#1}" -le 6; }

# --- Before anything: what the checks need. Without a working git most of them would pass on its empty output.
repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd -P) && cd "$repo" || die "cannot find the repo"
test "$#" = 1 || die "usage: bash tools/checks.sh <NNN-slug>"
SLUG=$1
case $SLUG in '' | .* | */*) die "not a ticket's folder name: '$SLUG'" ;; esac
T=.pipeline/$SLUG
test -f "$T/01-plan.md" || die "no plan at $T/01-plan.md"
test -f "$T/checks.sh" || die "no $T/checks.sh; copy .pipeline/templates/checks.sh"

export GIT_OPTIONAL_LOCKS=0 PYTHONDONTWRITEBYTECODE=1
# A setting left in the shell must not change what a lane does.
unset HOST_CC HOST_TESTS_DIR HOST_TIMEOUT BE_CC BE_QEMU BE_CFLAGS BE_LDLIBS BE_TESTS_DIR BE_TIMEOUT PS3_TESTS_DIR PS3_TIMEOUT RPCS3 RPCS3_KEEP LANES_REPO

if test -n "${CHECKS_LOGS:-}"; then
  logs=$(cd "$CHECKS_LOGS" 2> /dev/null && pwd -P) || die "no log folder at $CHECKS_LOGS"
else
  logs=$(mktemp -d /var/tmp/checks.XXXXXX) || die "cannot make a log folder in /var/tmp"
fi
case $logs/ in "$repo"/*) die "the log folder $logs is inside the repo" ;; esac
# A new folder, so that no result of an older run can be read as one of this run.
mkdir "$logs/checks" 2> /dev/null || die "cannot write to the log folder $logs, or it holds an older run"
L=$logs/checks
echo test > "$L/failures" && test -s "$L/failures" && : > "$L/failures" || die "cannot write to the log folder $L"
made=$(mktemp -d /var/tmp/checks-work.XXXXXX) || die "cannot make a temporary folder in /var/tmp"
WORK=$made
export TMPDIR=$WORK/tmp
mkdir "$TMPDIR" "$WORK/jobs" || die "cannot write to $WORK"

g() { local out=$1; shift; git "$@" > "$out" 2> "$L/git.err" || die "git $1 failed: $(head -n 3 "$L/git.err")"; } # <output file> <git arguments>
g "$WORK/top" rev-parse --show-toplevel
test "$(cd "$(< "$WORK/top")" 2> /dev/null && pwd -P)" = "$repo" || die "git does not work here: it names another folder than $repo"
g "$WORK/head" rev-parse --verify HEAD
plan() { # <key>: sets "value" to what the plan's front matter says
  local line in= k=$1
  value=
  while IFS= read -r line || test -n "$line"; do
    line=${line%$'\r'}
    if test "$line" = ---; then test -z "$in" || return 0; in=1
    elif test -n "$in" && [[ $line == "$k:"* ]]; then value=${line#"$k:"}; value=${value#"${value%%[![:space:]]*}"}; value=${value%"${value##*[![:space:]]}"}; return 0; fi
  done < "$T/01-plan.md"
}
plan base_sha
BASE=$value
case $BASE in *[!0-9a-f]* | '') die "base_sha in $T/01-plan.md is not a commit: '$BASE'" ;; esac
git cat-file -e "$BASE^{commit}" 2> /dev/null || die "git does not know base_sha $BASE"
git merge-base --is-ancestor "$BASE" HEAD || die "base_sha $BASE is not an ancestor of HEAD"
# A commit of the ticket as the base would hide what the ticket changed.
git rev-parse --verify --quiet 'refs/remotes/origin/main^{commit}' > /dev/null || die "git has no origin/main to compare base_sha with"
git merge-base --is-ancestor "$BASE" refs/remotes/origin/main || die "base_sha $BASE is not a commit of origin/main"

WORDS=${PRIVATE_WORDS:-}
test -n "$WORDS" && test -f "$WORDS" && grep -q '[^[:space:]]' "$WORDS" || die "PRIVATE_WORDS names no word list with a line in it"
! grep -q $'\r' "$WORDS" || die "the word list has Windows line ends, so its words would match nothing"

# The ticket's file is only ever read in shells of its own, so nothing in it can change what this script knows.
SETTINGS=(SCOPE REMOVED_TESTS NO_EXPECTED CHANGED_EXPECTED PACKAGES PS3_TESTS)
SCOPE=() REMOVED_TESTS=() NO_EXPECTED=() CHANGED_EXPECTED=() PACKAGES=() PS3_TESTS=()
bash -c '
  file=$1; shift
  for s in "$@"; do declare -a "$s=()"; done
  s= before= after= rc=
  unset -f ticket_before ticket_after
  before=" $(compgen -v | tr "\n" " ") "
  source "$file" >&2 3>&- || exit 1
  for after in $(compgen -v); do
    case "$before BASH_REMATCH " in *" $after "*) ;; *) echo "unknown setting: $after" >&2; exit 1 ;; esac
  done
  for s in ticket_before ticket_after; do declare -F "$s" > /dev/null || { echo "no function $s" >&2; exit 1; }; done
  for s in "$@"; do
    declare -n list=$s
    for after in ${list[@]+"${list[@]}"}; do printf "%s\0%s\0" "$s" "$after" >&3; done
  done
  printf "loaded\0\0" >&3
' _ "$T/checks.sh" "${SETTINGS[@]}" 3> "$WORK/settings" 2> "$L/settings.err" || die "$T/checks.sh does not load: $(tail -n 3 "$L/settings.err")"
loaded=
while IFS= read -r -d '' name && IFS= read -r -d '' value; do
  if test "$name" = loaded; then loaded=1; else declare -n list=$name; list+=("$value"); unset -n list; fi
done < "$WORK/settings"
test -n "$loaded" || die "$T/checks.sh does not load: it ends the shell"
test "${#SCOPE[@]}" -gt 0 || die "$T/checks.sh sets no SCOPE"
names=()
for p in ${PACKAGES[@]+"${PACKAGES[@]}"}; do
  [[ $p =~ ^([a-z0-9_]+):([A-Z0-9]{9}):(.+)$ ]] || die "a package is <program>:<APPID>:<title>, not '$p'"
  ! has "${BASH_REMATCH[1]}" ${names[@]+"${names[@]}"} || die "the package ${BASH_REMATCH[1]} is named twice"
  names+=("${BASH_REMATCH[1]}")
done

ALL_LANES=(ps3-emulator switch-ps3-emulator switch-host big-endian host)
LANES=()
plan lanes
IFS=, read -r -a words <<< "$value"
test "${#words[@]}" -gt 0 || die "no lanes: line in $T/01-plan.md"
for w in "${words[@]}"; do
  w=${w//[[:space:]]/}
  if test "$w" = real-ps3; then echo "real-ps3: for the owner, not run here"; continue; fi
  if test "$w" = none; then continue; fi
  has "$w" "${ALL_LANES[@]}" || die "unknown lane in $T/01-plan.md: '$w'"
  ! has "$w" ${LANES[@]+"${LANES[@]}"} || die "the lane $w is named twice in $T/01-plan.md"
  LANES+=("$w")
done
if test "${#PS3_TESTS[@]}" -gt 0 && ! has ps3-emulator ${LANES[@]+"${LANES[@]}"}; then die "PS3_TESTS is set, but the plan has no ps3-emulator lane"; fi

if test -z "${JOBS:-}"; then
  JOBS=$(nproc)
  if test -r /sys/fs/cgroup/cpu.max && read -r quota period < /sys/fs/cgroup/cpu.max && test "$quota" != max; then
    JOBS=$((quota / period))
    test "$JOBS" -ge 1 || JOBS=1
  fi
fi
number "$JOBS" || die "JOBS must be a whole number of 1 or more, not '$JOBS'"
test "$JOBS" -le 6 || JOBS=6
# These are for this run only, not for a checks.sh that one of its jobs starts.
MEMORY=${CHECKS_MEMORY:-}
export -n JOBS CHECKS_LOGS PRIVATE_WORDS CHECKS_MEMORY
echo "checks of $SLUG: HEAD $(< "$WORK/head"), base $BASE, $JOBS jobs at once"

# --- Failures: a file that only grows, and a count in this shell, which nothing of the ticket can reach.
failures=0
bad() { failures=$((failures + 1)); echo "FAIL: $*"; printf '%s\n' "$*" >> "$L/failures" || die "cannot write to $L/failures"; }

# The files and links git names, tracked and new, that are on the disk; and a picture of them, to see what a test writes.
named_files() { # <output file>, names end in NUL
  local f
  g "$WORK/ls" ls-files -z --cached --others --exclude-standard
  sort -zu "$WORK/ls" | while IFS= read -r -d '' f; do if test -f "$f" || test -L "$f"; then printf '%s\0' "$f"; fi; done > "$1"
  test -s "$1" || die "git names no files"
}
picture() { # <output file>. The ticket's folder is left out: a report may be written meanwhile.
  local f
  g "$1" status --porcelain --untracked-files=all --ignored -- . ':(exclude).pipeline'
  named_files "$WORK/picture"
  : > "$WORK/picture.files"
  while IFS= read -r -d '' f; do
    case $f in .pipeline/*) continue ;; esac
    if test -L "$f"; then echo "link $f to $(readlink -- "$f")" >> "$1"; else printf '%s\0' "$f" >&4; fi
  done < "$WORK/picture" 4> "$WORK/picture.files"
  xargs -0 sha256sum -- /dev/null < "$WORK/picture.files" >> "$1" || die "cannot read the repo's files"
}
picture "$L/files.before"

# --- The list of tests, from the disk and from the base
# With the shell's own means where it can: a process costs much under emulation, and tests/tools runs this script often.
in_folder() { # <folder>: sets "entries" to all that lies in it, sorted
  local LC_ALL=C
  shopt -s nullglob dotglob
  entries=("$1"/*)
  shopt -u nullglob dotglob
}
on_disk() { # <lane>: sets "tests" as the lane lists them, and "entries"
  local e
  tests=()
  in_folder "tests/$1"
  for e in ${entries[@]+"${entries[@]}"}; do
    test ! -L "$e" || continue
    if test -d "$e"; then tests+=("$e"); elif [[ $1 != *ps3-emulator && $e == *.c && -f $e ]]; then tests+=("$e"); fi
  done
}
in_base() { # <lane>: sets "old" to the base's tests, from "base_files"
  local f t
  old=()
  for f in ${base_files[@]+"${base_files[@]}"}; do
    [[ $f == "tests/$1/"* ]] || continue
    t=${f#"tests/$1/"}
    if [[ $t == */* ]]; then t=${t%%/*}; elif [[ $1 == *ps3-emulator || $t != *.c ]]; then continue; fi
    has "tests/$1/$t" ${old[@]+"${old[@]}"} || old+=("tests/$1/$t")
  done
}
touched() { # <test> <its expected file>: did the ticket add or change it?
  local f
  for f in ${touched_files[@]+"${touched_files[@]}"}; do if [[ $f == "$1" || $f == "$2" || $f == "$1/"* ]]; then return 0; fi; done
  return 1
}
skipped() { [[ $1 == ps3-emulator ]] && test "${#PS3_TESTS[@]}" -gt 0 && ! has "${2##*/}" "${PS3_TESTS[@]}"; } # <lane> <test>: by PS3_TESTS
in_queue() { has "$1/${2##*/}" ${queue[@]+"${queue[@]}"}; } # <lane> <test>
expected_of() { if test -d "$1"; then e=$1.expected; else e=${1%.c}.expected; fi; } # <test>: sets "e" to the name the lanes look for
# With -z, as in every list of names here: without it git puts a name with a quote, a backslash or a tab in quotes.
g "$WORK/base" ls-tree -rz --name-only "$BASE" -- tests
g "$WORK/touched.diff" diff --no-ext-diff --no-renames --name-only -z "$BASE" -- tests
g "$WORK/touched.new" ls-files -z --others --exclude-standard -- tests
mapfile -d '' -t base_files < "$WORK/base" && mapfile -d '' -t touched_files < <(cat "$WORK/touched.diff" "$WORK/touched.new") || die "cannot read the lists of git"
gone() { # <test of the base>
  has "$1" ${REMOVED_TESTS[@]+"${REMOVED_TESTS[@]}"} || bad "a test of the base is gone, and is not in REMOVED_TESTS: $1"
}
declare -A lane_tests base_count new_count bare_count left_out
queue=()
for lane in "${ALL_LANES[@]}"; do
  on_disk "$lane"
  in_base "$lane"
  lane_tests[$lane]=${#tests[@]} base_count[$lane]=0 new_count[$lane]=0 bare_count[$lane]=0 left_out[$lane]=
  if has "$lane" ${LANES[@]+"${LANES[@]}"}; then
    test "${#tests[@]}" -gt 0 || bad "no tests in tests/$lane"
    for t in ${tests[@]+"${tests[@]}"}; do
      if skipped "$lane" "$t"; then
        left_out[$lane]+=" ${t##*/}"
      else
        queue+=("$lane/${t##*/}")
      fi
    done
  fi
  for t in ${old[@]+"${old[@]}"}; do
    if has "$t" ${tests[@]+"${tests[@]}"}; then base_count[$lane]=$((base_count[$lane] + 1)); else gone "$t"; fi
  done
  names=()
  for t in ${tests[@]+"${tests[@]}"}; do
    expected_of "$t"
    is_new=
    names+=("$t" "$e")
    has "$t" ${old[@]+"${old[@]}"} || { is_new=1; new_count[$lane]=$((new_count[$lane] + 1)); }
    # What the ticket adds or changes must run, whatever its lanes: line and PS3_TESTS say.
    if ! in_queue "$lane" "$t" && touched "$t" "$e"; then
      bad "a new or changed test does not run, by the plan's lanes: line or PS3_TESTS: $t"
    fi
    test ! -f "$e" || continue
    bare_count[$lane]=$((bare_count[$lane] + 1))
    if test -n "$is_new" || has "$e" ${base_files[@]+"${base_files[@]}"}; then
      has "$t" ${NO_EXPECTED[@]+"${NO_EXPECTED[@]}"} || bad "a test without an expected file, not in NO_EXPECTED: $t"
    fi
  done
  # Nothing else may lie there: it would look like a test, and no lane would run it. No test needs another file today.
  # The names are compared as text: on the Mac's disk X.c also answers to x.c.
  for e in ${entries[@]+"${entries[@]}"}; do
    ! has "$e" ${names[@]+"${names[@]}"} || continue
    case $e in
      */.DS_Store) ;;
      *.expected) bad "an expected file without a test: $e" ;;
      *) bad "neither a test nor its expected file: $e" ;;
    esac
  done
done
for t in ${PS3_TESTS[@]+"${PS3_TESTS[@]}"}; do test -d "tests/ps3-emulator/$t" || bad "PS3_TESTS names no test: $t"; done
# The tests of the tools, which tests/tools/run.sh finds by name.
for t in ${base_files[@]+"${base_files[@]}"}; do
  if [[ $t =~ ^tests/tools/[^/]+_test\.sh$ && ! -f $t ]]; then gone "$t"; fi
done

# --- The ticket's two functions
ticket() { # <function>
  local rc= line
  : > "$L/$1.bad"
  BASE=$BASE T=$T LOGS=$L PACKAGE_DIR=$WORK/packages bash -c '
    set -u
    source "$1/checks.sh" > /dev/null
    bad() { printf "%s\n" "$*" >> "$LOGS/$bad_name.bad"; }
    bad_name=$2 result=$3
    "$2"
    echo "$?" > "$result"
  ' _ "$T" "$1" "$WORK/$1.rc" > "$L/$1.log" 2>&1
  test ! -s "$L/$1.log" || cat "$L/$1.log"
  while IFS= read -r line; do bad "$1: $line"; done < "$L/$1.bad"
  if test -s "$WORK/$1.rc"; then rc=$(< "$WORK/$1.rc"); fi
  if test -z "$rc"; then bad "$1 did not come to its end: it called exit, or a variable is not set"
  elif test "$rc" != 0; then bad "$1 returned $rc"; fi
}
# saves_disk saves files hundreds of times and mostly waits until the disk has them, which side by side with other jobs
# comes near its time limit. On a memory disk it waits for nothing.
if has ps3-emulator/saves_disk ${queue[@]+"${queue[@]}"}; then
  test -n "$MEMORY" && test "$(stat -f -c %T "$MEMORY" 2> /dev/null)" = tmpfs \
    || die "CHECKS_MEMORY names no folder on a memory disk, which ps3-emulator/saves_disk needs; tools/lanes-container.sh mounts one"
  made_memory=$(mktemp -d "$MEMORY/checks.XXXXXX") || die "cannot make a folder on the memory disk $MEMORY"
fi
mkdir "$WORK/packages" || die "cannot write to $WORK"
ticket ticket_before

# --- The queue: one job per test, package and script
command_of() { # <job>: prints the command that runs it alone, from the repo's root. It names no folder of this run.
  local q p name id title
  printf -v q %q "tests/$1"
  case $1 in
    host/* | switch-host/*) echo "HOST_TIMEOUT=60 bash tools/host-lane.sh $q" ;;
    big-endian/*) echo "bash tools/big-endian-lane.sh $q" ;;
    *ps3-emulator/*) echo "PS3_TIMEOUT=300 bash tools/ps3-emulator-lane.sh $q" ;;
    package/*) # what tools/package.sh builds the owner's packages with
      for p in "${PACKAGES[@]}"; do
        IFS=: read -r name id title <<< "$p"
        test "package/$name" = "$1" || continue
        printf '( d=${PACKAGE_DIR:-$(mktemp -d)}/%s && mkdir "$d.results" && bash tools/package.sh --build --keep "$d" "$d.results" 01.00 %s %s %q )\n' "$name" "$id" "$name" "$title"
      done ;;
    regenerate) echo "bash tests/translator/regenerate.sh && git diff --stat -- tests   # writes in the repo" ;;
    tests-tools/*) printf 'TEST_JOBS=1 bash tests/tools/run.sh %q\n' "${1#*/}" ;;
  esac
}
tools_tests() { # sets "tests" to a job for each file on the disk that looks like a test of the tools
  shopt -s nullglob
  tests=(tests/tools/*_test.sh)
  shopt -u nullglob
  tests=(${tests[@]+"${tests[@]/#tests\/tools\//tests-tools/}"})
}
regenerate() { # <work folder>: in a copy of the repo's files, compared with the committed ones
  local d=$TMPDIR/copy
  mkdir "$d" && tar --null -T "$1/regenerate" -cf - | tar -xf - -C "$d" || return 1
  (cd "$d" && bash tests/translator/regenerate.sh) || { echo "regenerate.sh failed"; return 1; }
  diff -rq --no-dereference -x .DS_Store tests "$d/tests" || { echo "the committed test files differ from regenerate.sh's output"; return 1; }
}
job() { # <job> <log folder> <work folder> <repo> <folder on the memory disk>: writes its log, exit code and seconds
  local n=${1//\//.} logs=$2 work=$3 repo=$4 t=$SECONDS rc=0
  export TMPDIR=$work/jobs/$n PACKAGE_DIR=$work/packages
  if test "$1" = ps3-emulator/saves_disk; then TMPDIR=$5; fi
  if test "$1" = regenerate; then regenerate "$work"
  elif test ! -s "$work/commands/$n"; then echo "the job has no command"; false
  else ( eval "$(< "$work/commands/$n")" ); fi > "$logs/$n.log" 2>&1 < /dev/null || rc=$?
  # Its temporary files, if it left any.
  if compgen -G "$TMPDIR/*" > /dev/null || compgen -G "$TMPDIR/.[!.]*" > /dev/null; then rm -rf "$TMPDIR"; fi
  echo "$((SECONDS - t)) $1" > "$logs/$n.seconds"
  echo "$rc" > "$logs/$n.rc"
  echo "$1: exit $rc after $((SECONDS - t)) s"
}
# The folders are arguments, not exported: a job may start a checks.sh of its own, which must not get them.
export -f regenerate job
named_files "$WORK/regenerate"
others=() packages=() late=()
for q in ${queue[@]+"${queue[@]}"}; do case $q in big-endian/* | host/*) late+=("$q") ;; *) others+=("$q") ;; esac; done
for p in ${PACKAGES[@]+"${PACKAGES[@]}"}; do packages+=("package/${p%%:*}"); done
# The long jobs first. Each file of the tools' own tests is one long job, so that the end does not wait for all of them in a row. It
# runs one case at a time (TEST_JOBS=1): more would take processors from the emulator jobs beside it, which then meet their time limit.
tools_tests
test "${#tests[@]}" -gt 0 || bad "no tests in tests/tools"
queue=(${tests[@]+"${tests[@]}"} ${others[@]+"${others[@]}"} regenerate ${packages[@]+"${packages[@]}"} ${late[@]+"${late[@]}"})
folders=("${queue[@]//\//.}")
mkdir "$WORK/commands" "${folders[@]/#/$WORK/jobs/}" || die "cannot write to $WORK"
for q in "${queue[@]}"; do command_of "$q" > "$WORK/commands/${q//\//.}" || die "cannot write to $WORK"; done
# The inner parentheses: a job whose shell is killed must not stop xargs, and neither must an exit code of 255.
printf '%s\0' "${queue[@]}" | xargs -0 -I{} -P "$JOBS" bash -c '( job "$@" ); exit 0' _ {} "$L" "$WORK" "$repo" "$made_memory" || bad "the queue stopped before its end"

# --- What a job's files say
judge() { # <job>: sets "why", empty when the job passed, and "rc", "log", "last", "lane" and "label"
  local n=${1//\//.} t=${1#*/}
  lane=${1%%/*} why= rc= log=() last=
  case $lane in switch-host) label=host ;; switch-ps3-emulator) label=ps3-emulator ;; *) label=$lane ;; esac
  if test -s "$L/$n.rc"; then rc=$(< "$L/$n.rc"); fi
  if test -z "$rc"; then why="no exit code: it was killed or never ran"; return; fi
  mapfile -t log < "$L/$n.log"
  if test "${#log[@]}" -gt 0; then last=${log[-1]}; fi
  if test "$rc" != 0; then why="exit $rc"
  elif test "$lane" = tests-tools; then
    if ! has "=== $t" ${log[@]+"${log[@]}"}; then why="run.sh did not run it"
    elif test "$last" != 'tools tests: 1 passed, 0 failed'; then why="run.sh does not end 'tools tests: 1 passed, 0 failed'"
    elif ! [[ ${log[-2]} =~ ^.+\ test:\ [1-9][0-9]*\ passed,\ 0\ failed$ ]]; then why="it does not end '<name> test: <n> passed, 0 failed'"; fi
  elif has "$lane" "${ALL_LANES[@]}"; then
    if ! has "PASS tests/$1" ${log[@]+"${log[@]}"}; then why="exit 0, but no PASS line"
    elif test "$last" != "$label lane: 1 passed, 0 failed"; then why="the lane does not end '1 passed, 0 failed'"; fi
  fi
}
# Did the job that "judge" has just looked at fail only because a limit ran out that a busy machine can use up? The lane says so
# in its first two lines, where no program writes. Not for the programs of the host and big-endian lanes, nor for ps3-emulator,
# where the tests with threads are: a program there that does not end may have lost a race.
ran_out() { # <job>: sets "limit" to what the lane says
  local how
  case $lane in
    host | switch-host) how='(generate)' limit='^time limit: (generate\.sh [0-9]+ s)$' ;;
    switch-ps3-emulator) how='(timeout)' limit='^time limit: (RPCS3 [0-9]+ s, [0-9]+ of [0-9]+ lines)$' ;;
    *) return 1 ;;
  esac
  test "$rc" = 1 && test "${log[0]:-}" = "FAIL tests/$1 $how" && test "$last" = "$label lane: 0 passed, 1 failed" && [[ ${log[1]} =~ $limit ]] || return 1
  limit=${BASH_REMATCH[1]}
}

# --- The second tries: alone, one after the other, with the same command and the same limit. Only for jobs whose limit ran out, and
# only while nothing else has failed. At most 8: so many limits at once say more about the ticket or the machine than about one job.
slow_jobs=() limits=() tries=() lost=
test "$failures" = 0 || lost="something else has failed"
for q in "${queue[@]}"; do
  judge "$q"
  if test -z "$why"; then continue; fi
  if ran_out "$q"; then slow_jobs+=("$q"); limits+=("$limit"); else lost="something else has failed"; fi
done
if test "${#slow_jobs[@]}" -gt 8; then lost="more than 8 jobs ran out of time"; fi
for i in ${slow_jobs[@]+"${!slow_jobs[@]}"}; do
  q=${slow_jobs[i]} n=${slow_jobs[i]//\//.}
  if test -n "$lost"; then tries+=("not tried again: $q (ran out: ${limits[i]}): $lost"); continue; fi
  echo "second try, alone: $q (ran out: ${limits[i]})"
  mkdir -p "$L/first" && mv "$L/$n.log" "$L/$n.rc" "$L/$n.seconds" "$L/first/" && rm -rf "$WORK/jobs/$n" && mkdir "$WORK/jobs/$n" || die "cannot keep the first try of $q"
  bash -c '( job "$@" ); exit 0' _ "$q" "$L" "$WORK" "$repo" "$made_memory" < /dev/null
  judge "$q"
  took="$(cut -d ' ' -f 1 "$L/$n.seconds" 2> /dev/null) s in all"
  for line in ${log[@]+"${log[@]}"}; do if [[ $line =~ ^time:\ [0-9]+\ s\ of\ [0-9]+\ s$ ]]; then took+=", ${line#time: }"; fi; done
  if test -z "$why"; then tries+=("passed on the second try, alone: $q (ran out: ${limits[i]}; alone: $took)")
  else tries+=("failed on the second try, alone: $q (ran out: ${limits[i]}; alone: $why)"); lost="a second try has failed"; fi
done

# --- The jobs' results
failed_jobs=() passed_jobs=()
declare -A passed
for q in "${queue[@]}"; do
  judge "$q"
  if test -n "$why"; then failed_jobs+=("$q"); bad "$q: $why"; continue; fi
  passed_jobs+=("$q")
  if has "$lane" "${ALL_LANES[@]}"; then passed[$lane]=$((${passed[$lane]:-0} + 1)); fi
done
# What had to run is asked of the disk and of the ticket, not of the queue: a job that never got into it has no result above.
tools_tests
tools_passed=0 tools_on_disk=${#tests[@]} due=(${tests[@]+"${tests[@]}"} regenerate)
for p in ${PACKAGES[@]+"${PACKAGES[@]}"}; do due+=("package/${p%%:*}"); done
for lane in ${LANES[@]+"${LANES[@]}"}; do
  on_disk "$lane"
  for t in ${tests[@]+"${tests[@]}"}; do skipped "$lane" "$t" || due+=("$lane/${t##*/}"); done
done
for q in "${due[@]}"; do
  if has "$q" ${passed_jobs[@]+"${passed_jobs[@]}"}; then if [[ $q == tests-tools/* ]]; then tools_passed=$((tools_passed + 1)); fi
  elif ! has "$q" ${failed_jobs[@]+"${failed_jobs[@]}"}; then bad "$q: no job of this run passed it"; fi
done
for p in ${PACKAGES[@]+"${PACKAGES[@]}"}; do
  IFS=: read -r name id title <<< "$p"
  has "package/$name" ${passed_jobs[@]+"${passed_jobs[@]}"} || continue
  d=$WORK/packages/$name
  for f in self pkg gnpdrm.pkg; do test -s "$d/$name.$f" || bad "package $name: the build made no $name.$f"; done
  for f in pkg gnpdrm.pkg; do grep -aqF "UP0001-${id}_00-0000000000000000" "$d/$name.$f" 2> /dev/null || bad "package $name: $name.$f does not have the content id of $id"; done
  # A value in PARAM.SFO ends in a zero byte.
  tr '\0' '\n' < "$d/build/pkg/PARAM.SFO" 2> /dev/null | grep -aqxF "$title" || bad "package $name: the title is not '$title'"
  # A translated program's build has the translator's output in build/gen. Each unsupported instruction is a call in the
  # C. Most builds also keep the count of recomp.py --stats; nxhello's does not.
  if test -d "$d/build/gen"; then
    if test ! -s "$d/build/gen/$name.c"; then bad "package $name: no translated C"
    elif grep -q 'rt_unsupported(UINT64_C(' "$d/build/gen/$name.c"; then bad "package $name: unsupported instructions in its C"; fi
    test ! -e "$d/build/gen/stats.txt" || grep -qx 'unsupported: 0' "$d/build/gen/stats.txt" || bad "package $name: stats.txt does not say 'unsupported: 0'"
  fi
done

# --- The common checks
for l in vector-list lib-list nx-list sdl-list; do
  python3 translator/recomp.py "--$l" > "$L/$l.txt" 2>&1 || bad "recomp.py --$l failed"
  test -s "$L/$l.txt" || bad "recomp.py --$l prints nothing"
  awk -v a="<!-- $l -->" -v b="<!-- /$l -->" '$0 == b {on=0} on && !/^```/ {print} $0 == a {on=1}' docs/translator.md | cmp -s - "$L/$l.txt" \
    || bad "docs/translator.md does not hold the output of recomp.py --$l"
done

expected_paths=(tests/translator/expected tests/translator/generated)
for lane in "${ALL_LANES[@]}"; do expected_paths+=("tests/$lane/*.expected"); done
g "$WORK/changed" diff --no-ext-diff --no-renames --name-only -z --diff-filter=a "$BASE" -- "${expected_paths[@]}"
while IFS= read -r -d '' f; do
  if has "$f" ${CHANGED_EXPECTED[@]+"${CHANGED_EXPECTED[@]}"}; then continue; fi
  if test ! -e "$f" && { has "${f%.expected}" ${REMOVED_TESTS[@]+"${REMOVED_TESTS[@]}"} || has "${f%.expected}.c" ${REMOVED_TESTS[@]+"${REMOVED_TESTS[@]}"}; }; then continue; fi
  bad "an expected or generated file changed, and is not in CHANGED_EXPECTED: $f"
done < "$WORK/changed"

pair() { test ! -f "$1" || test ! -f "$2" || cmp -s "$1" "$2" || bad "two lanes expect different output: $1 and $2"; }
for f in tests/host/*.expected; do pair "$f" "tests/big-endian/${f##*/}"; done
for f in tests/switch-host/xlat_*.expected; do
  n=${f##*/xlat_}
  # nxhello's PS3 test stops at another frame.
  test "$n" = nxhello.expected || pair "$f" "tests/switch-ps3-emulator/${n%.expected}_frames.expected"
done

ticket ticket_after

picture "$L/files.after"
cmp -s "$L/files.before" "$L/files.after" || {
  diff "$L/files.before" "$L/files.after" | grep '^[<>]' | sed -E 's/^([<>]) [0-9a-f]{64} /\1/' | head -n 20
  bad "a file in the repo was written or changed during the run (its .pipeline folder is not looked at)"
}

named_files "$WORK/named"
masked() { # <name>: without the private words in it
  local s=$1 m
  while IFS= read -r m; do test -z "$m" || s=${s//"$m"/***}; done < <(grep -oiEf "$WORDS" <<< "$s" 2> /dev/null)
  echo "$s"
}
search() { # <reason> <list of files> <grep arguments>: in contents, names and link targets. It names the file, never the line.
  local why=$1 list=$2 f
  shift 2
  : > "$WORK/hits.err"
  while IFS= read -r -d '' f; do
    if test ! -L "$f"; then printf '%s\0' "$f" >&4
    elif readlink -- "$f" | grep -q "$@" 2>> "$WORK/hits.err"; then bad "$why in the target of the link $(masked "$f")"; fi
  done < "$list" 4> "$WORK/search"
  xargs -0 grep -l "$@" -- /dev/null < "$WORK/search" > "$WORK/hits" 2>> "$WORK/hits.err"
  while IFS= read -r f; do bad "$why in $(masked "$f")"; done < "$WORK/hits"
  grep -z "$@" < "$list" > "$WORK/hits" 2>> "$WORK/hits.err"
  while IFS= read -r -d '' f; do bad "$why in the name of $(masked "$f")"; done < "$WORK/hits"
  test ! -s "$WORK/hits.err" || bad "$why: grep could not search every file"
}
search 'a private word' "$WORK/named" -iEf "$WORDS"
# Third-party files keep their authors' addresses. Starfall's were taken out (040).
grep -zvE '^third_party/' "$WORK/named" > "$WORK/named.own"
grep -zE '^third_party/starfall/' "$WORK/named" >> "$WORK/named.own"
search 'an email address' "$WORK/named.own" -E '[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[a-z]{2,}'
while IFS= read -r f; do bad "a build output is in the repo: $f"; done \
  < <(tr '\0' '\n' < "$WORK/named" | grep -E '\.(elf|self|pkg|o|nro|nso|map|nacp|rgba)$|/gen/|/save/')

g "$WORK/diff" diff --no-ext-diff --no-renames --name-only -z "$BASE"
g "$WORK/new" ls-files -z --others --exclude-standard
changed=0
while IFS= read -r -d '' f; do
  changed=$((changed + 1)) allowed=
  for p in "$T/*" docs/plan.md .pipeline/backlog.md '.pipeline/summaries/*' apps/versions.txt "${SCOPE[@]}"; do
    # shellcheck disable=SC2053  # a pattern on purpose
    if [[ $f == $p ]]; then allowed=1; break; fi
  done
  test -n "$allowed" || bad "a file outside the scope: $f"
done < <(sort -zu "$WORK/diff" "$WORK/new")

# --- The end
for q in ${failed_jobs[@]+"${failed_jobs[@]}"}; do
  n=${q//\//.}
  echo "--- $q (the last 60 lines of $n.log)"
  tail -n 60 "$L/$n.log" 2> /dev/null
  echo "--- to run it alone: $(command_of "$q")"
done
echo "scope: ${SCOPE[*]} ($changed files changed)"
echo "slowest: $(cat "$L"/*.seconds 2> /dev/null | sort -rn | head -n 3 | awk '{s = $1; sub(/^[0-9]+ /, ""); printf "%s%s %d s", (NR > 1 ? ", " : ""), $0, s}')"
echo "tools tests: $tools_passed passed ($tools_on_disk on the disk)"
for lane in ${LANES[@]+"${LANES[@]}"}; do
  line="$lane: ${passed[$lane]:-0} passed (${base_count[$lane]} + ${new_count[$lane]})"
  test "${bare_count[$lane]}" = 0 || line+=", ${bare_count[$lane]} by exit code only"
  test -z "${left_out[$lane]}" || line+="; left out by PS3_TESTS:${left_out[$lane]}"
  echo "$line"
done
for lane in "${ALL_LANES[@]}"; do
  has "$lane" ${LANES[@]+"${LANES[@]}"} || test "${lane_tests[$lane]}" = 0 || echo "$lane: NOT RUN, the plan's lanes: line does not name it (${lane_tests[$lane]} tests)"
done
if test "${#tries[@]}" -gt 0; then printf '%s\n' "${tries[@]}"; fi
if test "$failures" != 0 || test -s "$L/failures"; then
  echo "failures:"
  sed 's/^/  /' "$L/failures"
  exit 1
fi
finished=1
echo "ALL CHECKS PASSED"
