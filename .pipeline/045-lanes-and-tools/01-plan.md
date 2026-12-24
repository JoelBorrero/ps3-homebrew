---
status: draft
ticket: 045
base_sha: 66555165bf43cfbecb5312ff765228111e960d6a
lanes: host, switch-host, big-endian, ps3-emulator, switch-ps3-emulator
round: 1
---
# 045: Package versions; dependable lanes

## Goal
**Part A**, merged first by itself: the owner can see which build of a program is installed. **Part B**: one committed script
runs a ticket's lanes and common checks, from any worktree, without repeating what already passed. No lane, check or build step reports success
because of a tool's mistake.

## Why (all reproduced on `base_sha`, on scratch copies)
- **Checks pass without git.** A worktree's `.git` names a folder outside the container, so every `git` command of `checks.sh` fails there.
  `cd "$(git ...)"` still succeeds, and four checks then pass on empty output: unchanged expected files, nothing written in the repo, no
  build output, scope.
- **`make -j pkg`** fails in a clean folder (3 of 3), as the backlog says. In a folder built before, it exits 0 and **keeps the old package**.
- `tools/ps3-emulator-lane.sh` and `tools/build-sample.sh` skip `ps3dev-env.sh` when `ppu-gcc` is on `PATH`: the build fails without `PSL1GHT`.
- `tools/big-endian-lane.sh`: no diff on `FAIL (output)`; a line with a PID when a signal ends a test (the host lane too); `BE_CFLAGS` is
  expanded as file names (`-DGLO*` became `-DGLOB=1`).
- An `.expected` file with no test beside it is ignored: a misspelt name turns a comparison off, and the test passes.
- `tools/rpcs3-run.sh`: after TERM the script ends and the emulator goes on.
- `tools/rpcs3-setup.sh`: two at once both say "installed", and one install lies inside the other.
- `tools/devkitpro-volume.sh`: when the last move fails, the old copy is already gone.

## Where the time goes
- 042's `checks.sh`, 5 processors, from its logs: five chains side by side, the longest sets the time. Its quickest run took 24 minutes (1432 s), its
  slowest 39 (2369 s): nearly the same work, on a busier machine.
- One run of the same 122 jobs from one queue, 6 processors, other agents working too: all passed, 1965 s, 10,300 s of processor time, 2.6 GB at the peak.

| Jobs | Number | Processor time | Share |
|---|---|---|---|
| PS3 emulator tests (11 switch, 3 others) | 14 | 6481 s | 63% |
| Packages | 3 | 1021 s | 10% |
| Big-endian, switch-host | 38, 13 | 932 s each | 9% each |
| Host | 53 | 843 s | 8% |
| `regenerate.sh` | 1 | 120 s | 1% |

- Compilers take most of it, not the tests. `sdlview_frames` built in 245 s (51 to generate its C, 128 for `guest.c` alone) and ran in RPCS3 for about 56.
- **What a queue gives is unproven**: 1965 s is slower than 1432, but the load differed. By 042's logs the five chains add up to 6521 s, so perfect
  sharing would save at most about 2 minutes of 24. The sure saving is not repeating a whole run: five of 042's
  runs are logged, one of them only because of a chance failure.

## Non-goals
- No test is removed, skipped or run less often, and no expected file, engine, translator or game code changes, but for the version line of part A.
- Left out, with the reason:
  - a compile cache between runs: the biggest saving left, but a wrong hit would let a lane pass. A ticket of its own, once 045's numbers are in;
  - `long double` in the big-endian lane (004): no test uses it; `tools/ps3dev-setup.sh` on a fresh image (002): the image has the SDK;
  - the lost count in `cthreads` (042): it is a test's fault, not a tool's, and another ticket's work;
  - `tools/fpcost.sh` (032), the reference pictures' tools (011, 012, 016, 025) and `switch-build.sh` with `:` in a path (005): no lane uses them.

## Part A: package versions
**Today**, checked: no Makefile sets a version, so every package says `APP_VER` and `VERSION` 01.00, the default in the SDK's `sfo.xml`. RPCS3 writes
title, id and version to its log at each install, and `APP_VER` at each start; its install dialog has the text "Overwrite current
installation with version". The owner's log shows 01.00 installed over 01.00. A higher over a lower one could not be tried headless: owner's check 1.

**One place**, `apps/versions.txt`, a row per program: name, version, APPID, fingerprint, title. All rows start at 01.00, with `-` as the fingerprint.
**`apps/version.mk`**, included by every app's Makefile and by `xlat_cthreads`, reads the row, stops on a missing row or one not like `01.02`, writes the
`sfo.xml` with both fields for the SDK's `SFOXML` setting, and defines `APP_VERSION`. The program prints `<program>: version 01.02` at its
start and flushes it. Test builds do
not print it, so no expected file changes. `main.o` depends on `versions.txt`. Tried on `apps/hello`: the package has
01.01, then 01.02; headless RPCS3 prints the line and logs `APP_VER=01.02`.
**`tools/package.sh <program>`** builds in one fixed folder, unpacks the `.pkg` with the SDK's `pkg -x`, reads `PARAM.SFO` with `sfo -l`, and compares file
name, title, APPID, CONTENTID and version with the row, and the version line in the ELF. Then the fingerprint: SHA-256 of the ELF and of every packaged file but
`EBOOT.BIN`. If it differs from the row's, it fails: `starfall changed since 01.02; run tools/package.sh --raise starfall`. **`--raise`** adds 1
(01.99 to 02.00), builds, and writes the new version and fingerprint in the row.
- Why not the `.pkg` itself: signing adds random bytes, so two builds never match. The ELF does match when built twice in the same folder; in another
  folder a translated program's generated C differs. A comment changes nothing; a new compiler or SDK does, and rightly.
