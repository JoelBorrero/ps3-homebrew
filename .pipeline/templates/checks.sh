# The checks of ticket <NNN>, read by tools/checks.sh, which runs the lanes and the common checks. Copy it to
# .pipeline/<NNN-slug>/checks.sh. It holds these settings and the two functions, no other variables. Paths are from the repo's root.
#   PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh <NNN-slug>'

# Patterns of the files this ticket may change; * also matches /. The ticket's own folder, docs/plan.md, the backlog,
# the summaries and apps/versions.txt are always allowed.
SCOPE=('<path or pattern>')
# Tests of the base that are deleted or renamed: tests/host/old_test.c, tests/host/old_folder, tests/tools/old_test.sh.
REMOVED_TESTS=()
# New tests whose exit code alone decides, with no expected file: tests/host/new_test.c.
NO_EXPECTED=()
# Expected or generated files of the base that this ticket changes or deletes. Say why in the plan.
CHANGED_EXPECTED=()
# Packages to build, <program>:<APPID>:<title>, for a folder in apps/, or a program of apps/sdlrender or tests/ps3-emulator: 'starfall:HSTF00040:Starfall'.
PACKAGES=()
# The tests of the ps3-emulator lane to run, by folder name. Empty means all. A test that the ticket adds or
# changes must be among them. The end of the run names what is left out.
PS3_TESTS=()

# Both functions run from the repo's root in a shell of their own, write nothing in the repo, and must return 0. A failure is reported
# with bad "<reason>". A command that fails in the middle is not noticed: write <command> || bad "<reason>".
# They have $BASE (base_sha), $T (the ticket's folder), $LOGS (<lane>.<test>.log for each job) and $PACKAGE_DIR (<program>/, for
# reading only: make cannot build there again).
ticket_before() { # before the lanes start
  return 0
}
ticket_after() { # after the lanes and packages
  return 0
}
