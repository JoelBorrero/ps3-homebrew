#!/usr/bin/env bash
# Runs a command in the lanes container, from a worktree or the main checkout. Runs on the Mac (bash 3.2) or on Linux.
#   bash tools/lanes-container.sh [--whole] [--logs <folder>] '<command>'
# The repo is at /src. Git works and cannot write: the shared .git is mounted read-only. /opt has the PS3 SDK, RPCS3 and
# devkitPro, read-only too. /memory is a memory disk of 64 MB, for the one test that tools/checks.sh gives it.
# PRIVATE_WORDS, when set, names the word list, which is mounted for the checks.
#   (no --whole)  a small run: 3 processors, any number of them at once
#   --whole       a whole lane or tools/checks.sh: 6 processors, one such run at a time on this machine. The container's
#                 name, ps3-homebrew-whole, is the lock: a second run says who holds it and waits. The lock is gone when
#                 the container is, however this script ended.
#   --logs        where the logs go (default: a folder for this worktree in /tmp). Each run gets a new folder there, at
#                 /logs in the container; the links last and before name the last run and the one before it. Nothing
#                 removes old runs.
# JOBS (default: the processors) is passed on, for tools/checks.sh. The exit code is the command's.
set -u

name=ps3-homebrew-whole
image=ps3-homebrew-lanes
die() { echo "lanes-container: $*" >&2; exit 2; }

whole=
logs=
while [ $# -gt 0 ]; do
  case $1 in
    --whole) whole=1; shift ;;
    --logs) [ $# -ge 2 ] && [ -n "$2" ] || die "--logs needs a folder"; logs=$2; shift 2 ;;
    --) shift; break ;;
    -*) die "unknown option: $1" ;;
    *) break ;;
  esac
done
[ $# = 1 ] && [ -n "$1" ] || die "usage: lanes-container.sh [--whole] [--logs <folder>] '<command>'"
command=$1

repo=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd -P) || die "cannot find the repo"
common=$(git -C "$repo" rev-parse --git-common-dir) || die "git does not work in $repo"
common=$(cd "$repo" && cd "$common" && pwd -P) || die "cannot find the shared .git"
command -v docker > /dev/null 2>&1 || die "docker not found"
docker image inspect "$image" > /dev/null 2>&1 || die "docker is not running, or has no image $image (see docs/toolchain.md)"