- Only programs handed to the owner in a ticket are checked (`HANDED` in its `checks.sh`), so a change in shared code never asks for a new version of every program. Two
  branches that raise the same program conflict in its row, which is wanted.
- `AGENTS.md` says: each build handed to the owner is made with `--raise`, keeps file name, title, APPID and CONTENTID, and its version is in the report.

## Part B: design
**`tools/checks.sh <NNN-slug>`**, inside the lanes container. It reads `base_sha` and `lanes:` from the plan, then:
1. Stops with exit 2 unless git works, `base_sha` is an ancestor of `HEAD`, the word list has a line, and the ticket sets its scope. Each `git` command's
   exit code is checked: empty output from a failed command is a failure, never "nothing changed".
2. Runs the tools' own tests (below).
3. Puts every test of the lanes, `regenerate.sh` and the ticket's packages in **one queue**, slowest first, one lane call per test, with as many at once
   as the container has processors. Each job has its own `TMPDIR`, log, exit code and time. In the queue `HOST_TIMEOUT` is 60.
4. Counts from the disk, not from the logs: every test found must have exactly one job, with exit 0, its own `PASS` line and `1 passed, 0 failed`. A
   job without an exit code failed. For `ps3-emulator` a ticket may name a subset, as 041 and 042 did; the summary then says `3 of 12`.
5. Checks unchanged expected and generated files, `regenerate.sh`'s output, packages, nothing written in the repo, private words, email addresses,
   build outputs and scope. Prints the ten slowest jobs, one line per lane, and `ALL CHECKS PASSED` or `CHECKS FAILED`.

**A ticket's `checks.sh`** becomes a short file that `tools/checks.sh` reads: `SCOPE`, `CHANGED_EXPECTED`, `PS3_TESTS`, `PACKAGES` (only built), `HANDED` (built and
checked by `tools/package.sh`) and two
functions, `ticket_before` and `ticket_after`, for its own checks. A template goes in `.pipeline/templates/`.

**`tools/lanes-container.sh [--whole] <command>`**, on the Mac (bash 3.2), replaces the `docker run` line each agent writes by hand. It mounts the worktree
at `/src`, the shared `.git` read-only at its own path, both toolchain volumes read-only, and the word list named by `PRIVATE_WORDS`. `--whole` gives 6
processors and holds the shared lock; otherwise 3. The lock is a folder with the ticket and container in it; it goes when the run ends, also after
INT or TERM, which stop the container too. A lock whose container is gone is reported, never removed.

**The faults above**: `pkg` waits for the program, then runs `make` in `build/`, which knows what depends on what (part A, since it changes the same rule; tried on
`apps/hello` in a clean and in a changed folder). The two
scripts always source `ps3dev-env.sh`. A lane run without arguments fails on an `.expected` file with no test. `rpcs3-run.sh` passes TERM and INT to
RPCS3's process group and waits. `rpcs3-setup.sh` uses `mv -T`, and the one that comes second checks the stamp. `devkitpro-volume.sh` moves
the old copy aside, moves the new one in, then deletes; a failed move puts the old one back.
**`tools/checks.sh <slug> --again <log folder>`** runs only the jobs that failed or did not finish, and all the common checks. It refuses unless the hash of every file in the
repo (tracked and new), the word list and both toolchains' marks are those of the first run. The summary names what failed the first time, so a chance failure stays visible.
**Time limits stay as they are**, `generate.sh`'s 120 s included. It was not exceeded in any run here (`xlat_starfall_boss`, the slowest, took 181 s in all).
A timeout says so, and the job is run again alone with `--again`. On the busy machine `hello_frames` and `basics3d_frames` hit 60 s; alone they pass.

## How the tools are tested
`bash tests/tools/run.sh`, about a minute, no network, no real SDK: each case runs a tool with small fakes on `PATH` (compiler, QEMU, RPCS3, `curl`,
`docker`) in a temporary repo, and **plants a fault that must be reported**. `TOOLS=<folder>` picks the tools to test, so the same cases run against
`base_sha`'s.

## Acceptance criteria (testable)
Part A
- [ ] Every package made from `apps/` and `xlat_cthreads` has its row's version in both fields; file names, titles, APPIDs and CONTENTIDs are `base_sha`'s.
- [ ] `tools/package.sh`, on a copy of the repo: passes twice in a row; passes after a changed comment; fails after a changed string, title, APPID or
      packaged file; passes after `--raise`. A row that is missing, `1.2` or lower than `base_sha`'s fails.
