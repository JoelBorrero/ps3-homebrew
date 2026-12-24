---
verdict: APPROVE
round: 2
---
# Code review, round 2

All accepted findings of round 1 are closed. No blocker and no major. New: 3 minors and 4 nits, none of which needs another round.
The first of them (m7) matters only when `package.sh` runs inside the lanes container, and is worth its small fix.

## Lanes run again
On copies in the scratch folder, 3 processors.
- `TEST_JOBS=3 bash tests/tools/package_test.sh` - 31 passed, 0 failed
- `tools/package.sh sdlfiles` on the Mac, bash 3.2, real container, volumes read-only, a space in the output path - 01.01 in 3 min 11 s, only its row changed, no
  container and no lock left
- **Open: the whole run**, and with it host, big-endian and all emulator tests. In round 2 I ran no lane; round 2 changed no Makefile of an app, no engine code and no program.

## Plan conformance
- Acceptance criteria: met, except "about a minute" for the test. The report and the test say what it takes. `ticket_before` and `ticket_after` were read, not run: the implementer ran them.
- Out-of-scope changes: none.
- Owner's checks: an empty owner result keeps the ticket In review. It does not block the verdict.

## The findings of round 1
| Finding | Now | Tried again |
|---|---|---|
| M1 | closed | An old `build/` in the real `xlat_cthreads` folder, then a changed program: the normal and the report build give two new SHA-256 sums, neither is the old one |
| m1 | closed on the Mac | A row of another worktree counts when it is not committed, on a detached commit, or in a locked worktree. See m7 for the container |
| m2 | closed | `GIT_DIR=/nowhere` changes nothing. `package_test.sh` has another repo in `GIT_DIR`, and a copy inside another repo |
| m3 | closed | The cases for a new file and a new commit pass. See the first nit |
| m4 | closed | `KART_REPLY=1`, `BREAKOUT_PROFILE=yes`, `BREAKOUT_PROFILE=0`, `CTHREADS_SB_REPRT=1` and `starfall KART_REPLAY=1` stop with "changes nothing" |
| m5 | closed | The 7 faults that were missed, planted again: all 7 are caught, each by the case named in the report. M1's fix undone is caught too |
| m6 | closed | `TEST_JOBS` is read |

## Did a fix bring in a fault?
- **Other worktrees**, on the Mac: without the table, gone: skipped. Gone and locked, a table that cannot be read, a half-edited table: it stops and names the file or
  folder. So one agent's half-edited table stops every hand-over. That is the safe side.
- **Git's top folder**: works through a symbolic link, from `/`, from a relative path and with another case in the path.
- **Its own files**: `build/`, the lock and the new row's file are ignored by git, so they do not count as a change.
- **Settings**: the wrong ones above stop. That the three variants in `docs/toolchain.md` are accepted was seen here for `CTHREADS_SB_REPORT=1`; the implementer made all three.

## New findings
### [minor] m7. In a container the other worktrees are skipped without a word
- Where: `tools/package.sh:161`
- Failing scenario, tried with folders moved as a container shows them: the script runs from a worktree inside the lanes container, where the SDK is, so it builds there. The
  other worktrees' folders are not mounted, git calls them all `prunable`, and an uncommitted 01.04 there is not seen: it gives 01.01.
- `docs/toolchain.md:125` says to run it on the Mac, so this needs a mistake.
- Suggested fix: stop when no folder in git's list is this repo (`-ef "$repo"`). In a container the worktree itself is listed under its Mac path, so this finds it.

### [minor] m8. Breakout has the fault of M1 in one place outside this ticket's files
- Where: `tests/switch-host/xlat_breakout/generate.sh:21`
- It copies all of `third_party/switch-breakout`, with a `build/` that git ignores.
- Failing scenario, tried on this script alone: with an old `build/` there, a change in `utilities.c` or `renderer.c` is not in the game it builds, and it exits 0. `package.sh breakout`
  runs this script.
- It is not a major: the unpatched game does not compile, so only `make -k` or a parallel `make` leaves those two objects, and the folder is kept unmodified by decision D18.
- Suggested fix: `rm -rf "$out/src/build"` after the copy. It is older than this ticket, so the backlog is fine.

### [minor] m9. No repeatable check hands over a program of `apps/sdlrender` by its own name
- Where: `.pipeline/045-lanes-and-tools/checks.sh:111`
- `package.sh` has three ways to find a program. The test and `ticket_after` use two: `starfall` has its own folder in `apps/`, as `kart` has.
- Failing scenario: a wrong line in the third way (`tools/package.sh:39-40`) breaks the seven programs such as `sdlview`, and every check passes. It works today: I made `sdlfiles`.
- Suggested fix: hand over `sdlfiles` in place of `starfall`. That keeps the time and also covers the romfs files.

### [nit] Small things
- `tools/package.sh:175`: a file that was already changed before the build, and changes again during it, gives the same `git status`. `package.txt` then still says that the tree had
  changes, which is true.
- `tools/package.sh:161`: a worktree moved by hand (not with `git worktree move`) is called `prunable`, and its uncommitted row is not seen (tried).
- `tools/package.sh:52`: a setting that changes only something other than the flags or the title would be refused. No program has one, and it fails on the safe side.
- The script is now 250 lines and the test 331. Each new part answers a finding; I would not add more than m7's line.

## `checks.sh` in 046's form
**It keeps every check that matters.** 046 now does these: the lanes and their counts, lone expected files, changed expected files, build outputs, private words, email addresses,
scope, files written during the run. The replay's title is still checked, by the hand-over of `kart`. Two small text checks are gone: that `AGENTS.md` and
`docs/toolchain.md` have the section on packages, and that the docs say to copy `USRDIR/save`. Both texts are there. They need no check.

**Time of `ticket_after`** (20 min 34 s with 3 processors, by the report):
- Nothing in it repeats `tools/checks.sh`: `PACKAGES` is empty, and the lanes build with `make`, never `make pkg`.
- It already runs four chains side by side. With 3 processors more chains gain little. In the whole run it has 6 processors and comes after the queue, alone: six chains fit there.
  Split `sdlrender sdlfiles starfall` (one source file, so give each its own copy of the repo), and move the hand-overs of `starfall` and `breakout` to chains of their own.
- The signing can go from the `plain` builds, as `package_test.sh` does it: the mark is looked for in the ELF before it is signed, so no check reads the signed program. The four
  hand-overs still sign for real. One try each, with other jobs beside them: `hello` 42 s and 29 s, `kart` 81 s and 75 s. That is 6 to 13 s for each of 26 builds.
- Do not start it beside the lanes: it would take processors from the emulator tests, which have time limits.

I did not measure the total with these changes. They are optional.

## Still open
- The whole run with `main` merged in and `base_sha` set to that `main`.
- The owner's check in RPCS3 with Starfall 01.01.
- The decision on m7 to m9.
