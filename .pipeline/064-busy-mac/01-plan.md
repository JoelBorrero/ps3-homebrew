---
status: draft
ticket: 064
base_sha: fb9c35be57718f8da9795bc58b9d72c9f5639b15
lanes: host, ps3-emulator
round: 1
---
# 064: Complete runs that survive a busy Mac

## Goal
A job that failed only because a limit ran out gets one second try, alone, at the end of the same run, with the same limit. The log names it.
The case `rpcs3_run` of `small_tools_test.sh`, which fails by chance, gets a repair in the tool.

## Non-goals
- No longer limit, no skipped test, no second try after a wrong result, a crash, a failed build or a killed job.
- No second try for the tools' tests, `regenerate` and packages: their logs cannot show for sure that only a limit ran out.
- No waiting for a quiet Mac, no limits in processor time, no fewer jobs, no run that goes on later. See "What was compared".

## What the data say
From the logs of six runs of 061 and 062, and their minute logs.

| Run | Limits that ran out | Other failures | With this ticket | Second tries, from the runs alone afterwards |
|---|---|---|---|---|
| 061, 1st | 7 | `small_tools_test.sh` | saved, if the flaky case is repaired too | 57 min |
| 061, 2nd | 10 | `lanes_test.sh`, a limit inside a tools' test | **not saved** | none: see criterion 4 |
| 061, 3rd | 6 | none | saved, if all pass alone | not timed alone as a set |
| 061, 4th | 0 | none | was green | none |
| 062, 1st | 1 | none | saved | 2 min |
| 062, 2nd | 5 | `small_tools_test.sh` | saved, if the flaky case is repaired too | 12 min |

- So four of the five failed runs, and two of these four need both repairs. "Saved" rests on the jobs having passed alone, not on a trial.
- 18 of the 29 limits were the 120 s of `generate.sh`, 11 the 300 s of RPCS3. None was the limit of a host program.
- **The load does not tell a good time from a bad one.** 061's green run went through a load of 687. In 062's second run four jobs failed at a load of
  20 to 23. Our own six jobs make 8 to 16, with at most one tester beside them.

## What was compared
| Proposal | Decision |
|---|---|
| One second try, alone | **Taken.** |
| Start no job while the Mac is slow | Left out. The load is no measure (above). A timed piece of work inside the container also feels our own six jobs, and its threshold would be a guess: not measured. With four testers for an hour the run would only stand still. |
| Limits in processor time | Left out. A program that waits for ever uses none, so it needs a longer wall limit as well. RPCS3's threads add up, and a spinning one looks like work. |
| Fewer jobs at once | Left out. 061's green run, replayed by a small model: 47 min with six; 46 to 55 with five; 45 to 67 with four. Nothing shows that it would have saved a run. |
| Go on with a stopped run | Left out. It mixes results of two moments, and must prove that commit, tools, image and volumes are the same. |

## Acceptance criteria (testable)
1. [ ] **A limit is known for sure.** `timeout -v` says itself that it sent the signal. The lanes keep this message apart from the program's output, and
   only with it and exit 124 or 137 do they call it a limit. A program that exits with 124 or 137 by itself is `(exit <n>)`.
2. [ ] The lane then prints, as the line after `FAIL <test> (timeout)` or `(generate)`: `time limit: <what> <seconds> s`. `checks.sh` reads it only there,
   with exit 1 and the lane's `0 passed, 1 failed` at the end. The same text in a program's output counts for nothing.
3. [ ] **A wrong result stays one.** When the limit ran out and the output so far is not the start of the expected file, the lane says `(output)`. When RPCS3's
   log shows that the guest crashed, it says so. Neither gets a second try.
4. [ ] Second tries start when the queue is empty, one after the other, with the same command. At most 8 in a run; with more, none starts and the run fails.
   None starts either when something else has failed: the run is lost already. The log says why.
5. [ ] A job that fails again, for any reason, fails the run. There is no third try.
6. [ ] Just before `ALL CHECKS PASSED`, one line for each: `passed on the second try, alone: <job> (first: <what> over <limit> s, <n> of <m> lines; alone: <s> s of <limit> s)`.
   The first try's log, exit code and seconds stay in `/logs/checks/first/`.
7. [ ] `rpcs3_run` passes unchanged. The report says whether the message of bash was made to show on purpose, with the counts before and after.
8. [ ] A run without a limit that ran out prints the same last lines as before.

