---
status: ready-for-review
round: 1
---
# Implementation report

A job of Switch code that failed only on the time limit of `generate.sh` or of RPCS3 is run once more, alone, at the end of the run. The flaky case has a proven cause and a repair.
No complete run was made, as asked: it comes after the review. No limit changed.

## Done (map to acceptance criteria)
- [x] 1. **A limit is known.** `timeout -vk` writes to a file where neither `generate.sh` nor RPCS3 can write. Without its message, exit 124 or 137 is no limit.
- [x] 2. **The line `time limit:`** comes right after `FAIL`. `checks.sh` reads it only in the second line, with exit 1 and the lane's last line, and never for `ps3-emulator`, `big-endian` or a host program.
- [x] 3. **A wrong result stays one.** Tried with real guests in RPCS3, see step 1: a crash is `(exit 4)`, a wrong line and then a loop is `(output)`. With stand-ins: the whole output and no end is `(timeout)` without the line.
- [x] 4. Second tries: alone, the same command, at most 8, none beside another failure, and none after the first that fails.
- [x] 5. No third try.
- [x] 6. A line for every job whose limit ran out, in every run. The first try is kept in `checks/first/`.
- [x] 7. `rpcs3_run` passes unchanged. The cause is proven, see "The flaky case".
- [x] 8. The last lines of a run without a limit are as before: `checks_test.sh`'s older cases pass unchanged.

## Step 1
GNU coreutils 9.4, bash 5.2.21.
- **`timeout -vk`** says `timeout: sending signal TERM to command '...'` at its limit (exit 124), and a second line for KILL (exit 137). It says nothing when a program exits 124 or kills itself.
  When a stranger sends it TERM it prints the same message, but ends with 143. So the lanes do not take that for a limit.
- **A guest that writes to address 0** stands still until the limit. `RPCS3.log` has `·F ... VM: Access violation writing location 0x0 (unmapped memory)`. The logs of the two looping guests that I kept have no `·F` line.
  `Missing Firmware` is in all three, but with the level `·A`, so it needs no exception.
- **A wrong line of a guest that then loops** reaches `TTY.log`, also without `fflush`. So the hole of M1 is not there in `switch-ps3-emulator`, for complete lines.
- Seen by the lane, with a limit of 60 s: the crash `FAIL guests/null (exit 4)`, the wrong line `FAIL guests/loop (output)`, and a right line and then a loop `time limit: RPCS3 60 s, 1 of 2 lines`.

## The flaky case
- **The cause.** Bash starts a program in a copy of itself. When TERM finds the copy before it has become `env`, the copy runs the script's trap at the exit: it prints "No record of process", and it also
  **removes the run folder**, which the script still uses. Shown by writing down who runs `rm`: in each run with the message the folder was removed twice, in each run without it once.
- **The plan's repair did not help** (the review's m3: the trap only notes the code, and the exit is ordinary code): the message came in 6 of 258 runs, and with the old script beside it in 3 of 258.
- **The repair:** the trap at the exit does nothing when it is not in the script's own process. It uses `[[ ]]`: with `[ ]` the message still came (34 of 240), because the copy's first plain command goes wrong.

| Loop, the step "TERM right after the start" | Before | After |
|---|---|---|
| side by side, 85 s | 8 of 67 | 0 of 136 (and 0 of 135 with the review's trap as well) |
| again with the final script, 110 s | 4 of 236 | 0 of 187 |

- **Not seen on purpose every time.** I found no way to make the copy meet the signal each time, so no test fails for certain without the repair. The case still fails only by chance without it.
- **A second, older and rarer fault is open.** In the last loop one run out of 423 ended only after its limit of 2,000 s. It exited with 143, but the script had waited for an emulator that lived on. The Mac did not sleep. I did not
  record which of the two scripts it was; by the number of runs (187 against 236) probably the new one. The code of the signals is the same in both. About 1,300 more runs with traces did not show it again, so the cause is not known.
  In the case `rpcs3_run` it would show as "the script goes on".

## Deviations from plan (and why)
- **The repair of the flaky case is another one,** since the loop showed that the planned one does not help. The traps of the signals are back as they were; one line changed. `01-plan.md` says so.
- **`rpcs3: crashed` with exit 4** is a new last line of `tools/rpcs3-run.sh`, only when the time ran out and the log has a fatal line.
- For `generate.sh` the line of a second try has only the seconds of the whole job: the host lane prints no time, as decided.

## Faults planted
One at a time in a copy of `tools/`, with the cases that should see it. 27 of 28 were caught.

| Planted in | Fault | Caught by |
|---|---|---|
| `host-lane.sh` | the exit code alone decides; the messages of `generate.sh` go to `timeout`'s file; its text becomes the mark; KILL is no limit | `generate_limit` |
| `rpcs3-run.sh` | the exit code alone decides; RPCS3's output goes to `timeout`'s file; no look for a fatal line; the line `·A` counts as a crash | `emulator_limit` |
| `ps3-emulator-lane.sh` | the whole output counts as slow; a wrong line counts as slow; the added newline counts | `emulator_limit` |
| `checks.sh` | tried again at once, beside other jobs; with a longer limit; the first try not kept | `second_try_passes` |
| `checks.sh` | the lines not printed | `second_try_passes`, `second_try_wrong` |
| `checks.sh` | a third try | `second_try_runs_out` |
| `checks.sh` | a failed second try counts as passed; goes on after one that failed | `second_try_wrong` |
| `checks.sh` | tried although something else failed | `second_try_after_failure` |
| `checks.sh` | nine allowed; only seven allowed | `nine_limits`; `eight_limits` |
| `checks.sh` | any exit code; no look at the last line; the mark in any line | `no_second_try_logs` |
| `checks.sh` | a host program; `ps3-emulator`; `big-endian` | `no_second_try_lanes` |
| `checks.sh` | the tools' tests too | **not caught.** It changes nothing: their logs begin and end with lines of `run.sh`, so they stay red all the same |

## Lanes run
In the lanes container with 3 processors, on the final code.
- tools' tests, side by side: `small_tools_test.sh` 8 passed, 0 failed, 102 s; `lanes_test.sh` 11 passed, 0 failed, 372 s; `checks_test.sh` 37 passed, 0 failed, 414 s.
- ps3-emulator: `PS3_TIMEOUT=300 bash tools/ps3-emulator-lane.sh tests/ps3-emulator/lane_selftest` - 1 passed, 0 failed, `time: 29 s of 300 s`.
- switch-ps3-emulator: `tests/switch-ps3-emulator/breakout_frames` - 1 passed, 0 failed, `time: 114 s of 300 s`.
- switch-host: `tests/switch-host/xlat_hydra` - 1 passed, 0 failed. big-endian: `tests/big-endian/xlat_calls` - 1 passed, 0 failed.
- host: all 72 tests with `HOST_TIMEOUT=60 bash tools/host-lane.sh <tests>`, in three parts side by side - 24, 24 and 24 passed, 0 failed.

## Known gaps / doubts
- **No complete run,** and no real job has had a second try yet. The fake lanes of `checks_test.sh` show the whole way; the real lanes show the lines they read.
- A game or a `generate.sh` that hangs now and then can still pass, with a line. `AGENTS.md` asks the report to explain it.
- A crash of a guest that writes no `·F` line would look like a slow run. Only a write to address 0 was tried.
- `tools/lanes-container.sh` also starts a program in the background and cleans in a trap. A signal right after the start could find its copy in the same way. Not tried, not in this ticket.

## Owner's checklist and results
none
