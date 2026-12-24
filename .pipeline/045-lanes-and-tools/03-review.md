---
verdict: CHANGES_REQUESTED
round: 1
---
# Code review

**Can `tools/package.sh` hand over a wrong package and say all is well? Yes, in one way that must be fixed (M1):** for `xlat_cthreads` it can pack an old
program under a new version, with `changes: none`. The fix is one line. For the programs in `apps/` I found no way to get an old program.
A version that is not higher needs a broken hand-over rule or an odd environment (m1, m2). 0 blockers, 1 major, 6 minors, 5 nits.

## Lanes run again
All on copies in the scratch folder, 3 processors.
- `bash tests/tools/package_test.sh` - 24 passed, 0 failed, in 2 min 19 s
- `bash tools/ps3-emulator-lane.sh tests/ps3-emulator/xlat_cthreads` - 1 passed, 0 failed
- the same for `hello_frames` - failed on the default time limit beside two other jobs; alone, with `PS3_TIMEOUT=300`: 1 passed, 0 failed
- `tools/package.sh hello` on the Mac, bash 3.2, from a git worktree, spaces in both paths, real container without network: 01.01, 29 s, only the row changed
- `make -j8 pkg` for `hello` and `split`: works in a clean folder; no change keeps the package; a changed source gives a new one; both fields 01.00
- **Open: the whole run**, and with it host, big-endian and the other emulator tests. By the coordinator's decision it is made after this review, with `main` merged
  in. The other programs' `pkg` rule was read (the same lines in all 11 Makefiles), not built again. None of this decides the verdict.

## Plan conformance
- Acceptance criteria: met, except that "It builds in an empty folder" (Design, 2) is false for `xlat_cthreads` (M1). The test takes over two minutes, not about one.
- The table: 19 rows, each with the title and APPID of its Makefile. The Makefiles with an APPID and no row are test programs (`lane_selftest`, `saves_disk`,
  `xlat_cthreads_lse`). No other branch has the table yet.
- Out-of-scope changes: none. The deviations in the report are sound. No private word in the changed files.
- Owner's checks: an empty owner result keeps the ticket In review. It does not block the verdict.

## Findings
### [major] M1. `xlat_cthreads` can be handed over with an old program, or as the wrong variant
- Where: `tools/package.sh:37`
- `cp -R` copies the whole test folder, also a `build/` that git ignores. The copies are all new, so make takes the old objects as up to date.
- Failing scenario, tried: run `make` in `tests/ps3-emulator/xlat_cthreads`, change and commit `source/main.c`, then `package.sh xlat_cthreads`. It exits 0
  with 01.01 and `changes: none`, and the ELF's SHA-256 is that of the old build (`badd031a...`). Without the old `build/` it is `7b7a3791...`.
- Second scenario, tried: with the same old `build/`, `package.sh xlat_cthreads CTHREADS_SB_REPORT=1` gives the **normal** program (the same SHA-256) and says
  `variant: CTHREADS_SB_REPORT=1`. Both have one title, so nothing shows it. The owner would run the report build on a real PS3 and get no report.
- Suggested fix: copy only `Makefile` and `source`, as the `generate.sh` scripts do for this reason. Add a case: an old `build/` in the program's folder.

### [minor] m1. A row that is not committed is not seen, and the same number is given again
- Where: `tools/package.sh:119-137`
- Failing scenario, tried: `package.sh hello` in one worktree gives 01.01; before the commit, `package.sh hello` in a second worktree also gives 01.01. The same after a
  `git stash` of the row, with another `PACKAGE_OUT`. The plan allows this and `AGENTS.md` has the rule, so it is not a major. But there are five worktrees now.
- Suggested fix: also read the table of each folder in `git worktree list --porcelain`. That closes the first case. The stash stays with the rule.

### [minor] m2. `GIT_DIR` in the environment makes it read another repo
- Where: `tools/package.sh:104` and all `git -C "$repo"` calls
- Failing scenario, tried: a branch has 01.05, and `GIT_DIR` names another repo, as it can inside a git hook. The script gives 01.01 and that repo's commit. A copy
  without its own `.git` inside another repo does the same: 01.01, with the outer repo's commit.
- Suggested fix: unset git's own variables, and stop unless `git rev-parse --show-toplevel` is `$repo`.

### [minor] m3. The commit and "changes" are read only before the build
- Where: `tools/package.sh:166-167`
- Failing scenario, tried: `main.c` changes while the build runs. The package has the new text, and `package.txt` says `changes: none`. Starfall's build took 6 minutes
  in a folder where other sessions may work.
