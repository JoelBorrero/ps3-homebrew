#!/usr/bin/env bash
# Makes a package for the owner, with a version higher than every one handed over before (docs/toolchain.md, "Packages for
# the owner"). It is the only way to make one: plain `make pkg` always says 01.00.
#   bash tools/package.sh <program> [VARIABLE=value ...]      such as: starfall, or: kart KART_REPLAY=1
# <program> is a row of apps/versions.txt. The settings go to make, and each must change the program; a variant shares the
# counter of its APPID. The new version is the highest one of that APPID in the tables of this folder, of all other
# worktrees and of all local and remote branches, plus 0.01. Run `git fetch` first: this script uses no network. It builds
# in an empty folder, reads the package back, and only then writes the version in apps/versions.txt and puts the packages,
# with package.txt, in <output folder>/<program>-<version>/. After a failure the output folder and the table are as before.
# It runs where git works, on bash 3.2 too. With the SDK installed it builds here; without it, in the lanes container.
# Environment: PACKAGE_OUT (the output folder, default build/packages in the repo, which git ignores), PS3DEV_PREFIX (as
# in tools/ps3dev-env.sh), DEVKITPRO.
# `package.sh --build` is the part that runs in the container. It gives no version. tools/checks.sh builds its packages with it, and prints
# such a command after a failure, to run it alone. Never hand over what it makes.
set -u

here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)
repo=$(cd "$here/.." && pwd -P)
TABLE=apps/versions.txt
die() { echo "package: $*" >&2; exit 1; }

