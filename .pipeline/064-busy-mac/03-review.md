---
verdict: APPROVE
round: 2
---
# Code review

Round 2 looks only at the fixes of round 1. All accepted findings are repaired. 0 blockers, 0 majors, 0 minors, 1 nit. Round 1 is in git (`6d36b5c`).

**My round 1 finding on `wait` was wrong.** The implementer is right, and dropping the loop is right. See below.

## Lanes run again
In the lanes container with 3 processors, on the committed code.
- ps3-emulator: `PS3_TIMEOUT=300 bash tools/ps3-emulator-lane.sh tests/ps3-emulator/lane_selftest` - 1 passed, 0 failed, `time: 50 s of 300 s`.
- The tools' tests that the fixes touch: `lanes_test.sh generate_limit emulator_limit` - 2 passed, 0 failed, 50 s; `small_tools_test.sh rpcs3_run` - 1 passed, 0 failed.
- host: not run again as a whole. Round 1: all 72 passed. Since then only the line that starts `generate.sh` changed.

## Plan conformance
- Acceptance criteria met: all eight. Criterion 3 and the edge case now say how the newline counts, and the lane does the same.
- Out-of-scope changes: none.
- Owner's checks: none.

## The fixes
**The last newline: repaired.** A stand-in for RPCS3, expected output `one 12`, `two`; each guest loops after its output:

| The guest wrote | The lane says |
|---|---|
| The three of round 1: `one 1` and a newline; an empty line alone; the whole output and an empty line | `(output)` |
| `one 12` with a carriage return; `one 1` and the byte 0x80 | `(output)` |
| A zero byte alone, in a line, after a wrong line, or after a right line | `(output)` |
| The end marker and the new line `--- the last newline was added ---`, with and without a last newline | `(output)` |
| The new line alone; `one 1` and then both; `one 1` and then the end marker without a newline | `(output)` |
| More than the whole output | `(output)` |
| The whole output without its last newline | `(timeout)`, without the mark |
| Nothing | `time limit: ... 0 of 2 lines` |
| `one 1` without a newline | `time limit: ... 0 of 2 lines` |
| `one 12` and a newline | `time limit: ... 1 of 2 lines` |

All are right. A guest cannot make the lane drop a byte by writing the new line itself: only the line after the last end marker counts, and the run script writes that one.

**The stand-in's loop: repaired.** With a wrong path to `generate.sh` planted in the host lane, `generate_limit` fails after 11 s. In round 1 it waited without end.

**The language: repaired.** `timeout` gets `LC_ALL=C`. `generate.sh` sees what the caller had: not set, set but empty, and `de_DE.UTF-8` were each the same inside. Its one argument is unchanged.

**The docs** (`docs/rpcs3.md`) and the plan say what the scripts do.

## The signal before `wait`
Round 1 said that a TERM between bash's last look and `waitpid` is seen only when the emulator ends. I had no clock in that trial, and took calls 30 to 33 for calls before the wait. With a clock, a limit of 7 s, and the old and the new script:

| TERM at | Sent after the start of the emulator | The script ends |
|---|---|---|
| calls 24 to 29; 29 is right before the `waitpid` that blocks | 2 to 69 ms | 0.5 to 0.7 s after the start |
| calls 30 to 34 | 7.1 to 7.3 s | right after that |

So calls 30 and up come after the limit, as the implementer says. I also sent TERM from a timer, at random moments in the first 0.8 s and most of them in the first 60 ms, so not only at library calls: 83 runs of the new script and 82 of the old. None waited for the limit.
**I have no run in which the script waits although the signal came while the emulator lived.** The one hang in 423 runs stays without a known cause. The backlog is the right place.

The same correction holds for what round 1 said of `tools/lanes-container.sh:134`: that a signal just before its `wait` is lost has nothing to support it. What stays for the backlog there is only the copy that can run `clean`, by reading, not tried.

## Findings
### [nit] The triage's backlog line names both faults of `tools/lanes-container.sh`
- Where: `.pipeline/064-busy-mac/04-triage.md`, last row of the table. Only the first is left, see above.
- Suggested fix: name only the copy that runs `clean` in the backlog.

## Still open
- The complete run of `tools/checks.sh 064-busy-mac`. It does not block the verdict.
- The cause of the one hang in 423 runs.
