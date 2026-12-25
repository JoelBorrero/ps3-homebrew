# The checks of ticket 055, read by tools/checks.sh, which runs the lanes and the common checks.
#   PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh 055-small-fixes'

# Patterns of the files this ticket may change; * also matches /. The ticket's own folder, docs/plan.md, the backlog,
# the summaries and apps/versions.txt are always allowed.
SCOPE=(tools/split-reference.py tools/rpcs3-run.sh tools/build-sample.sh tools/assetc.py tools/make-pack.py tools/triangle-reference.py
  tools/rpcs3-setup.sh tools/devkitpro-volume.sh tests/tools/small_tools_test.sh apps/input/Makefile
  docs/split.md docs/asset-converter.md docs/packs.md docs/first-triangle.md docs/rpcs3.md docs/switch-toolchain.md docs/sdlrender.md)
# Tests of the base that are deleted or renamed: tests/host/old_test.c, tests/host/old_folder, tests/tools/old_test.sh.
REMOVED_TESTS=()
# New tests whose exit code alone decides, with no expected file: tests/host/new_test.c.
NO_EXPECTED=()
# Expected or generated files of the base that this ticket changes or deletes. Say why in the plan.
CHANGED_EXPECTED=()
# Packages to build, <program>:<APPID>:<title>, for a folder in apps/ or a program of apps/sdlrender: 'starfall:HSTF00040:Starfall'.
PACKAGES=()
# The tests of the ps3-emulator lane to run, by folder name. Empty means all: each of them runs tools/rpcs3-run.sh.
PS3_TESTS=()

# Both functions run from the repo's root in a shell of their own, write nothing in the repo, and must return 0. A failure is reported
# with bad "<reason>". A command that fails in the middle is not noticed: write <command> || bad "<reason>".
# They have $BASE (base_sha), $T (the ticket's folder), $LOGS (<lane>.<test>.log for each job) and $PACKAGE_DIR (<program>/).
ticket_before() { # before the lanes start
  return 0
}
ticket_after() { # after the lanes and packages
  local d f k n a b count=0
  export PYTHONDONTWRITEBYTECODE=1
  d=$(mktemp -d) || { bad "no temporary folder"; return 0; }
  mkdir "$d/old" && git archive "$BASE" tools apps/basics3d/models | tar -xf - -C "$d/old" || bad "cannot read the base's tools"
  # The tools give the same bytes as the base's, or the same exit code, for every input in the repo.
  while IFS= read -r -d '' f; do
    k=mesh
    if [[ $f == *.png ]]; then k=tex; fi
    rm -f "$d/a" "$d/b"
    a=0; python3 "$d/old/tools/assetc.py" "$k" "$f" "$d/a" 2> /dev/null || a=$?
    b=0; python3 tools/assetc.py "$k" "$f" "$d/b" 2> /dev/null || b=$?
    test "$a" = "$b" && { test "$a" != 0 || cmp -s "$d/a" "$d/b"; } || bad "assetc.py gives another result for $f"
    count=$((count + 1))
  done < <(git ls-files -z -- '*.gltf' '*.glb' '*.png' ':(exclude)docs')
  test "$count" -ge 31 || bad "only $count inputs were compared"
  for f in assets/packs/default assets/packs/example tests/kart/pack_test; do
    python3 "$d/old/tools/make-pack.py" "$f" "$d/a" && python3 tools/make-pack.py "$f" "$d/b" && cmp "$d/a" "$d/b" || bad "make-pack.py gives another result for $f"
  done
  for n in 1 2 3 4; do
    python3 "$d/old/tools/split-reference.py" make --viewports "$n" "$d/a" && python3 tools/split-reference.py make --viewports "$n" "$d/b" \
      && cmp "$d/a" "$d/b" || bad "split-reference.py make gives another picture for $n viewports"
  done
  rm -rf "$d"
  echo "the same results as the base's tools: $count images and meshes, 3 packs, 4 pictures"
  # One test of the switch-ps3-emulator lane, which the plan leaves out: tools/rpcs3-run.sh does not know the lane.
  PS3_TIMEOUT=300 bash tools/ps3-emulator-lane.sh tests/switch-ps3-emulator/nxhello_frames || bad "nxhello_frames failed"
  return 0
}