# --- The build: package.sh --build [--keep <folder>] <results folder> <version> <APPID> <program> <title> [VARIABLE=value ...]
# Writes <program>.pkg, <program>.gnpdrm.pkg and facts.txt in the results folder, or fails. With --keep it prints all that
# make says, and after a good build the build folder becomes <folder>, which must not be there before. It is for reading only: its
# Makefile names a path that is gone.
build() {
  local keep=
  if [ "${1:-}" = --keep ]; then
    keep=${2:-}
    [ -n "$keep" ] && [ ! -e "$keep" ] && [ ! -L "$keep" ] || die "--keep needs a folder that is not there: '$keep'"
    shift 2
  fi
  local out=$1 version=$2 appid=$3 program=$4 title=$5 content dir make_rc f i all less
  shift 5
  content=UP0001-${appid}_00-0000000000000000
  # shellcheck source=tools/ps3dev-env.sh
  source "$here/ps3dev-env.sh"
  # make cannot use a path with spaces, so the repo is reached through a link. B is always a new folder.
  B=$(mktemp -d /var/tmp/package.XXXXXX) || die "cannot make a build folder"
  trap 'rm -rf "$B"' EXIT
  dir=$B/$program
  mkdir "$dir" "$B/tmp" "$B/unpacked" && ln -s "$repo" "$B/repo" || die "cannot fill the build folder"
  if [ -f "$repo/apps/$program/Makefile" ]; then
    printf 'include %s/repo/apps/%s/Makefile\n' "$B" "$program" > "$dir/Makefile"
  elif [ -f "$repo/tests/ps3-emulator/$program/Makefile" ]; then
    # Only what git has: an old build/ there would count as up to date.
    cp -R "$repo/tests/ps3-emulator/$program/Makefile" "$repo/tests/ps3-emulator/$program/source" "$dir/" || die "cannot copy $program"
  elif [ -d "$repo/tests/switch/$program" ]; then
    printf 'SDLRENDER_PROGRAM := %s\ninclude %s/repo/apps/sdlrender/Makefile\n' "$program" "$B" > "$dir/Makefile"
  else
    die "$program has no Makefile in apps/ or tests/ps3-emulator/, and is no program of apps/sdlrender"
  fi

  # A clean environment: a variable such as KART_REPLAY that is set by chance must not change the program.
  make_here() {
    env -i PATH="$PATH" LD_LIBRARY_PATH="$LD_LIBRARY_PATH" HOME="$B/tmp" TMPDIR="$B/tmp" PS3DEV="$PS3DEV" PSL1GHT="$PSL1GHT" \
      DEVKITPRO="${DEVKITPRO:-/opt/devkitpro}" PS3_REPO="$B/repo" PYTHONDONTWRITEBYTECODE=1 make -C "$dir" "$@"
  }
  # A setting that is misspelt, or has a value the Makefile does not act on, gives the normal program. So the flags and the
  # title must be others without it.
  flags() { make_here -s --eval 'package_flags: ; $(info $(CFLAGS)|$(TITLE))@:' package_flags ${@+"$@"} 2>&1; }
  if [ "$#" -gt 0 ]; then all=$(flags "$@") || die "make does not take $*: $all"; fi
  i=0
  for f in ${@+"$@"}; do
    i=$((i + 1))
    less=$(flags "${@:1:i-1}" "${@:i+1}") || die "make does not take the settings without $f: $less"
    [ "$less" != "$all" ] || die "the setting $f changes nothing in $program"
  done

  # The SDK's own sfo.xml with the new number in both fields.
  awk -v v="$version" '/<value / {on = /name="(APP_VER|VERSION)"/} on {sub(/[0-9][0-9]\.[0-9][0-9]/, v)} {print}' \
    "$PS3DEV/bin/sfo.xml" > "$B/sfo.xml" || die "cannot write sfo.xml"
  make_rc=0
  make_here -j3 pkg ${@+"$@"} SFOXML="$B/sfo.xml" > "$B/make.log" 2>&1 || make_rc=$?
  if [ -n "$keep" ]; then cat "$B/make.log"; fi
  if [ "$make_rc" != 0 ]; then [ -n "$keep" ] || tail -n 40 "$B/make.log" >&2; die "the build failed (make: $make_rc)"; fi
  for f in elf pkg gnpdrm.pkg; do [ -s "$dir/$program.$f" ] || die "the build made no $program.$f"; done

  # What is in the package, not what was asked for.
  (cd "$B/unpacked" && pkg -x "$dir/$program.pkg") > "$B/unpack.log" 2>&1 || die "pkg -x cannot unpack $program.pkg"
  python3 -I - "$dir/$program" "$B/unpacked/$content/PARAM.SFO" "$content" "$appid" "$version" "$title" "$#" > "$out/facts.txt" << 'P' || exit 1
import struct, sys
base, sfo, content, appid, version, title, settings = sys.argv[1:]
def die(text):
    sys.exit("package: " + text)
for name in (base + ".pkg", base + ".gnpdrm.pkg"):
    head = open(name, "rb").read(0x60)
    if head[:4] != b"\x7fPKG":
        die(name.rsplit("/", 1)[1] + " is not a package")
    got = head[0x30:0x60].rstrip(b"\0").decode("latin-1")
    if got != content:
        die("%s has the content id %s, not %s" % (name.rsplit("/", 1)[1], got, content))
try:
    d = open(sfo, "rb").read()
except OSError:
    die("the package has no PARAM.SFO under its content id")
# PARAM.SFO is little-endian: a header, 16 bytes an entry, the names, the values.
magic, _, names, values, count = struct.unpack_from("<4sIIII", d)
if magic != b"\0PSF":
    die("PARAM.SFO is damaged")
has = {}
for i in range(count):
    name, _, size, _, value = struct.unpack_from("<HHIII", d, 20 + 16 * i)
    name = d[names + name:d.index(b"\0", names + name)].decode()
    has[name] = d[values + value:values + value + size].rstrip(b"\0").decode("utf-8", "replace")
for name, want in (("APP_VER", version), ("VERSION", version), ("TITLE_ID", appid)):
    if has.get(name) != want:
        die("the package says %s %s, not %s" % (name, has.get(name), want))
# A variant may add words to its program's title ("Kart Racer Replay").
got = has.get("TITLE", "")
if got != title and not (settings != "0" and got.startswith(title + " ")):
    die("the package has the title '%s', not '%s'" % (got, title))
print("title:      " + got)
P
  f=$(sha256sum "$dir/$program.elf") && printf 'content id: %s\nELF SHA-256: %s\n' "$content" "${f%% *}" >> "$out/facts.txt" \
    || die "cannot write the facts"
  cp "$dir/$program.pkg" "$dir/$program.gnpdrm.pkg" "$out/" || die "cannot copy the packages"
  [ -z "$keep" ] || mv "$dir" "$keep" || die "cannot move the build folder to $keep"
}
if [ "${1:-}" = --build ]; then shift; build "$@"; exit 0; fi

# --- The number, on the side where git works
[ "$#" -ge 1 ] || { echo "usage: package.sh <program> [VARIABLE=value ...]" >&2; exit 2; }
program=$1
shift
for s in ${@+"$@"}; do
  printf '%s\n' "$s" | grep -qxE '[A-Z][A-Z0-9_]*=[A-Za-z0-9_.-]+' || { echo "package: '$s' is not VARIABLE=value" >&2; exit 2; }
