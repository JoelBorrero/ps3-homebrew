#!/usr/bin/env bash
# Copy devkitPro's toolchain (devkitA64, libnx) from its Docker image, pinned by digest (005), into the Docker volume
# devkitpro-opt, for the switch-host lane (024). Run once on a machine with Docker and the image:
#   bash tools/devkitpro-volume.sh
# The volume holds devkitpro/ (the image's /opt/devkitpro) and .devkitpro-source (the digest it was copied from). The
# lanes container mounts it with
#   --mount type=volume,src=devkitpro-opt,dst=/opt/devkitpro,volume-subpath=devkitpro
# (Docker 26 or later), so DEVKITPRO=/opt/devkitpro is the same path as in the image. See docs/switch-toolchain.md.
# Never pulls: a missing image exits 2 with the command to pull it. When the volume already holds a copy of this
# digest it changes nothing; a copy without the record is compared with the image file by file, and recorded when it
# matches. Any other content is replaced: the new copy is made beside it and moved in place only once it is complete, and
# the old one is deleted only after that.
# Exit 0: the volume is ready. Exit 1: copying failed. Exit 2: Docker or the image is missing, or a bad argument.
# Works with macOS's bash 3.2.
set -u

IMAGE=devkitpro/devkita64@sha256:1fc388c3a0d34bd2045a6dadcb1020e069d5f876a187fd705de14b4440c00282
PLATFORM=linux/amd64
VOLUME=devkitpro-opt

test "$#" = 0 || { echo "usage: bash tools/devkitpro-volume.sh" >&2; exit 2; }

command -v docker > /dev/null 2>&1 || { echo "devkitpro-volume: docker not found; install Docker and start it" >&2; exit 2; }
docker info > /dev/null 2>&1 || { echo "devkitpro-volume: docker is not running; start it and try again" >&2; exit 2; }
if ! docker image inspect "$IMAGE" > /dev/null 2>&1; then
  echo "devkitpro-volume: image not present; pull it with: docker pull --platform $PLATFORM $IMAGE" >&2
  exit 2
fi

# Runs a shell command in the image with the volume at /v (the image's own toolchain stays at /opt/devkitpro).
in_image() {
  docker run --rm --pull=never --platform "$PLATFORM" -v "$VOLUME:/v" --entrypoint sh "$IMAGE" -c "$1"
}

if docker volume inspect "$VOLUME" > /dev/null 2>&1; then
  state=$(in_image "if test -x /v/devkitpro/devkitA64/bin/aarch64-none-elf-gcc; then
      if test \"\$(cat /v/.devkitpro-source 2> /dev/null)\" = '$IMAGE'; then echo recorded; else echo unrecorded; fi
    else echo empty; fi") || { echo "devkitpro-volume: cannot read the volume $VOLUME" >&2; exit 1; }
  case "$state" in
    recorded)
      echo "devkitpro-volume: $VOLUME already holds the toolchain from $IMAGE; nothing to do"
      exit 0 ;;
    unrecorded)
      echo "devkitpro-volume: $VOLUME holds a toolchain with no record of its source; comparing it with the image"
      if in_image "diff -r --no-dereference -q /opt/devkitpro /v/devkitpro > /dev/null && rm -rf /v/devkitpro.new /v/devkitpro.old && echo '$IMAGE' > /v/.devkitpro-source"; then
        echo "devkitpro-volume: $VOLUME matches $IMAGE; recorded"
        exit 0
      fi
      echo "devkitpro-volume: $VOLUME differs from the image; copying again" ;;
    *)
      echo "devkitpro-volume: $VOLUME holds no toolchain; copying" ;;
  esac
else
  docker volume create "$VOLUME" > /dev/null || { echo "devkitpro-volume: cannot create the volume $VOLUME" >&2; exit 1; }
  echo "devkitpro-volume: created $VOLUME; copying"
fi

# At every point a whole copy is at devkitpro or at devkitpro.old, which the next run puts back. The record comes last.
if ! in_image "set -e
  if test ! -e /v/devkitpro && test -e /v/devkitpro.old; then mv /v/devkitpro.old /v/devkitpro; fi
  rm -rf /v/devkitpro.new /v/devkitpro.old /v/.devkitpro-source
  cp -a /opt/devkitpro /v/devkitpro.new
  if test -e /v/devkitpro; then mv /v/devkitpro /v/devkitpro.old; fi
  mv /v/devkitpro.new /v/devkitpro || { test ! -e /v/devkitpro.old || mv /v/devkitpro.old /v/devkitpro; exit 1; }
  rm -rf /v/devkitpro.old
  echo '$IMAGE' > /v/.devkitpro-source"; then
  echo "devkitpro-volume: copying into $VOLUME failed" >&2
  exit 1
fi
echo "devkitpro-volume: $VOLUME holds the toolchain from $IMAGE"
