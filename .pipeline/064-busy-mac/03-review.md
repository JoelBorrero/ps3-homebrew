---
verdict: CHANGES_REQUESTED
round: 1
---
# Code review

`checks.sh` holds: I found no way to `ALL CHECKS PASSED` except by a second try with its line. But `ps3-emulator-lane.sh` offers that second try after three kinds of wrong output.
0 blockers, 1 major, 2 minors, 5 nits. All repairs are small.

## Lanes run again
In the lanes container with 3 processors, on the committed code.
- host: `HOST_TIMEOUT=60 bash tools/host-lane.sh <tests>`, all 72 in three parts side by side - 24, 24 and 24 passed, 0 failed.
- ps3-emulator: `PS3_TIMEOUT=300 bash tools/ps3-emulator-lane.sh tests/ps3-emulator/lane_selftest` - 1 passed, 0 failed, `time: 37 s of 300 s`.
- The tools' tests, side by side: `checks_test.sh` 37 passed, 345 s; `lanes_test.sh` 11 passed, 660 s; `small_tools_test.sh` 8 passed, 243 s; 0 failed.
- Not run: a test of `switch-ps3-emulator`, `switch-host` or `big-endian` by itself. `lanes_test.sh` runs one in every lane.

## Plan conformance
- Acceptance criteria met: 1, 2, 4, 5, 6, 7, 8. Missed: 3, see the major.
- Out-of-scope changes: none. No limit is longer, no test is skipped.
- Owner's checks: none.

## Findings
### [major] Wrong output gets a second try when it differs only by the last newline
- Where: `tools/ps3-emulator-lane.sh:80` and `:81`
- Failing scenario: the lane drops the last byte of the output so far, always, because the run script may have added it. A newline that the guest wrote itself is dropped too.
  Run with a stand-in for RPCS3 and the expected output `one 12`, `two`. Each guest loops after its output:

  | The guest wrote | The lane says | Right |
  |---|---|---|
  | `one 1` and a newline: a complete, wrong line | `time limit: RPCS3 3 s, 0 of 2 lines` | `(output)` |
  | only an empty line | `time limit: RPCS3 3 s, 0 of 2 lines` | `(output)` |
  | the whole output and one empty line more | `time limit: RPCS3 3 s, 2 of 2 lines` | `(output)` |

  Real files have such lines: `capture_frames.expected` ends with `frames 889`, so `frames 88` and then a hang is taken for a slow run. If it comes only now and then, the run ends `ALL CHECKS PASSED`, with a line that
  says time ran out. Criterion 3 and the ticket's rule say that a wrong result is never tried again. The plan's edge case ("the last byte does not count") allowed this, so the plan needs the same correction.
- Suggested fix: `tools/rpcs3-run.sh:151` knows whether it added the newline. Let it say so in a line after `--- end TTY ---`, and let the lane drop the last byte only then. Add the three guests to `case_emulator_limit`.

### [minor] The open hang: TERM just before `wait` blocks is seen only when the emulator ends
- Where: `tools/rpcs3-run.sh:142`. Old, not new with this ticket.
- Failing scenario: bash looks for signals, and then calls `waitpid`. A TERM between the two only sets a mark, and the trap runs when `waitpid` returns. That is after the limit, with exit 143 and the emulator alive until then: what the report saw.
  Shown with a small library under bash that sends TERM at one chosen library call after the start of the emulator, each call in turn, with a limit of 7 s:

  | TERM at | Old script | New script | New script with the repair below |
  |---|---|---|---|
  | calls 1 to 29 of the script | ends at once | ends at once | ends at once |
  | calls 30 to 33, the last one right before `waitpid` | waits for the limit, 143 | the same | ends at once |
  | each of the 49 calls of the copy, before it becomes `env` | no hang | no hang | - |

  - **What is not proven:** that this was the one run in 423. In the step "TERM right after the start" the script sends the signal to itself, before `wait`. Such a signal was never late here (0 of 300,000). If the
    author's loop sent TERM only that way, its cause is still unknown. I did not see a hang in 799 runs of that step, nor in 269 runs with a TERM from outside at a random moment.
  - The copy of bash, KILL before the process group exists, and the new inner bash: I found no order of events there that loses the signal.
