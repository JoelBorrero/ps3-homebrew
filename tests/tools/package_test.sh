#!/usr/bin/env bash
# Tests tools/package.sh: the numbers it gives, and that a failure leaves no package and no changed row.
#   bash tests/tools/package_test.sh          in the lanes container, with ps3dev-opt at /opt; about 11 minutes of processor time
# Each case has its own copy of a small repo: the real apps/hello/Makefile and apps/versions.txt, with a program of one
# line, so nothing is written in this repo. Its last line is "package test: <n> passed, <m> failed".
# Environment: TEST_JOBS (cases at once, default 4).
set -u
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
repo=$(cd "$here/../.." && pwd -P)
# shellcheck source=tools/ps3dev-env.sh
source "$repo/tools/ps3dev-env.sh"
command -v ppu-gcc > /dev/null 2>&1 || { echo "package_test: ppu-gcc not found; run: bash tools/ps3dev-setup.sh" >&2; exit 2; }
JOBS=${TEST_JOBS:-4}
W=$(mktemp -d) || exit 2
trap 'rm -rf "$W"' EXIT
export GIT_CONFIG_GLOBAL="$W/gitconfig" GIT_CONFIG_NOSYSTEM=1
unset PACKAGE_OUT
git config --global user.name test && git config --global user.email test && git config --global init.defaultBranch main || exit 2
T=apps/versions.txt
H=apps/hello/Makefile

# The small repo. HELLO_VARIANT=1 stands for a variant with its own title, as KART_REPLAY=1 is; 2 has a wrong title.
M=$W/model
mkdir -p "$M/apps/hello/source" "$M/tools" || exit 2
cp "$repo/$H" "$M/apps/hello/" && cp "$repo/tools/package.sh" "$repo/tools/ps3dev-env.sh" "$M/tools/" && cp "$repo/.gitignore" "$M/" || exit 2
sed 's/^\([A-Z0-9]\{9\} *\)[0-9][0-9]\.[0-9][0-9]/\101.00/' "$repo/$T" > "$M/$T"
echo 'int main(void) { return 0; }' > "$M/apps/hello/source/main.c"
sed -i '/^CONTENTID/a ifeq ($(HELLO_VARIANT),1)\nTITLE := Hello PS3 Variant\nelse ifeq ($(HELLO_VARIANT),2)\nTITLE := Hello PS3s\nendif' "$M/$H"
# Signing the program takes most of a build's time, and package.sh never looks at the signed program. So here it is only copied,
# except in the cases that call real_tools. sfo, pkg and package_finalize are always the SDK's.
cat > "$W/copies" << 'X'
override SPRX := true
override SELF := cp
override FSELF := cp
override SELF_NPDRM := sh -c 'cp "$$0" "$$1"'
X
sed -i "/^HELLO_DIR/r $W/copies" "$M/$H"
# What the build made, for "gives" to compare with what is handed over: a file beside the small repo.
sed -i '/^\t@.*\$(OUTPUT)\.pkg$/a \\t@cd $(CURDIR) \&\& sha256sum hello.elf hello.pkg hello.gnpdrm.pkg > $(HELLO_DIR)/../../../sums || true' "$M/$H"
grep -q sha256sum "$M/$H" || exit 2
# xlat_cthreads with its own Makefile. The program is one line, and its report build says so.
X=tests/ps3-emulator/xlat_cthreads
mkdir -p "$M/$X/source" "$M/tests/translator/libsrc" "$M/translator" || exit 2
sed "/ppu_rules\$/r $W/copies" "$repo/$X/Makefile" > "$M/$X/Makefile"
printf '#ifdef XLAT_CTHREADS_FILE\nconst char what[] __attribute__((used)) = "the report build";\n#endif\nint main(void) { return 0; }\n' > "$M/$X/source/main.c"
touch "$M/tests/translator/libsrc/cthreads.c" "$M/translator/recomp.py"
echo 'mkdir -p "$1" && touch "$1/cthreads.c"' > "$M/tests/translator/sb-build.sh"
git -C "$M" init -q && git -C "$M" add -A && git -C "$M" commit -qm start || exit 2

