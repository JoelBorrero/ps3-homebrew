---
verdict: PLAN_CHANGES
round: 1
---
# 057: plan review

The design holds, and I would build it. Two things must change before the code: the end of the run must count the tools' tests from the disk and not from the queue, and the ticket's own run must
have emulator tests in it, since the plan's largest risk is there. 0 blockers, 2 majors, 5 minors, 7 nits.

"Measured" is mine, in one small container with 3 processors. "Prototype" is my own version of the plan's steps 2 to 5 (about 40 changed lines in the scripts), in my scratch folder.

## Is it worth it?
Yes, for both halves.
- **The numbers hold.** From the logs of 047 to 055 I get the same queue times, the same `ticket_after` times and the same estimates. The assumed split of `lanes_test.sh` and `package_test.sh` (3 to 7) does not matter:
  with 5 to 5 or 7 to 3, 052, 054 and 055 change by at most 4 s.
- **The package half could be the ticket alone.** It closes a real hole, and the time half does not depend on it. But both need the same complete run and the same review, and the time half is
  about 15 lines. Five of the last eight runs would have ended 2 to 5 minutes sooner. Splitting the ticket costs more than it saves.

## Checked and found right
- **The four files at the same time.** Measured twice, see the table at the end. No shared names: each file, the emulator's run folders and the fake repos use random names. `checks_test.sh` kills
  only the nearest `xargs` above it, which is its own. Nothing was left in the jobs' temporary folders, and the repo had no change from them.
- **`package.sh --build` against `make pkg`.** It reads neither `versions.txt` nor git, takes no lock, and does not write in the repo. A clean tree, the other worktrees and the output folder belong to the other half
  of the script. With `01.00` its `sfo.xml` has the same version as the SDK's. It checks more: it unpacks the package and reads version, APPID and title.
- **`--keep`.** Measured with `hello`: the `.self`, both packages and `build/pkg` are there. With a wrong APPID: exit 1 and no kept folder.
- **Odd names.** A space, a quote or a line end in a file name goes through `printf %q`, or the run fails. A file twice in the queue stops the run at `mkdir`.
- **A lost command.** If the file with a package's command is missing, the job runs nothing and exits 0. The checks of the package's files then fail, so it is caught.

## Major

### M1. A tools' test that never gets into the queue passes the run
Step 3, "The result check is today's, for one file", and the first two criteria. Today the end of the run counts `tests/tools/*_test.sh` on the disk, whatever the queue holds. In the plan the results come from the
list of jobs, so a file that is missing from the list is missing from the check too.
- **Failing scenario, measured:** the prototype with one file taken out of the queue. The run ends `ALL CHECKS PASSED`, `two_test.sh` never ran, and no line of the output says so. The case `green` passes too.
  The planted fault "skip one file" is seen only when the skipped file is one that a case makes fail. A later ticket that changes the queue has nothing else to stop it.
- **Change:** at the end, go through the files on the disk again. Each must have a job that passed, else `bad`. Print a line such as `tools tests: 4 passed (4 on the disk)`, and let the case `green` ask for it.
  Add to the second criterion: "a file without a job fails the run".