## Files in scope
- `tools/checks.sh` - second tries, and the lines that name them
- `tools/host-lane.sh`, `tools/big-endian-lane.sh`, `tools/ps3-emulator-lane.sh` - the sure limit, the output so far, the seconds of a test that passed
- `tools/rpcs3-run.sh` - the sure limit, a crash, and the signals
- `tests/tools/checks_test.sh`, `tests/tools/lanes_test.sh`; `tests/tools/small_tools_test.sh` only for new cases
- `AGENTS.md` (Lanes), `docs/rpcs3.md`, `docs/cross-toolchains.md`

## Steps
1. **Try three things in a short container first,** and write the results in the report. If one is not as written here, stop and say so.
   - `timeout -v -k 5` prints its message for TERM and for KILL, and not when the program ends by itself.
   - What RPCS3 does when a guest writes to address 0: does it end, or stand still until the limit, and which line of `RPCS3.log` shows it?
   - The flaky case, see step 2.
2. **The flaky case.** Seen twice in six runs, both times in the step "TERM right after the start" (processes 2035 and 2020). Exit code and cleaning were right.
   Bash did not find the child it was waiting for, and the only child the trap at the exit starts is `rm`.
   - **The cause is not proven.** About 620 runs of a cut-down copy with the Mac's bash 3.2 did not show this message. When more TERMs came during the trap, that bash wrote another warning about its traps
     in 67 of 126 runs. So signals during a trap are a weak spot of bash, but this is no proof. The container has another bash.
   - Run the step in a loop in the container, for at most 10 minutes: alone, beside busy loops, and with other children that end during the trap.
   - Repair: the trap of a signal only notes the exit code and ends the emulator. The script then goes on in ordinary code, waits there, and exits. So `rm`
     is no longer started from inside the trap of a signal. The line that starts the emulator stays as it is: the test looks for it.
   - Do not hide the message with `2> /dev/null`, and do not change the case. If it never shows, make the repair all the same and call it unproven.
3. The lanes and `tools/rpcs3-run.sh`: criteria 1 to 3. A test that passes prints `time: <s> s of <limit> s`. A failed one does not: two runs must print the same text.
4. `tools/checks.sh`: criteria 4 to 6, between the queue and "The jobs' results". The second try writes the usual files, so all later checks stay as they are.
5. The tests, then the docs. `AGENTS.md` gets two sentences: a report copies every "second try" line, and a job named in two tickets gets a line in the backlog.

## Faults to plant
Each must make a test fail.
- **Lanes:** a program that exits 124, and one that kills itself (137); a `generate.sh` that prints the limit's text and exits 1; a wrong line and then an endless loop; a right
  start and then an endless loop (this one is a limit); a limit only reached with KILL. A `timeout` on `PATH` shortens the 120 s, so no test waits for them.
- **`rpcs3-run.sh`:** a stand-in that writes the crash line and sleeps; one that exits 124.
- **`checks.sh`,** with the fake lanes: a limit once, then a pass; a limit twice; a limit and then a wrong output; a limit beside a wrong result elsewhere; 8 and 9 limits; the mark in a
  program's output, in a tools' test and with exit 0; a job that was killed.
- **In `checks.sh` itself:** the second try started beside another job, with another limit, or a third time; the line that names it taken out.

## Edge cases
- A test without an expected file: its output so far cannot be judged. It gets a second try, and the line says "output not compared".
- RPCS3's script adds a newline to an unfinished last line, so the last byte does not count for the output so far.
- A host program's output may still be in its buffer when it is killed: an empty output is a right start, `0 of <m> lines`.
- `saves_disk` gets its folder on the memory disk in the second try too. Folders left by the first try are removed before.
- The seconds are only printed. They decide nothing.

## Risks
- **A program that hangs now and then can pass.** With one hang in three runs, a run fails today in 33 % of cases. With a second try it fails in 11 %, and in 22 % it
  passes with a line that names the test. A hang that always comes still fails. The line is the only guard: a quick second try after few lines means a hang, not a slow Mac.
- A ticket that makes a program slower can pass alone, near its limit. The line shows the seconds.
- A run can get an hour longer. A new run takes 50 to 105 minutes and may fail again.
- The repair of the flaky case may miss its cause.

## Lanes and checks
- host: all pass.
- ps3-emulator: `PS3_TESTS=(lane_selftest)`, passes. No package.
- By hand, in the lanes container: one test each of switch-host, big-endian and switch-ps3-emulator. `lanes_test.sh` also runs one in every lane.
- Complete run: `tools/checks.sh 064-busy-mac` ends `ALL CHECKS PASSED`. Expected 12 to 21 minutes on a quiet Mac: 057 and 055, with nearly the same jobs, took 12 and 21.

## Checks for the owner
none
