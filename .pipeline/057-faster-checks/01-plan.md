---
status: approved
ticket: 057
base_sha: a4e30fadef205b59918e6d3f8882e9bbb39f6498
lanes: host, ps3-emulator
round: 1
---
# 057: Faster complete runs, and packages checked as they are made

## Goal
A complete run with few lanes ends 2 to 5 minutes sooner and checks as much as before. The packages it checks are built by the same code that builds
the owner's.

## Evidence
Measured, from the logs of the last runs (`*.seconds` and file times). A job's seconds are wall time beside five other jobs.

| Run | Whole run | Queue | `tests-tools` | Alone at the end | All jobs' seconds / 6 | After the queue |
|---|---|---|---|---|---|---|
| 053, all lanes | 2,679 s | 2,570 s | 1,475 s | 22 s (`package/capture`) | 2,534 s | 107 s |
| 054, few lanes | 852 s | 843 s | 829 s | 336 s (`tests-tools`) | 533 s | 5 s |
| 055, few lanes | 1,260 s | 1,093 s | 1,089 s | 373 s (`tests-tools`) | 765 s | 167 s |

- **Few lanes:** the run waits for `tests-tools` while five processors have nothing to do.
- **All lanes:** six jobs run until the last 2 minutes. No order can save more than 36 s in 053.
- **After the queue** comes nearly only the ticket's own `ticket_after`: 100 s in 053, 163 s in 055.
- **The cases compute, they do not wait** (measured in a small container): `small_tools_test.sh` 61 s, 59 s of them processor time;
  `lanes_test.sh`'s longest case 312 s of processor time in 203 s. `lanes_test.sh` and
  `package_test.sh` side by side used 1,023 s of processor time in 345 s on 3 processors, so nearly all there is.
- **The estimate:** a small simulation of the queue gives today's times within 2% (2,566, 829 and 1,089 s). With one job a file:

| Run | Queue now | Estimate | Estimate if the tools' tests get 30% slower | The run gains |
|---|---|---|---|---|
| 053 | 2,570 s | 2,554 s | 2,618 s | nothing |
| 054 | 843 s | 543 s | 585 s | 4 to 5 minutes of 14 |
| 055 | 1,093 s | 778 s | 830 s | 4 to 5 minutes of 21 |

047, 049 and 052 would gain 2 to 3 minutes, 048 and 051 nothing: five of the last eight runs end sooner. How `lanes_test.sh` and `package_test.sh`
share the time in those runs is taken from that measurement (about 3 to 7).

## Decisions
1. **One job for each file of `tests/tools`**, first in the queue. Not one for each case: in the simulation half of `package_test.sh` changes no run by more than 15 s.
2. **`TEST_JOBS=1` and six jobs at once stay.** So never more jobs run beside an emulator than today.
3. **No new order** of the other jobs: longest first would save 053 about 30 s and needs a list of times that gets old.
4. **Packages are built by `tools/package.sh --build`**, not by a copy of its command. It has the same `-j3`, clean environment, link to the repo and checks. This part gives
   no version, takes no lock and calls no git. It replaces 046's rule that `checks.sh` never calls `tools/package.sh`; 046's plan names no reason for it.
   Measured: with 053's old `generate.sh` it fails after 43 s with `-j3 forced in submake`, the fault that 053's complete run did not see. Kart Racer's ELF is byte for
   byte the one of plain `make pkg`, in 73 s against 109 s (both at the same time).
5. Each package is still built once, with version 01.00. All of today's checks of it stay.

## Non-goals
- No cache between runs, no "only the failed jobs", no looser time limit, no dropped case, no change in a lane script.
- `ticket_after` stays as it is. A setting like `PS3_TESTS` for the lane switch-ps3-emulator would have put 055's one extra test in the queue: for the backlog.
- **`xlat_capture` with `xlat_capture_match`: later, if at all.** They took 235 and 221 s of a job in 053, so one build saves at most 221 / 6 = 37 s of a run with all
  lanes, not the 100 s of the backlog. The rule that `xlat_<n>.expected` equals `<n>_frames.expected` must keep `xlat_capture.expected` as it is. One program that
  plays both scripts, each in its own process (the runtime has global state), would need an expected file for each script. After 056.

## Acceptance criteria (testable)
- [ ] The queue has one job `tests-tools/<file>` for each `tests/tools/*_test.sh` on the disk. The log of each says `=== <file>` and ends `tools tests: 1 passed, 0 failed`.
- [ ] A file that `run.sh` leaves out, that fails, that is killed or that has no such last line fails the run, and the failure names the file. No file at all is a failure.
- [ ] At the end the files on the disk are the truth, not the queue: a tools' test without a job that passed fails the run (M1). So does a program of `PACKAGES`, and a
  missing `regenerate`. The end says `tools tests: 4 passed (4 on the disk)`.