- [ ] Headless RPCS3, started on the unpacked package, prints the version line of the normal `hello` and logs the new `APP_VER`. No expected file changes.
- [ ] `starfall`, `breakout` and `sdlcolours`, whose checks are open since 042, are handed over as 01.01.
- [ ] `make -j4 pkg` in a clean folder makes both packages for every app and `xlat_cthreads`; after a source change the package has the new program.

Part B
- [ ] `tests/tools/run.sh` passes. With `base_sha`'s tools, every case for a fault listed under "Why" fails; the report shows both runs.
- [ ] For each lane: a wrong output, a non-zero exit, a signal, a timeout, a failed build, a failed `generate.sh`, a missing test and a lone
      `.expected` file each give `FAIL` and a non-zero exit. Two runs with a signal print the same text. The big-endian lane shows the diff.
- [ ] `tools/checks.sh`, in a small fake repo with fake lanes, ends `CHECKS FAILED` or exit 2, and names the reason, for each of: no git; a wrong
      `base_sha`; no word list; no scope; a failed test; a job killed before its exit code; a lane that prints `PASS` and exits 1; one that exits 0
      without `PASS`; a test on the disk with no job; a changed expected file; a file outside the scope; a file written in the repo; a planted word;
      an email address; a build output. With none of them it ends `ALL CHECKS PASSED`.
- [ ] After TERM to `rpcs3-run.sh` no RPCS3 process and no run folder is left. Two setups at once leave one whole install. A failed move
      in `devkitpro-volume.sh` leaves the old copy usable.
- [ ] `tools/lanes-container.sh` works from a worktree and from the main checkout; two `--whole` runs at once take turns; stopping one frees the lock
      and leaves no container.
- [ ] `tools/checks.sh 045-lanes-and-tools` ends `ALL CHECKS PASSED`, with every test of the five lanes (the nine `ps3-emulator` tests that
      041 and 042 left out cost 1250 s of processor time, 12% more; a ticket may still leave them out, and the summary says so).
- [ ] Before and after on the same commit, the same processors, nothing else running: 042's side by side order and the queue, both times in the report.
      The queue is kept only if it is not slower; otherwise the five chains stay.
- [ ] `--again` runs only the failed job and names it; after any change to a file it refuses.
- [ ] `AGENTS.md`, `.pipeline/README.md` and the lane docs give the new commands; no doc keeps a `docker run` line for the lanes.

## Files in scope
- part A: new `apps/versions.txt`, `apps/version.mk`, `tools/package.sh`; `apps/*/Makefile`, `apps/*/source/main.c` (the version line), `xlat_cthreads`'s
  Makefile and main; `AGENTS.md`, `docs/toolchain.md`
- part B, new: `tools/checks.sh`, `tools/lanes-container.sh`, `tests/tools/`, `.pipeline/templates/checks.sh`
- `tools/{host-lane,big-endian-lane,ps3-emulator-lane,rpcs3-run,rpcs3-setup,devkitpro-volume,build-sample}.sh`
- `AGENTS.md`, `.pipeline/README.md`, `docs/{toolchain,cross-toolchains,rpcs3,switch-toolchain}.md`

## Steps
**A.** Table, `version.mk`, `pkg` rule, version lines; `tools/package.sh` with its planted faults; docs. Lanes, review, pull request, merge.
**B.** 1. `tests/tools/run.sh` with a case per fault, run on the old tools: they fail. 2. The lane and setup fixes. 3. `tools/checks.sh` and its
planted faults. 4. `tools/lanes-container.sh`. 5. Docs, template, this ticket's `checks.sh`. 6. The two timed runs.

## Edge cases
- Git in the container: the folder belongs to another user (`safe.directory`), and a read-only `.git` cannot refresh its index (`GIT_OPTIONAL_LOCKS=0`).
- 4 GB for all containers: six jobs at once took 2.6 GB at the peak, so there is no room for a second whole run. A job
  killed for lack of memory exits 137, like a timeout: the lanes say `timeout or killed`.
- Files deleted by a ticket but not committed; names with spaces in the path of the repo; a PS3 test folder with a space (a clear message).
- `set -u` with empty lists in bash 3.2 on the Mac; no `flock`, `timeout` or `mv -T` there.
- An older ticket's `checks.sh` stays in git history and is not converted.

## Lanes and checks
`bash tools/lanes-container.sh --whole 'bash tools/checks.sh 045-lanes-and-tools'`, with `PRIVATE_WORDS` set, ends `ALL CHECKS PASSED`: host 53, switch-host 13,
big-endian 38, ps3-emulator 12, switch-ps3-emulator 11, 0 failed. A timeout on a busy machine is run again
alone. Those numbers are of `base_sha`; tests merged later add to them.
042's order is also run once with the fixed lanes, as a second opinion on the new script.

## Checks for the owner
1. In RPCS3, with 01.00 installed, install `starfall.pkg` 01.01: RPCS3 names version 01.01 and replaces the old one, the high score is still there, and the
   version shows in the game list. (042's open checks can be done with the same three packages.)
2. On a PS3 with HEN, when one is at hand: the same, and the version in the XMB's information screen.