# --- Helpers. A case runs in its own folder $C, with its repo in $R, and stops at its first wrong thing.
bad() { echo "$*"; exit 1; }
copy() { cp -R "$M" "$C/repo" && R=$C/repo O=$C/out; }
real_tools() { sed -i '/^override /d' "$R/$H" && git -C "$R" commit -qam real || bad "the test cannot change the Makefile"; }
row() { # <version>: writes the row of hello
  sed -i "s/^\(HBKR00010 *\)[^ ]*/\1$1/" "$R/$T"
  grep -q "^HBKR00010 *$1 " "$R/$T" || bad "the test cannot write the row $1"
}
branch() { # <name> <version>: a branch with that row, and back to main
  git -C "$R" checkout -qb "$1" && row "$2" && git -C "$R" commit -qam "$1" && git -C "$R" checkout -q main || bad "the test cannot make a branch"
}
package() { PACKAGE_OUT=$O bash "$R/tools/package.sh" "$@" > "$C/log" 2>&1; }
sfo_field() { sed -n "s/.*'$1': '\([^']*\)'.*/\1/p" "$C/x/sfo"; }
is() { # <folder> <version> <title> [its files]: read with the SDK's tools, not with package.sh
  local x=$C/x f id=UP0001-HBKR00010_00-0000000000000000
  test "$(cd "$1" && ls -A | tr '\n' ' ')" = "${4:-hello.gnpdrm.pkg hello.pkg package.txt }" || bad "$1 holds $(ls -A "$1")"
  rm -rf "$x"
  mkdir "$x" && (cd "$x" && pkg -x "$1/hello.pkg") > /dev/null && sfo -l "$x/$id/PARAM.SFO" > "$x/sfo" || bad "cannot read hello.pkg"
  for f in "APP_VER $2" "VERSION $2" "TITLE_ID HBKR00010" "TITLE $3"; do
    test "$(sfo_field "${f%% *}")" = "${f#* }" || bad "${f%% *} is '$(sfo_field "${f%% *}")', not '${f#* }'"
  done
  for f in hello.pkg hello.gnpdrm.pkg; do test "$(head -c 84 "$1/$f" | tail -c 36)" = "$id" || bad "$f has another content id"; done
}
gives() { # <version> <title> [setting ...]
  local v=$1 t=$2 table text
  shift 2
  table=$(sed "s/^\(HBKR00010 *\)[^ ]*/\1$v/" "$R/$T")
  package hello "$@" || { cat "$C/log"; bad "package.sh failed; $v was wanted"; }
  test -d "$O/hello-$v" || bad "no hello-$v in: $(ls "$O")"
  is "$O/hello-$v" "$v" "$t"
  test "$(cat "$R/$T")" = "$table" || bad "the table is not the old one with $v in the row"
  text=$O/hello-$v/package.txt
  grep -qx "version:    $v" "$text" && grep -qx "variant:    ${*:-none}" "$text" && grep -qx "title:      $t" "$text" \
    && grep -qx "commit:     $(git -C "$R" rev-parse HEAD)" "$text" && grep -qE '^ELF SHA-256: [0-9a-f]{64}$' "$text" \
    && grep -q 'not its version' "$text" || bad "package.txt is wrong: $(cat "$text")"
  test "$(sed -n 's/^ELF SHA-256: //p' "$text")" = "$(sed -n 's/ .*hello\.elf$//p' "$C/sums")" || bad "the SHA-256 is not the ELF's"
  (cd "$O/hello-$v" && tail -n 2 "$C/sums" | sha256sum -c --quiet) || bad "the packages are not those of the build"
}
state() { cat "$R/$T"; git -C "$R" status --porcelain --untracked-files=all; ls "$R/build" 2> /dev/null; find "$C/out" 2> /dev/null | LC_ALL=C sort; }
fails() { # <a part of the message> [package.sh's arguments, default hello]: for that reason, and changes nothing
  local why=$1 before
  shift
  test "$#" -gt 0 || set -- hello
  mkdir -p "$R/build"
  before=$(state)
  package "$@" && bad "package.sh passed; '$why' was wanted"
  grep -qF -- "$why" "$C/log" || { cat "$C/log"; bad "failed for another reason than '$why'"; }
  test "$(state)" = "$before" || bad "a failure ('$why') changed the table, the repo or the output folder"
}
one_field() { # <name>: an sfo.xml with only that field raised, which the Makefile then uses
  sed "/name=\"$1\"/,/<\/value>/s/01\.00/01.01/" "$PS3DEV/bin/sfo.xml" > "$R/one.xml"
  test "$(grep -c '01\.01' "$R/one.xml")" = 1 || bad "the test cannot raise one field"
  use_xml '$(HELLO_DIR)/../../one.xml'
}
use_xml() { sed -i "/^HELLO_DIR/a override SFOXML := $1" "$R/$H"; grep -qF "SFOXML := $1" "$R/$H" || bad "the test cannot change SFOXML"; }
stand_in() { # <command> <script>: a command of that name, which "with" puts first in the PATH
  mkdir -p "$C/bin" && printf '#!/bin/bash\n%s\n' "$2" > "$C/bin/$1" && chmod +x "$C/bin/$1" || bad "the test cannot make a $1"
}
with() { local PATH=$C/bin:$PATH; "$@"; }
after_pkg() { # <command>: one more command at the end of the pkg rule
  awk -v c="$1" '{print} /^\t@.*\$\(OUTPUT\)\.pkg$/ {print "\t@" c; n++} END {exit n != 1}' "$R/$H" > "$C/m" && cp "$C/m" "$R/$H" || bad "the test cannot change the pkg rule"
}