done
export GIT_OPTIONAL_LOCKS=0
# GIT_DIR and the like, which a git hook sets, would name another repo. The caller's settings (GIT_CONFIG...) stay.
v=$(git rev-parse --local-env-vars) || die "git does not work here"
for v in $v; do case $v in GIT_CONFIG*) ;; *) unset "$v" ;; esac; done
top=$(git -C "$repo" rev-parse --show-toplevel) && [ "$top" -ef "$repo" ] || die "git names another folder than $repo: '$top'"

# Checks every row of a table and prints the version of one APPID, or nothing when the table has no row for it.
version_in() { # <table file> <APPID> <where it is from>
  awk -v id="$2" -v from="$3" '
    /^#/ || /^[ \t]*$/ {next}
    $1 !~ /^[A-Z0-9]+$/ || length($1) != 9 || $2 !~ /^[0-9][0-9]\.[0-9][0-9]$/ || NF < 4 || seen[$1]++ {
      print "package: " from ": bad row: " $0 > "/dev/stderr"; bad = 1; exit 1}
    $1 == id {print $2}
    END {exit bad}' "$1"
}
higher() { # <table file> <APPID> <where it is from>: raises "max" to that table's version; a table may lack the row
  local v
  v=$(version_in "$1" "$2" "$3") || return 1
  [ -z "$v" ] || [ "$(number "$v")" -le "$max" ] || max=$(number "$v")
}
number() { local n=${1/./}; echo $((10#$n)); } # 01.02 -> 102

# Prints the next version of an APPID. Every git command that fails, or warns about a branch it skips, stops the script.
# The other worktrees' tables count too: a version given there may not be committed yet.
next_version() { # <APPID>
  local v commit ref found max line folder= here=
  v=$(version_in "$repo/$TABLE" "$1" "$TABLE") || return 1
  [ -n "$v" ] || { echo "package: $TABLE has no row for $1" >&2; return 1; }
  max=$(number "$v")
  git -C "$repo" for-each-ref --format='%(objectname) %(refname)' refs/heads refs/remotes > "$W/refs" 2> "$W/refs.err" \
    && [ ! -s "$W/refs.err" ] && [ -s "$W/refs" ] \
    || { cat "$W/refs.err" >&2; echo "package: git does not list the branches" >&2; return 1; }
  while read -r commit ref; do
    found=$(git -C "$repo" ls-tree --full-tree "$commit" -- "$TABLE") || { echo "package: git cannot read $ref" >&2; return 1; }
    [ -n "$found" ] || continue # a branch from before the table
    git -C "$repo" show "$commit:$TABLE" > "$W/table" || { echo "package: git cannot read $TABLE of $ref" >&2; return 1; }
    higher "$W/table" "$1" "$ref" || return 1
  done < "$W/refs"
  git -C "$repo" worktree list --porcelain > "$W/worktrees" && [ -s "$W/worktrees" ] \
    || { echo "package: git does not list the worktrees" >&2; return 1; }
  while IFS= read -r line; do # a block of lines for each, with an empty line at its end
    case $line in
      'worktree '*) folder=${line#worktree } ;;
      bare | prunable*) [ -d "$folder" ] || folder= ;; # git says that no folder is there
      '')
        [ -n "$folder" ] || continue
        [ -d "$folder" ] && [ -x "$folder" ] || { echo "package: cannot read the worktree $folder" >&2; return 1; }
        [ ! "$folder" -ef "$repo" ] || here=1
        [ ! -e "$folder/$TABLE" ] || higher "$folder/$TABLE" "$1" "$folder/$TABLE" || return 1
        folder= ;;
    esac
  done < "$W/worktrees"
  # In a container a worktree is not where git's list has it, and the others are not there at all.
  [ -n "$here" ] || { echo "package: git does not list this folder, so other worktrees may be missing too: run this on the Mac" >&2; return 1; }
  max=$((max + 1))
  [ "$max" -le 9999 ] || { echo "package: there is no version after 99.99" >&2; return 1; }
  printf '%02d.%02d\n' $((max / 100)) $((max % 100))
}

# The commit, and what the tree has that is not in it.
tree() { git -C "$repo" rev-parse --verify HEAD && git -C "$repo" status --porcelain --untracked-files=all; }

W= lock= part= new= made_out=
cleanup() {
  [ ! -s "$W/cid" ] || docker rm -f "$(cat "$W/cid")" > /dev/null 2>&1
  [ -z "$new" ] || rm -f "$new"
  [ -z "$part" ] || rm -rf "$part"
  [ -z "$made_out" ] || rmdir "$out" 2> /dev/null
  [ -z "$W" ] || rm -rf "$W"
  [ -z "$lock" ] || rmdir "$lock"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM HUP

[ -f "$repo/$TABLE" ] || die "$TABLE is missing"
mkdir -p "$repo/build" || die "cannot make $repo/build"
mkdir "$repo/build/package.lock" 2> /dev/null \
  || die "another run is making a package in this folder (if none is, remove $repo/build/package.lock)"
lock=$repo/build/package.lock
W=$(mktemp -d) || die "cannot make a temporary folder"

appid=$(awk -v p="$program" '!/^#/ && $3 == p {print $1}' "$repo/$TABLE")
[ -n "$appid" ] || die "$TABLE has no row for $program"
case "$appid" in *[!A-Z0-9]*) die "$TABLE has a bad row, or more than one, for $program" ;; esac
title=$(awk -v p="$program" '!/^#/ && $3 == p {sub(/^[^ \t]+[ \t]+[^ \t]+[ \t]+[^ \t]+[ \t]+/, ""); print}' "$repo/$TABLE")
version=$(next_version "$appid") || die "no version was given"
tree=$(tree) || die "git does not name the commit and the changes"
commit=${tree%%$'\n'*}

out=${PACKAGE_OUT:-$repo/build/packages}
case "$out" in /*) ;; *) out=$PWD/$out ;; esac
final=$out/$program-$version
[ ! -e "$final" ] || die "$final is there already"

mkdir "$W/results"
echo "package: building $program $version${*:+ with $*}"
if [ -x "${PS3DEV_PREFIX:-/opt}/ps3dev/ppu/bin/ppu-gcc" ]; then
  bash "$here/package.sh" --build "$W/results" "$version" "$appid" "$program" "$title" ${@+"$@"} || die "no package was made"
else
  command -v docker > /dev/null 2>&1 || die "neither the SDK nor docker is here (see docs/toolchain.md)"
  # docker would make a missing volume, empty.
  docker volume inspect ps3dev-opt > /dev/null || die "docker has no volume ps3dev-opt (see docs/toolchain.md)"
  devkitpro=()
  if docker volume inspect devkitpro-opt > /dev/null 2>&1; then
    devkitpro=(--mount "type=volume,src=devkitpro-opt,dst=/opt/devkitpro,volume-subpath=devkitpro,readonly")
  fi
  docker run --rm --init --pull=never --network none --platform linux/amd64 --cpus 3 --name "ps3-package-$$" --cidfile "$W/cid" \
    -v ps3dev-opt:/opt:ro ${devkitpro[@]+"${devkitpro[@]}"} -v "$repo:/src:ro" -v "$W/results:/results" -w /src ps3-homebrew-lanes \
    bash tools/package.sh --build /results "$version" "$appid" "$program" "$title" ${@+"$@"} || die "no package was made"
  rm -f "$W/cid" # --rm has removed it
fi

# --- The hand-over: everything beside its place first, then the two renames
[ "$(tree)" = "$tree" ] || die "the commit or the files changed during the build: run this again"
[ "$(next_version "$appid")" = "$version" ] || die "$version of $appid was given to another package meanwhile: run this again"
[ -d "$out" ] || { mkdir -p "$out" && made_out=1; } || die "cannot make $out"
mkdir "$out/.$program-$version.$$" && part=$out/.$program-$version.$$ && cp "$W/results/$program.pkg" "$W/results/$program.gnpdrm.pkg" "$part/" || die "cannot write in $out"
{
  printf 'program:    %s\nversion:    %s\nvariant:    %s\n' "$program" "$version" "${*:-none}"
  cat "$W/results/facts.txt"
  printf 'commit:     %s\nchanges:    %s\n' "$commit" "$([ "$tree" = "$commit" ] && echo none || echo 'the tree had changes that are not in the commit')"
  echo "checked:    $program.pkg was unpacked and read. $program.gnpdrm.pkg cannot be unpacked: only its content id was read, not its version."
} > "$part/package.txt" || die "cannot write in $out"
new=$repo/build/versions.txt.new # under the lock
awk -v id="$appid" -v v="$version" '$1 == id {sub(/[0-9][0-9]\.[0-9][0-9]/, v)} {print}' "$repo/$TABLE" > "$new" || die "cannot write $TABLE"
[ "$(version_in "$new" "$appid" "$TABLE")" = "$version" ] || die "cannot write the row of $appid"
trap '' INT TERM HUP # not between the two renames
[ ! -e "$final" ] && mv "$part" "$final" || die "cannot put the packages in $final"
part=
mv "$new" "$repo/$TABLE" || { rm -rf "$final"; die "cannot write $TABLE"; }
new= made_out=

cat "$final/package.txt"
echo "package: $final"
echo "package: commit and push $TABLE now, and name version $version in the report and to the owner"
