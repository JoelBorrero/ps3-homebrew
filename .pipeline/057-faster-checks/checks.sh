# The checks of ticket 057, read by tools/checks.sh, which runs the lanes and the common checks. It holds these settings and the two functions, no other variables. Paths are from the repo's root.
#   PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh 057-faster-checks'

# Patterns of the files this ticket may change; * also matches /. The ticket's own folder, docs/plan.md, the backlog,
# the summaries and apps/versions.txt are always allowed.
SCOPE=(tools/checks.sh tools/package.sh tests/tools/run.sh tests/tools/checks_test.sh tests/tools/package_test.sh .pipeline/templates/checks.sh
  AGENTS.md docs/toolchain.md)
# Tests of the base that are deleted or renamed: tests/host/old_test.c, tests/host/old_folder, tests/tools/old_test.sh.
REMOVED_TESTS=()
# New tests whose exit code alone decides, with no expected file: tests/host/new_test.c.
NO_EXPECTED=()
# Expected or generated files of the base that this ticket changes or deletes. Say why in the plan.
CHANGED_EXPECTED=()
# Packages to build, <program>:<APPID>:<title>, for a folder in apps/ or a program of apps/sdlrender: 'starfall:HSTF00040:Starfall'.
PACKAGES=('hello:HBKR00010:Hello PS3' 'kart:HBKR00017:Kart Racer' 'capture:HCTF00053:Capture the Flag')
# The tests of the ps3-emulator lane to run, by folder name. Empty means all. A test that the ticket adds or
# changes must be among them. The end of the run names what is left out.
PS3_TESTS=(kart_frames kart_packs_frames kart_rivals_frames)

# Both functions run from the repo's root in a shell of their own, write nothing in the repo, and must return 0. A failure is reported
# with bad "<reason>". A command that fails in the middle is not noticed: write <command> || bad "<reason>".
# They have $BASE (base_sha), $T (the ticket's folder), $LOGS (<lane>.<test>.log for each job) and $PACKAGE_DIR (<program>/, for
# reading only: make cannot build there again).
ticket_before() { # before the lanes start
  ! grep -nE 'make .*pkg' tools/checks.sh || bad "tools/checks.sh has a build command of its own for packages"
  return 0
}
ticket_after() { # after the lanes and packages
  local p f
  # The kept folders hold what the tickets' own checks read.
  for p in hello kart capture; do
    for f in "$p.self" "$p.pkg" "$p.gnpdrm.pkg" build/pkg/PARAM.SFO; do test -s "$PACKAGE_DIR/$p/$f" || bad "the kept folder of $p has no $f"; done
  done
  test -s "$PACKAGE_DIR/capture/build/gen/capture.c" || bad "the kept folder of capture has no build/gen/capture.c"
  echo "seconds of the emulator jobs (the build is in them; the limit of 300 s is for the emulator alone), of the tools' tests and of the packages:"
  cat "$LOGS"/{ps3-emulator,tests-tools,package}.*.seconds || bad "a job has no seconds"
  return 0
}