- [ ] A test file that prints no `<name> test: <n> passed, 0 failed` before the last line, such as an empty one, fails.
- [ ] `bash tests/tools/run.sh` without arguments runs every file, as today. With names it runs those. An unknown name is a failure.
- [ ] A package whose build fails only under `make -j` fails the run, and `package_test.sh` fails when `package.sh` loses its `-j3` (m1). With 053's old `generate.sh` planted, `package/capture` fails.
- [ ] `checks.sh` holds no `make ... pkg` of its own. `$PACKAGE_DIR/<program>/` holds what it holds today: the `.self`, both packages, `build/pkg` and `build/gen`.
- [ ] "To run it alone" prints a command that works for a tools' test and for a package.
- [ ] All cases of today's four test files are there and pass. No case lost a check.
- [ ] The ticket's own run ends ALL CHECKS PASSED. The report has the queue's time and how long the last job ran alone, next to 054's. These times are for
  reading: no check depends on them.

## Files in scope
- `tools/checks.sh` - the jobs of the tools' tests and their results; the package job.
- `tools/package.sh` - `--build --keep <folder>`: after a good build, the build folder is moved there. It refuses a folder that is there (m4), and prints all of
  `make.log`, also after a failure (m3). Nothing else changes.
- `tests/tools/run.sh` - file names as arguments.
- `tests/tools/checks_test.sh`, `tests/tools/package_test.sh` - the cases below.
- `.pipeline/templates/checks.sh` - one line: `$PACKAGE_DIR` is for reading only, a kept folder cannot be built again (m5).
- `AGENTS.md`, `docs/toolchain.md` - only lines that name the old job or command, and that an agent may run the printed `--build` command.

## Steps
1. Keep the base's `checks.sh` in a scratch folder for step 5.
2. `run.sh`: with arguments, only those files.
3. `checks.sh`: the queue takes `tests-tools/<file>` from the disk. The result check is today's, for one file. An empty list is `bad`.
   After the results it goes through the disk and `PACKAGES` again (M1).
4. `package.sh --keep` and `checks.sh`: the main shell writes each job's command into a file of the work folder, a package's with its APPID and title. The job runs that
   file, and "to run it alone" prints the same text, which names no path of the work folder. A missing command is a failure. The results folder of `--build` is
   `$PACKAGE_DIR/<program>.results`, beside the kept folder (m4). `program_makefile` goes. The jobs' folder names stay flat (`/` becomes `.`).
5. Tests, each also run against the base's script, where the ones marked * must fail:
   - `checks_test.sh`: a tools' test that fails, one that is killed*, one that `run.sh` leaves out, one for which it runs another file (m2), an
     empty one, one that is not in the queue (M1), none on the disk; the failure names the file*. The fake repo gets
     a stand-in for `package.sh` that takes the same arguments and runs `make -j3 pkg`. The eleven package faults stay, and a twelfth fails only under `-j`*.
   - `package_test.sh`: `--keep` holds the program's files after a good build, and is not there after a failed one*. A build that fails
     only under `-j` (m1).
6. Faults to plant by hand in the new `checks.sh`, each of which must fail `checks_test.sh`: skip one file of the queue; ignore a job's exit code; do not look at the
   last line; do not look at the `===` line; do not go through the disk at the end; one package's command for
   all packages. In `package.sh`: `make pkg` without `-j3`.
7. Run the four files at the same time in a small container, and write down the time and the memory.

## Edge cases
- Names go through `xargs -0` and a file name with `/` replaced: a test file with a space or a quote in its name still gets its own log.
- The four files run at the same time now. Each has its own temporary folder; `/dev/shm` and `/var/tmp` are used with random names only. Step 7 proves it.
- **Memory:** measured: `lanes_test.sh` and `package_test.sh` together peak at 828 MB, `small_tools_test.sh` at about 40 MB; kart with and without `-j3` and Capture's
  first part, all together, at 384 MB; Capture with `-j3` at 403 MB, nearly all of it one compiler on one large file. 046 measured 2.6 of 3.9 GB for six jobs.
  Estimate for the new first minutes: the four files and two emulator jobs, about 2 GB.
- **Time limits:** a package job now has up to three compilers at once, so the jobs beside it get less. The limits near emulators are the 300 s of a program's
  run; the largest whole emulator job in 054 and 055 was 254 s, build included. It has happened: in 046 `saves_disk` and
  `lane_selftest` met the limit with three cases of the tools' tests at once, hence `TEST_JOBS=1`. In 053 `starfall_frames` ran beside two package builds.
  The report says how close each emulator job came. If one comes near its limit, the package jobs get fewer compilers. The limit stays.
  `starfall_frames` beside two `-j3` packages stays open, for the next ticket that runs its lane.
- `package.sh` builds in `/var/tmp`, where the work folder is, so `--keep` is a rename and takes no second copy.

## Lanes and checks
- host, ps3-emulator: `PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh 057-faster-checks'` ends ALL CHECKS PASSED. `PACKAGES`: `hello`, `kart`
  and `capture`. Capture is the program that failed under `-j`, and the largest.
  `PS3_TESTS`: `kart_frames`, `kart_packs_frames` and `kart_rivals_frames`, which run beside the tools' tests and the packages (M2).
- The complete run is made once, after the code review, with `main` merged in.
- The other lanes are not run: their jobs' commands and scripts do not change, and `lanes_test.sh` runs all five.

## Checks for the owner
none