# --- Numbers
case_twice_then_an_old_package() {
  copy
  real_tools
  gives 01.01 'Hello PS3'
  grep -qx 'changes:    none' "$O/hello-01.01/package.txt" || bad "changes in a clean tree"
  git -C "$R" commit -qam row || bad "the test cannot commit"
  echo '/* new, and git does not know it */' > "$R/apps/hello/source/other.c"
  gives 01.02 'Hello PS3'
  grep -q '^changes:    the tree had changes' "$O/hello-01.02/package.txt" || bad "no word of the changes"
  cp "$O/hello-01.02/hello.pkg" "$R/old.bin" # and then a build that gives the package of the number before
  after_pkg 'cp $(HELLO_DIR)/../../old.bin $(OUTPUT).pkg'
  fails 'the package says APP_VER 01.02, not 01.03'
}
case_carry_and_spaces() { copy; mv "$R" "$C/a repo"; R="$C/a repo" O="$C/out/a folder"; row 01.99; gives 02.00 'Hello PS3'; }
case_local_branch_and_variant() { copy; branch one 01.05; gives 01.06 'Hello PS3 Variant' HELLO_VARIANT=1; }
case_remote_branch() {
  copy
  branch one 01.07
  git clone -q "$R" "$C/clone"
  R=$C/clone
  test -z "$(git -C "$R" branch --list one)" || bad "the branch is not only on the remote"
  gives 01.08 'Hello PS3'
}
case_branch_without_table_and_chance_variable() { # a variant's setting that is only in the environment does not count
  copy
  git -C "$R" checkout -qb old; git -C "$R" rm -q "$T"; git -C "$R" commit -qm old; git -C "$R" checkout -q main
  HELLO_VARIANT=1 gives 01.01 'Hello PS3'
}
case_other_worktrees() { # a row there that is not committed counts; a folder that is gone does not, unless git still counts on it
  copy
  git -C "$R" worktree add -q "$C/a tree" -b tree
  git -C "$R" worktree add -q "$C/gone" -b gone
  rm -r "$C/gone"
  sed -i 's/^\(HBKR00010 *\)[^ ]*/\101.04/' "$C/a tree/$T"
  gives 01.05 'Hello PS3'
  git -C "$R" worktree lock "$C/gone"
  fails 'cannot read the worktree'
  git -C "$R" worktree unlock "$C/gone"
  sed -i 's/^\(HBKR00010 *\)[^ ]*/\11.4/' "$C/a tree/$T"
  fails "a tree/$T: bad row: HBKR00010"
}
case_worktree_elsewhere() { # as in a container: this folder is not where git's list has it, so the other rows cannot be trusted
  copy
  git -C "$R" worktree add -q "$C/tree" -b tree
  mv "$C/tree" "$C/moved"
  R=$C/moved
  fails 'git does not list this folder'
}
case_another_repo() { # named by GIT_DIR, which does not count; or around a copy that has no .git
  copy
  branch one 01.05
  cp -R "$M" "$C/other"
  GIT_DIR=$C/other/.git GIT_WORK_TREE=$C/other gives 01.06 'Hello PS3'
  rm -rf "$R/.git" "$O"
  git init -q "$C" && git -C "$C" commit -q --allow-empty -m around || bad "the test cannot make a repo"
  package hello && bad "package.sh passed in a copy inside another repo"
  grep -q 'git names another folder' "$C/log" && test ! -e "$O" || { cat "$C/log"; bad "another reason, or a package"; }
}
case_with_docker() { # the Mac's way: a stand-in runs the command that the container would run
  copy
  stand_in docker 'echo "$*" >> "'"$C"'/docker"
test "$1" = run || exit 0
while test "$1" != ps3-homebrew-lanes; do case $1 in *:/src:ro) src=${1%:/src:ro} ;; *:/results) results=${1%:/results} ;; esac; shift; done
shift
cd "$src" && PS3DEV_PREFIX="'"$PS3DEV_PREFIX"'" exec "${@/#\/results/$results}"'
  PS3DEV_PREFIX=$C/none with gives 01.01 'Hello PS3 Variant' HELLO_VARIANT=1
  grep -q '^run .*--pull=never --network none .* ps3dev-opt:/opt:ro .*devkitpro,readonly ' "$C/docker" || bad "docker was called with: $(cat "$C/docker")"
}
case_stopped_between_the_renames() { # a signal there must not leave the packages without their row
  copy
  stand_in mv 'case "${!#}" in */hello-01.01) kill -TERM "$PPID" ;; esac; exec '"$(command -v mv)"' "$@"'
  with gives 01.01 'Hello PS3'
}
case_plain_make() {
  copy
  real_tools
  make -j4 -C "$R/apps/hello" pkg > "$C/log" 2>&1 || { cat "$C/log"; bad "make -j4 pkg failed"; }
  mkdir "$C/p" && cp "$R"/apps/hello/*.pkg "$C/p/"
  is "$C/p" 01.00 'Hello PS3' 'hello.gnpdrm.pkg hello.pkg '
}
case_same_moment() {
  copy
  local a=0 b=0 p
  PACKAGE_OUT=$O bash "$R/tools/package.sh" hello > "$C/a" 2>&1 &
  p=$!
  PACKAGE_OUT=$O bash "$R/tools/package.sh" hello > "$C/b" 2>&1 || b=$?
  wait "$p" || a=$?
  test "$a$b" = 01 || test "$a$b" = 10 || bad "exits $a and $b: one of two runs at once must stop"
  grep -q 'another run is making a package' "$C/a" "$C/b" || bad "the second did not stop at the lock"
  test "$(ls "$O")" = hello-01.01 || bad "packages: $(ls "$O")"
  is "$O/hello-01.01" 01.01 'Hello PS3'
}
case_number_taken_meanwhile() { # a branch with the same number comes while the package is built
  copy
  branch late 01.01
  local c; c=$(git -C "$R" rev-parse late); git -C "$R" branch -qD late
  after_pkg "git -C \$(HELLO_DIR) branch late $c"
  fails '01.01 of HBKR00010 was given to another package meanwhile'
}

case_old_build_folder() { # of xlat_cthreads, whose folder is copied: neither the normal nor the report build may take it
  copy
  local want
  PS3_REPO=$R make -C "$R/$X" > "$C/log" 2>&1 && test -s "$R/$X/build/main.o" || { cat "$C/log"; bad "the test cannot build $X"; }
  sed -i 's/^int main/const char new[] __attribute__((used)) = "the new program";\n&/' "$R/$X/source/main.c"
  touch -d '2 days ago' "$R/$X/source/main.c" # so that only an empty build folder gives the new program
  for want in 'the new program' 'the report build'; do
    if test "$want" = 'the report build'; then set -- CTHREADS_SB_REPORT=1; fi
    rm -rf "$O" "$C/x"
    package xlat_cthreads "$@" || { cat "$C/log"; bad "no package"; }
    mkdir "$C/x" && (cd "$C/x" && pkg -x "$O"/*/xlat_cthreads.pkg) > /dev/null
    grep -aq "$want" "$C"/x/*/USRDIR/EBOOT.BIN || bad "the package does not have $want"
  done
}
case_changed_meanwhile() { # files, and then the commit, while the package is built
  copy
  after_pkg 'echo new > $(HELLO_DIR)/new.c'
  mkdir -p "$R/build"
  package hello && bad "package.sh passed though a file came during the build"
  grep -q 'changed during the build' "$C/log" && test ! -e "$O" && grep -q '^HBKR00010 *01\.00 ' "$R/$T" || { cat "$C/log"; bad "another reason, or something is left"; }
  sed -i 's/echo new > .*new\.c$/git -C $(HELLO_DIR) -c user.name=test -c user.email=test commit -q --allow-empty -m new/' "$R/$H"
  fails 'changed during the build'
}

# --- The part that tools/checks.sh uses
build_only() { # <kept folder> <title>
  rm -rf "$C/results" && mkdir "$C/results" || bad "the test cannot make a folder"
  bash "$R/tools/package.sh" --build --keep "$1" "$C/results" 01.00 HBKR00010 hello "$2" > "$C/log" 2>&1
}
case_keep() { # the build folder stays after a good build only, and the log has all that make said
  copy
  local f before
  before=$(state)
  build_only "$C/kept" 'Hello PS3' || { cat "$C/log"; bad "no package"; }
  for f in hello.self hello.pkg hello.gnpdrm.pkg build/pkg/PARAM.SFO; do test -s "$C/kept/$f" || bad "no $f in the kept folder"; done
  cmp "$C/kept/hello.pkg" "$C/results/hello.pkg" || bad "the kept package is another one"
  grep -q '^make: Leaving directory' "$C/log" || { cat "$C/log"; bad "the log does not have what make said"; }
  echo mine > "$C/kept/mine"
  build_only "$C/kept" 'Hello PS3' && bad "it built into a folder that is there"
  grep -q 'needs a folder that is not there' "$C/log" && test -s "$C/kept/mine" && test ! -e "$C/kept/hello" || { cat "$C/log"; bad "another reason, or the folder changed"; }
  build_only "$C/other" 'Hello PS4' && bad "it passed with another title"
  grep -q "not 'Hello PS4'" "$C/log" && test ! -e "$C/other" || { cat "$C/log"; bad "another reason, or a kept folder"; }
  test "$(state)" = "$before" || bad "a build changed the table, the repo or the output folder"
  after_pkg 'echo the reason; seq 100; exit 1'
  build_only "$C/other" 'Hello PS3' && bad "a failed build passed"
  grep -qx 'the reason' "$C/log" && grep -q 'the build failed' "$C/log" && test ! -e "$C/other" || { cat "$C/log"; bad "the reason is not in the log, or a kept folder"; }
}
case_only_under_j() { # as Capture the Flag once: a build that fails only when make runs side by side, which -j1 does not
  copy
  after_pkg 'case "$$MAKEFLAGS" in *--jobserver*) echo only under -j; exit 1 ;; esac'
  fails 'the build failed'
  grep -qx 'only under -j' "$C/log" || { cat "$C/log"; bad "another reason"; }
}

# --- Faults in the build
case_only_app_ver() { copy; one_field APP_VER; fails 'the package says VERSION 01.00, not 01.01'; }
case_only_version() { copy; one_field VERSION; fails 'the package says APP_VER 01.00, not 01.01'; }
case_sfoxml_ignored() { copy; use_xml '$(PS3DEV)/bin/sfo.xml'; fails 'the package says APP_VER 01.00, not 01.01'; }
case_title() { copy; sed -i 's/^\(TITLE.*\)Hello PS3$/\1Hello PS4/' "$R/$H"; fails "the package has the title 'Hello PS4', not 'Hello PS3'"; }
case_variant_title() { copy; fails "the package has the title 'Hello PS3s', not 'Hello PS3'" hello HELLO_VARIANT=2; }
case_appid() { copy; sed -i 's/^\(APPID.*\)HBKR00010/\1HBKR00011/' "$R/$H"; fails 'the package says TITLE_ID HBKR00011, not HBKR00010'; }
case_contentid() { copy; sed -i 's/^\(CONTENTID.*\)HBKR00010/\1HBKR00011/' "$R/$H"; fails 'hello.pkg has the content id UP0001-HBKR00011'; }
case_gnpdrm_contentid() {
  copy
  after_pkg 'printf UP0001-HBKR00011 | dd of=$(OUTPUT).gnpdrm.pkg bs=1 seek=48 conv=notrunc'
  fails 'hello.gnpdrm.pkg has the content id UP0001-HBKR00011'
}
case_failed_build() { copy; echo 'int x = ;' >> "$R/apps/hello/source/main.c"; fails 'the build failed'; }
case_no_package() { copy; after_pkg 'rm $(OUTPUT).pkg'; fails 'the build made no hello.pkg'; }
case_a_rename_fails() { # of the packages, and of the table
  copy
  local f
  for f in hello-01.01 versions.txt; do
    stand_in mv 'case "${!#}" in */'$f') exit 1 ;; esac; exec '"$(command -v mv)"' "$@"'
    with fails 'cannot'
  done
}
case_output_folder() { copy; echo keep > "$O"; fails "cannot make $O"; }