if [ -z "$logs" ]; then logs=/tmp/ps3-homebrew-logs-$(id -u)/$(basename "$repo")-$(printf %s "$repo" | cksum | cut -d ' ' -f 1); fi
mkdir -p "$logs" && logs=$(cd "$logs" && pwd -P) || die "cannot make the log folder $logs"
case $logs/ in "$repo"/*) die "the log folder $logs is inside the repo" ;; esac
run=$(mktemp -d "$logs/run.XXXXXX") || die "cannot write to the log folder $logs"
mkdir "$run/logs" || die "cannot write to $run"

cpus=3
[ -z "$whole" ] || cpus=6
set -- --rm --pull=never --platform linux/amd64 --cpus "$cpus" --cidfile "$run/cid" -w /src \
  --mount "type=bind,src=$repo,dst=/src" --mount "type=bind,src=$repo/.git,dst=/src/.git,readonly" \
  --mount type=volume,src=ps3dev-opt,dst=/opt,readonly \
  --mount type=volume,src=devkitpro-opt,dst=/opt/devkitpro,volume-subpath=devkitpro,readonly \
  --mount "type=bind,src=$run/logs,dst=/logs" -e CHECKS_LOGS=/logs \
  --mount type=tmpfs,dst=/memory,tmpfs-size=64m -e CHECKS_MEMORY=/memory -e "JOBS=${JOBS:-$cpus}" \
  -e GIT_OPTIONAL_LOCKS=0 -e GIT_CONFIG_COUNT=1 -e GIT_CONFIG_KEY_0=safe.directory -e GIT_CONFIG_VALUE_0=/src \
  --label "ps3-homebrew.worktree=$repo"
# A worktree's .git is a file that names a folder in the shared .git by its path on this machine.
if [ "$common" != "$repo/.git" ]; then set -- "$@" --mount "type=bind,src=$common,dst=$common,readonly"; fi
if [ -n "${PRIVATE_WORDS:-}" ]; then
  [ -f "$PRIVATE_WORDS" ] || die "PRIVATE_WORDS names no file"
  words=$(cd "$(dirname "$PRIVATE_WORDS")" && pwd -P)/$(basename "$PRIVATE_WORDS")
  set -- "$@" --mount "type=bind,src=$words,dst=/words,readonly" -e PRIVATE_WORDS=/words
fi
if [ -n "$whole" ]; then set -- "$@" --name "$name"; fi

client=
# Removes this run's container, by its id, also when only docker's client was killed. A run that did not get the name has
# no id, so it cannot remove another's.
clean() {
  local rc=$? i=0 id=
  trap - EXIT
  trap '' HUP INT QUIT TERM
  if [ -n "$client" ]; then
    # Docker may be starting the container just now: its id comes before it runs.
    while [ ! -s "$run/cid" ] && kill -0 "$client" 2> /dev/null && [ "$i" -lt 100 ]; do sleep 0.2; i=$((i + 1)); done
    [ -s "$run/cid" ] || kill "$client" 2> /dev/null
  fi
  if [ -s "$run/cid" ]; then
    id=$(cat "$run/cid")
    # With --rm docker may be removing it already, and docker rm does not wait for that.
    i=0
    while docker inspect "$id" > /dev/null 2>&1 && [ "$i" -lt 100 ]; do
      docker rm -f "$id" > /dev/null 2>&1
      sleep 0.2
      i=$((i + 1))
    done
    [ "$i" -lt 100 ] || echo "lanes-container: the container $(printf %s "$id" | cut -c 1-12) is still there" >&2
  fi
  if [ -s "$run/cid" ]; then
    [ ! -L "$logs/last" ] || mv -f "$logs/last" "$logs/before"
    ln -s "$(basename "$run")" "$logs/last"
    echo "lanes-container: logs in $run/logs"
  else
    rm -rf "$run"
  fi
  exit "$rc"
}
trap clean EXIT
trap 'exit 129' HUP
trap 'exit 130' INT
trap 'exit 131' QUIT
trap 'exit 143' TERM

holder() { # prints who has the name; fails when nobody has
  local id state from since now
  id=$(docker ps -aq --no-trunc --filter "name=^/$name\$") || die "docker does not answer"
  [ -n "$id" ] || return 1
  state=$(docker inspect -f '{{.State.Status}}' "$id" 2> /dev/null) || return 1
  from=$(docker inspect -f '{{index .Config.Labels "ps3-homebrew.worktree"}}' "$id" 2> /dev/null)
  since=$(docker inspect -f '{{.Created}}' "$id" 2> /dev/null | cut -c 1-19)
  now=$(date +%s)
  # BSD's date, then GNU's.
  since=$(date -j -u -f %Y-%m-%dT%H:%M:%S "$since" +%s 2> /dev/null || date -u -d "$since" +%s 2> /dev/null) || since=$now
  echo "${from:-an unknown folder} ($state, for $(((now - since) / 60)) minutes)"
  if [ "$state" = created ]; then echo "  it never started: if it stays like this, ask its owner to remove the container $name"; fi
  if [ $((now - since)) -gt 5400 ]; then echo "  it is older than 90 minutes: ask its owner whether it still works"; fi
}

tries=0
said=
while :; do
  if [ -n "$whole" ]; then
    while who=$(holder); do
      tries=0
      # Said again when the state or a warning changes, not for each minute.
      key=$(printf '%s\n' "$who" | sed 's/for [0-9]* minutes//')
      [ "$key" = "$said" ] || { echo "lanes-container: waiting for $name, held by $who"; said=$key; }
      sleep "${LANES_WAIT:-5}"
    done
  fi
  docker run "$@" "$image" bash -c "$command" &
  client=$!
  rc=0
  wait "$client" || rc=$?
  client=
  # Exit 125 without an id: docker made no container. For a whole run another may have been faster (docker says so above).
  if [ "$rc" = 125 ] && [ ! -s "$run/cid" ] && [ -n "$whole" ] && [ "$tries" -lt 3 ]; then
    tries=$((tries + 1))
    rm -f "$run/cid"
    sleep 1
    continue
  fi
  exit "$rc"
done