- Suggested fix: read both again after the build, and stop when they differ.

### [minor] m4. A setting that does nothing is reported as a variant
- Where: `tools/package.sh:88` and `:102`
- Failing scenario, tried: `hello HELLO_VARIENT=1` (a typing error) gives the normal program with `variant: HELLO_VARIENT=1`. By its Makefile (`:18`),
  `BREAKOUT_PROFILE=yes` is the normal build too. Only the title line shows it.
- Suggested fix: accept only the variants that `docs/toolchain.md` lists, written exactly so, or stop when the setting's name is not in the program's Makefile.

### [minor] m5. The test does not notice some faults in the script
- Where: `tests/tools/package_test.sh:73`, `:167`
- Failing scenario: these planted faults passed the cases nearest to them (table below), and I saw no other case that would find them:
  - the settings are not passed to `docker run`: on the Mac every variant would be the normal program. Neither this test nor the ticket's `checks.sh` runs the docker half;
  - the row is written before the packages are in place, or the packages stay when the row cannot be written: no case fails after the second look at the number;
  - the SHA-256 is of another file: only its form is checked;
  - new files that git does not know do not count as changes; the `.gnpdrm.pkg` is a plain copy of the `.pkg`; the signal traps are gone.
- The script itself is right in all of these; I tried the docker half, a failing `mv` and `TERM` by hand.
- Suggested fix: a stand-in for `docker` that records its arguments, a failing `mv` for the table, and a comparison of the SHA-256. The rest is optional.

### [minor] m6. `package_test.sh` does not follow 046's rule for the number of jobs
- Where: `tests/tools/package_test.sh:6`, `:13`
- Failing scenario: 046's `tests/tools/run.sh` and `tools/checks.sh` set `TEST_JOBS=1`, so that the tools' tests take no processors from the emulator tests beside them.
  This test reads `PACKAGE_TEST_JOBS` and runs 4 cases at once, each with `make -j3`. The emulator tests may then meet their time limit.
- Suggested fix: read `TEST_JOBS` instead.

### [nit] Small things
- `docs/input.md:124`, `docs/basics3d.md:161`, `docs/split.md:174` and `docs/sprites-and-text.md:162` have owner's checklists and do not name `tools/package.sh`.
- `tests/tools/package_test.sh:3` says "about a minute". It is over two.
- `tools/package.sh:195`: when `PACKAGE_OUT` is `deep/er/out` and the end fails, `deep/er` stays (tried). It is empty.
- `tools/package.sh:143` and `:196`: the names of the container and of the part folder hold only the process number. If one were there already, the clean-up would remove it.
  I could not make this happen; set the variable only after the thing is made.
- `tools/package.sh:187` mounts the SDK's volume writable. 046 mounts it read-only.

## Planted faults in `package.sh`
22 faults, each tried with the one to three cases nearest to it, not with all 24.

| Result | Faults |
|---|---|
| Caught (14) | remote branches left out; local branches left out; last number instead of highest; the working tree's row ignored; no second look at the number; no lock; a failing `ls-tree`; a failing `show`; git's warning about a branch; `.gnpdrm.pkg`'s content id; any title; any title for a variant; `VERSION` not compared; the environment reaches make |
| Not caught (7) | settings lost in `docker run`; row written first; packages not taken back; SHA-256 of another file; untracked files not counted; `.gnpdrm.pkg` a copy; no signal traps |
| Not caught, harmless there (1) | one build folder kept between runs: the changed source was built again |

## Tried and found right
- `TERM` during the build, in the container and on the Mac: exit 143, no package, no row, no lock, and docker's container is removed.
- After `kill -9` the next run stops and names the lock to remove.
- A `mv` that fails on the table: the packages are taken back.
- A clone with one branch gives 01.01 though the remote has 01.07. `git fetch` cannot help there; the docs could say so.

## Fit with 046
- `run.sh` will find and run `package_test.sh`: it exits 0 or 1, writes nothing in the repo, and needs only what the lanes container has. Only m6 does not fit.
- The ticket's `checks.sh` must be written again from 046's template: as it is, `tools/checks.sh` refuses it. Its own checks (the table, `make -j4 pkg`, the four hand-overs) go in
  `ticket_before` and `ticket_after`. `apps/versions.txt` is always allowed there.
- After the merge `base_sha` must be the new `main`, or 046's files count as outside the scope. The committed branches merge without a conflict.

## Size
The script is 215 lines and the test 243. That is much for "add 0.01", but I found no part to cut without losing a check that the plan asks for.