# --- Faults before the build
case_git() {
  copy
  local s real before
  real=$(command -v git)
  for s in for-each-ref ls-tree show worktree --local-env-vars --show-toplevel --verify status; do
    stand_in git 'for a in "$@"; do test "$a" != '$s' || { echo planted >&2; exit 128; }; done; exec '"$real"' "$@"'
    mkdir -p "$R/build"
    before=$(state)
    with package hello && bad "package.sh passed though git $s fails"
    grep -q planted "$C/log" && ! grep -q building "$C/log" || { cat "$C/log"; bad "git $s failed, and the script went on"; }
    test "$(state)" = "$before" || bad "git $s failed, and something changed"
  done
  rm -rf "$R/.git"
  package hello && bad "package.sh passed without git"
  test ! -e "$O" || bad "a package without git"
}
case_git_skips_a_branch() {
  copy
  echo nothing > "$R/.git/refs/heads/broken"
  fails 'git does not list the branches'
  printf '%040d\n' 7 > "$R/.git/refs/heads/broken"
  fails 'package: git '
}
case_rows() {
  copy
  local v
  fails 'has no row for nothing' nothing
  for v in 1.02 01.2 01.02a v01.02 0102 001.02; do row "$v"; fails 'bad row: HBKR00010'; done
  row 99.99
  fails 'no version after 99.99'
  row 01.00
  echo 'HBKR00010  01.04  other  Other' >> "$R/$T"
  fails 'bad row: HBKR00010'
  git -C "$R" checkout -q "$T"
  sed -i '/^HBKR00010/i <<<<<<< HEAD' "$R/$T"
  fails 'bad row: <<<<<<<'
  git -C "$R" checkout -q "$T"
  sed -i '/^HBKR00010/d' "$R/$T"
  fails 'has no row for hello'
}
case_bad_row_in_a_branch() { copy; branch one 1.9; fails 'refs/heads/one: bad row: HBKR00010'; }
case_arguments() {
  copy
  fails 'is not VARIABLE=value' hello 'A=$(x)'
  fails 'is not VARIABLE=value' hello clean
  fails 'has no row for' ''
  fails 'the setting HELLO_VARIENT=1 changes nothing' hello HELLO_VARIENT=1
  fails 'the setting HELLO_VARIANT=yes changes nothing' hello HELLO_VARIANT=yes
  fails 'the setting HELLO_VARIENT=1 changes nothing' hello HELLO_VARIANT=1 HELLO_VARIENT=1
  mkdir -p "$O/hello-01.01"
  fails 'is there already'
}

run_case() { local rc=0; C=$W/$1; mkdir "$C"; ("case_$1") > "$W/$1.txt" 2>&1 < /dev/null || rc=$?; echo "$rc" > "$W/$1.rc"; rm -rf "$C"; }
# Each worker takes the next case nobody has: the long ones come first, so that none is left for the end.
worker() { local c; for c in $cases; do if mkdir "$W/$c.taken" 2> /dev/null; then run_case "$c"; fi; done; }
long='twice_then_an_old_package old_build_folder plain_make'
cases="$long $(declare -F | sed -n 's/^declare -f case_//p' | grep -vxF "$(echo "$long" | tr ' ' '\n')")"
i=0
while [ "$i" -lt "$JOBS" ]; do worker & i=$((i + 1)); done
wait
passed=0
failed=0
for c in $cases; do
  if [ "$(cat "$W/$c.rc" 2> /dev/null)" = 0 ]; then
    passed=$((passed + 1))
    echo "PASS $c"
  else
    failed=$((failed + 1))
    echo "FAIL $c"
    sed 's/^/    /' "$W/$c.txt"
  fi
done
echo "package test: $passed passed, $failed failed"
[ "$failed" = 0 ] && [ "$passed" -gt 0 ]