- Suggested fix: one line before the `wait`, tried with TERM at 74 calls and with an emulator that exits 9 (the code still arrives):
  `while kill -0 "$!" 2> /dev/null; do sleep 0.2; done`. `sleep 1` costs less, and a test then ends up to a second later.

### [minor] A stand-in in the new tests can wait for ever
- Where: `tests/tools/lanes_test.sh:80`
- Failing scenario: `until test -e "$READY"` ends only when the program has started. With a wrong path to `generate.sh` planted in the host lane, the case `generate_limit` was still waiting when I stopped it after 40 s. With the repair below it fails at once. `lanes_test.sh`, `run.sh` and `checks.sh` have no limit for it, so a later fault in a lane
  stops a complete run instead of making it red.
- Suggested fix: leave the loop when `timeout` has ended: `until test -e "$READY" || ! kill -0 "$!" 2> /dev/null; do ...`

### [nit] No test notices two faults in `checks.sh`
- Where: `tools/checks.sh:394` and `:405`. Without `test "$failures" = 0 || lost=...`, or without the `rm -rf` of the first try's folder, all cases that should see it pass. Both lines are right today. The first only saves time, since the run is red anyway.

### [nit] The host lane's mark depends on the language
- Where: `tools/host-lane.sh:58`. `rpcs3-run.sh` sets `LC_ALL`, the host lane does not. In another language the line `time limit:` is missing. The job stays red, and the container has no other language.

### [nit] A TERM to `checks.sh` waits for the second try
- Where: `tools/checks.sh:406`. It ended with 143 and `CHECKS FAILED`, but only after the job (6 s in my trial, up to 14 minutes for a real one). The queue has always done the same.

### [nit] The report says that no test fails for certain without the repair of the flaky case
- Where: `02-impl-report.md`, "The flaky case". True, and the numbers below support the repair. A sentence in the summary should keep it.

### [nit] `docs/rpcs3.md` must follow the major
- Where: `docs/rpcs3.md:95`. "If it is not the start of the expected file, the reason is `output`" is not true today for the three guests above.

## The repair of the flaky case
The cause is shown and the repair is the right one. The step "TERM right after the start", old and new side by side, six at a time:

| | Runs | "No record of process" | Hangs, processes or folders left |
|---|---|---|---|
| old | 401 | 30 | 0 |
| new | 398 | 0 | 0 |

With TERM at each library call of the copy, the message came at 5 of 49 places with the old script and at none with the new one. HUP, INT and TERM with `RPCS3_KEEP=1`, six runs each: the right exit code, the folder kept, no process left.

## Planted faults
| Fault | Result |
|---|---|
| The second try's own shell is killed | red, `exit 137` |
| The second try writes in the repo | red, and its line is still there |
| A test named `xlat 'q $x` runs out of time | tried again with the right command, passed |
| A test of the base is missing, and a limit ran out elsewhere | `not tried again: ... something else has failed` |
| TERM during a second try | `CHECKS FAILED`, exit 143 |
| `checks.sh`: no look at the `FAIL` line | caught by `no_second_try_*` |
| `checks.sh`: no look at earlier failures; the first try's folder kept | not caught, see the nit |
| Guest: a NUL byte; more than the expected output; no last newline | `(output)`; `(output)`; `(timeout)` without the mark. Right |
| Guest: the three of the major | **wrong**, and no test has them |

## Read and found right
- `generate.sh` and its children get no descriptor of `timeout`'s file, and their output is indented in the log. So they cannot write the mark in the second line.
- A stale `.rc`, `.log` or `.seconds` cannot count: all three are moved away before the second try, and a missing `.rc` is red. Empty arrays are safe with `set -u`.
- `crashed` is looked for only when the limit ran out. So no test that passes today can change, and a fatal line only makes the result stricter.
- A limit in `big-endian`, in `ps3-emulator` or of a host program stays red.
- `AGENTS.md` is true, short and enough for the next ticket.

## Outside this ticket
`tools/lanes-container.sh` has both faults, by reading only: a copy that gets the signal runs `clean` (`:98`) and can remove the run's folder, and a signal just before `wait` (`:134`) is seen only when the container ends. It is not one line, since
the Mac's bash 3.2 has no `$BASHPID`. A line for the backlog.

## Still open
- The complete run of `tools/checks.sh 064-busy-mac`, after this review. It does not block the verdict.
- Whether the one hang in 423 runs was the order of events shown above.