### M2. The ticket's own run never tries the risk that the plan names
"Lanes and checks" (`lanes: host`) and "Time limits". The risk is an emulator test that meets its 300 s because of the four tools' tests or the compilers of `-j3`.
- **The run has no `ps3-emulator` job.** So the first try is another ticket's complete run, of up to 45 minutes. The only emulators in the run are the two short programs of `lanes_test.sh`.
- **The evidence is from the wrong runs.** 254 s is the largest job of 054 and 055, which had no Switch lane. In 053 `starfall_frames` took 748 s, and `package/capture` and `package/starfall` ran beside its last 215 and 200 s,
  which is where the emulator runs. `capture_frames` needed about 146 of 300 s in the emulator (053's review), and 056 makes its script longer.
- **It has happened.** 046's report: with three cases of the tools' tests at once, on 3 processors, `saves_disk` and `lane_selftest` met the 300 s. That is why `TEST_JOBS=1` is there. The plan does not mention it.
- **Change:** `lanes: host, ps3-emulator`, with `PS3_TESTS=(kart_frames kart_packs_frames kart_rivals_frames)`. They start beside the tools' tests, and the packages come right after. In 054 the three took 672 s
  of jobs, so about 2 minutes of the run. Cite 046 and 053 in "Time limits", and let the report give each emulator job's seconds next to 054's.
- **Measured, with a harsher load than the real one** (round 2 below: five jobs on 3 processors, beside another agent's container): the two `nxhello_frames` of `lanes_test.sh` needed 229 and 235 of their 300 s. In round 1 they needed 79 s.
  They passed, and a real run has one processor a job. But it shows how fast the margin goes. A test that meets the limit fails the run; it cannot pass it. `starfall_frames` needed 84 s in the emulator, but only `package_test.sh` was still beside it then,
  so its time beside two `-j3` packages is still not known.

## Minors
- **m1. The case for `-j` proves only the stand-in.** Step 5: the fake `package.sh` runs `make -j3` itself, so the twelfth fault fails whatever the real script does. Failing scenario: `-j3` is lost in
  `tools/package.sh`. No case in `checks_test.sh` or `package_test.sh` fails. Measured: with `-j3` taken out of `package.sh`, `package_test.sh` has 32 passed, 0 failed. **Change:** one more case in `package_test.sh`: the `pkg` rule of the small repo fails when `MAKEFLAGS` has a `j`,
  and `package.sh` must say `the build failed`. Then the fourth fault of step 6, "`make pkg` without `-j3`", is one for `package.sh`. In the new `checks.sh` it cannot be planted.
- **m2. One planted fault is missing from step 6, and no case catches it.** Measured: without the check of the line `=== <file>`, all cases of the prototype that look at the tools' tests pass. Failing scenario: `run.sh` runs `one_test.sh` for every
  name, and `two_test.sh` counts as passed. **Change:** a case whose fake `run.sh` does that. The other faults of step 6 were caught (table below).
- **m3. A package's log loses most of its text.** `package.sh` prints the last 40 lines of `make` after a failure and nothing after a good build, and then deletes `make.log`. Failing scenario: under `-j3` two other compilers write
  after the first error, and the reason is gone with the container. **Change:** with `--keep`, print all of `make.log`, also after a failure. `checks.sh` already cuts what it shows to 60 lines.
- **m4. The plan does not say where the results folder of `--build` is.** It must exist before, and `$PACKAGE_DIR/<program>` must not: else `mv` puts the build inside it, and the run fails on missing files.
  **Change:** name a folder beside it, and let `--keep` refuse a folder that is there. The printed command must hold no path of the work folder, which is deleted at the end.
- **m5. The kept folder cannot be built again.** Measured: its `Makefile` includes a path in the deleted build folder, so `make -C "$PACKAGE_DIR/hello" pkg` stops with `No rule to make target`. Today that works. No ticket since 046 does it.
  **Change:** one line in `.pipeline/templates/checks.sh`, at `$PACKAGE_DIR`: for reading only.

## Nits
- `program_makefile` in `checks.sh` has no caller any more. Delete it, also from `export -f`.
- `LOGS/tests-tools.log` becomes one log for each file. 046's `checks.sh` read the old name; no open ticket does.
- `AGENTS.md`, "Packages for the owner", and the comment "It is not for people" in `package.sh` need a word: an agent may run the printed `--build` command, which gives no version.
- The comment above the queue ("one long job") and "2 to 4 minutes" in `package_test.sh` get old.
- An empty test file passes, today and after: `bash` on it exits 0. With one log a file, one more check would end that: the line before the last says `<name> test: <n> passed, 0 failed`. For the backlog if not here.
- 056's `ticket_after` builds the package once more under `-j3`. After both are merged, later tickets need not copy that.
- What could be left out: nothing large. Step 5's second run against the base's script is needed only for the cases marked *.

## Measured
The four files at the same time, today's versions with `TEST_JOBS=1`, on 3 processors, beside another agent's container with 3 more:

| Round | Load beside them | `small_tools` | `checks` | `lanes` | `package` | Peak memory |
|---|---|---|---|---|---|---|
| 1 | from about 6 minutes on: the planted faults below, two at a time | 140 s | 355 s | 472 s | 836 s | 898 MB |
| 2 | the lane's `starfall_frames`, build and run (1,099 s) | 207 s | 741 s | 897 s | 1,160 s | 1,563 MB |

All passed in both rounds: 8, 24, 9 and 32 cases. The times are from an overloaded container and say nothing about the gain. `package_test.sh` ended last both times, so it may be the job the others wait for.

Faults planted in the prototype's `checks.sh`, against its own cases:

| Fault | Caught by |
|---|---|
| The first or the last file is not in the queue | `jobs`, `tools_tests`, only because both fake files fail there; `green` passes (M1) |
| The exit code is ignored; a killed job is ignored | `jobs`, `tools_tests` |
| The last line is not looked at | `tools_tests` |
| The line `=== <file>` is not looked at | **nothing** (m2) |
| `run.sh` without a name; with the same name for all | `green`, `tools_tests` |
| One package's command for all packages | `packages` |
| No tools' test on the disk is accepted | `no_tools_tests` |
| The end of `xargs` is ignored | `queue_stops` |

## What stays open
- No complete run, as asked. How long the four files take with six jobs on 6 processors is still an estimate.
- I did not build Capture or Kart Racer again: the planner's times and memory for them are not repeated.
