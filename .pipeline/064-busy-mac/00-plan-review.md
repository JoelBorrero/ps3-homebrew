---
verdict: PLAN_CHANGES
round: 1
---
# 064: plan review

The direction is right: one second try, alone, with the same limit, and a line that names it. But the second try is offered to more jobs than the data ask for, and among them are the
tests with threads. 0 blockers, 1 major, 7 minors, 6 nits. With M1 the ticket gets smaller, not larger.

"Measured" is mine, natively on the Mac with bash 3.2 and small C programs; Python stood in for `timeout`. Nothing ran in the container or in RPCS3: no container was allowed.

## Major

- **M1. A lost race between threads can pass, and wrong output can reach the second try.** Criteria 1 to 3, "Edge cases", "Risks". The plan gives a second try to every limit of every lane. All 29 limits
  in the six runs were `generate.sh` (18) or RPCS3 in `switch-ps3-emulator` (11). I counted them again in the logs. None was a host program.
  Failing scenarios, all measured with the comparison of criterion 3:

  | Program in the host lane | Cut off at the limit | The plan says |
  |---|---|---|
  | Two threads in a deadlock, as 031 and 043 could make | 0 of 2 lines | limit, second try |
  | Prints a wrong count, does not flush, then loops | 0 of 2 lines | limit, second try |
  | The same with `fflush` | 1 of 2 lines | `(output)`, red |
  | Prints everything right and never ends | 2 of 2 lines | limit, second try |
  | Calls `abort()` when TERM comes | exit 124, 1 of 2 lines | limit, second try |

  So "a wrong line and then an endless loop" is caught only when the program flushes. The lane's output is a file, so the C library keeps the line back. 18 host tests have no expected file at all.
  `xlat_cthreads` and `xlat_cthreads_lse` run in `host`, `big-endian` and `ps3-emulator`. With a hang in one of three runs, 22 % of the runs pass. Today none does. That is a weaker check.
  **Change, the smallest that holds:**
  - A second try only for the 120 s of `generate.sh`, and for RPCS3's limit in `switch-ps3-emulator`. The plan's "saved" stays the same for all six runs.
  - A program that reaches its limit in `host`, `switch-host` or `big-endian` stays red. So does every job of `ps3-emulator`: it has the two threads tests, `ticker_thread`, `saves_disk`, and the kart with its audio thread.
  - In `switch-ps3-emulator`, a test whose whole expected output is there and that still did not end also stays red. It hung; it was not slow.
  - Planted faults: a limit in `ps3-emulator/p` and in `host/a.c` of the fake repo, each alone in its run, starts no second try.

  Then `big-endian-lane.sh`, `docs/cross-toolchains.md`, and the edge cases on buffers, `saves_disk` and missing expected files leave the plan.

  What stays open is a game that hangs now and then in RPCS3. See m1. I looked at the other remedies:

  | Remedy | Why not |
  |---|---|
  | The second try must pass three times | 10 % still pass with a line, and 061's 57 minutes become nearly three hours |
  | Little processor time means a hang | True for a deadlock (0.04 s of 2 s, measured), not for a program that spins (1.7 s). What an idle guest costs in RPCS3 is not known |
  | Red until the coordinator has looked | The same as m1, with more code |

## Minors

- **m1. Nobody has to act on the line.** Step 5: a report copies it, and a job named in two tickets gets a backlog line. Failing scenario: a new game hangs in one of three runs, passes on the second try, and is merged.
  The next ticket is the first to ask. **Change:** `AGENTS.md` says that the report explains each line before the ticket closes, with the load of those minutes and how far the first try came. Without an explanation, or when the same
  ticket's job is named in two runs, it counts as a hang and is looked into.
- **m2. `timeout -v -k 5` breaks the case that must pass unchanged.** Criteria 1 and 7. The stand-in `early/timeout` in `small_tools_test.sh` starts `sys.argv[4:]`. Measured: with `-v -k 5` it would start a program called `2000`.
  And `sed` finds the emulator's line by its end, `"$dir/rpcs3.out" 2>&1 &`. With the message in a file of its own the line ends differently, and the case stops with "no place for the signal right after the start" (the pattern then matches 0 lines).
  **Change:** write `-vk 5` (measured: the stand-in starts the right program), keep the end of the line, and send RPCS3's own output elsewhere with a small inner shell.
- **m3. "Only notes the exit code" hangs when it is taken literally.** Step 2. TERM right after the start comes before `wait`, so `wait` then blocks until the program ends. Measured: 8.1 s with a program of 8 s, against 0.5 s when the trap also
  ends the emulator. **Change:** say what stays in the trap: ignore more signals, note the code, repeat TERM until the process is gone. The last `wait`, KILL to the group and the exit go to ordinary code.
  Measured in that form: a lost TERM, a `timeout` that ends alone, and HUP all leave no process and no folder. Without KILL to the group the emulator lives on, so the plan must name it. The script starts no Xvfb.
- **m4. Criterion 7 cannot fail.** The case passes unchanged today in four of six runs, and 12 times in a row on a quiet Mac. So it says nothing about the repair.
  Also, the repair does not take all children out of the trap: `sleep 0.2` stays there, with its messages sent to `/dev/null`.
  **Change:** the criterion asks for the counts of the same loop before and after. When the message never shows, the ticket closes with "not proven" in the summary and the backlog, and the table says "saved, if the repair is right".
- **m5. The log is silent about second tries when the run fails.** Criterion 6 prints the lines only before `ALL CHECKS PASSED`. Failing scenario: three second tries, two pass, the third fails. The log names one failed job, and nobody learns that two others were cut off.
  **Change:** print a line for every second try, in every run, passed or not.
- **m6. Two planted faults would hide each other.** "Faults to plant", `checks.sh`. By criterion 4 nothing starts when something else failed. So if the false marks (in a program's output, in a tools' test, with exit 0) share one run, as
  `checks_test.sh` likes to do, no second try starts whatever the reader of the mark does, and a broken reader passes.
  **Change:** each of them alone in a run, or the log names the reason for each job and the test compares it.
  Cost, estimated: about 44 runs of the script (19 whole ones, 25 that stop early) take 347 to 454 s today on a fairly quiet Mac. About 12 more whole ones add two to four minutes to that job.
  `package_test.sh` takes 728 to 990 s, so the end of a run hardly moves.
- **m7. After a second try has failed, the others still run.** Criteria 4 and 5. The run is lost by then, and each more can take 14 minutes (`capture_frames` alone, 061). **Change:** stop at the first that fails, and say which were not tried.

## Nits
- "Known for sure" is a little too much. From memory of GNU's source, not run: `timeout -v` prints the same message when another process sends it TERM. Step 1 should try that too. It needs a stranger's signal, so nothing more is needed.
- `time: <s> s of <limit> s` is useful for RPCS3 (061 asked for it). The host lane does not need it.
- The common checks come after the second tries. A private word or a file outside the scope is then found up to an hour later. Running those two first would be kind, not necessary.
- `lanes-container.sh` tells who waits that a run over 90 minutes may be dead. 061's first run would take 89 and 57 minutes. One sentence in `AGENTS.md` is enough.
- Step 1 should also try a guest that prints a wrong line and then loops: does the line reach `TTY.log` before the end? If not, `switch-ps3-emulator` has the hole of M1 too, and the report must say so.
- For the crash, look for any fatal line in `RPCS3.log`, not for one certain text.

## Checked and found right
- **The data.** All counts of the table are right: 7, 10, 6, 0, 1 and 5 limits, 18 and 11.
- **"Saved".** Likely for the runs, not certain. 061's seven jobs passed alone with a load of 13 to 40 at the start of each. 062's first job passed alone at a load of 43 with four testers, 137 s with its build. 062's second five passed
  alone only at a load of 3 to 5, but that run ended at a load of 13 with 0 or 1 tester. 061's third six were not tried as a set. 061's second run stays lost, as the plan says.
- **At most 8.** It lies above 7, the most that a run worth saving had. The run with 10 was lost for another reason. There is no data that prefers 8 to 10. Keep it.
- **"None when anything else failed"** is right and keeps the log simple.
- **The added hour.** 57 minutes for seven jobs, so about 65 for eight. Cheaper than a new run of 50 to 105 minutes.
- **No waiting for a quiet Mac.** Right. `docker pause` does not help: a paused program's limit goes on by the clock. Measured with stopped processes: limit 3 s, ran 1 s, paused for 4 s, and was killed 0.02 s after it went on.
  So each pause would make up to six false limits, and a clock that leaves pauses out would be a longer limit.
- **Exit 124 and 137.** Today a program that exits so by itself, or that the system kills for lack of memory, is called `(timeout)`. The plan repairs that.
- **Nothing for the tools' tests.** Right. Their logs mix many programs.
- **"No record of process".** From memory of bash's source, which I could not look at here: `wait_for` prints it when the number is neither in the current pipeline nor in the table of jobs. It is bash's own list that lacks the child,
  not the system. That can happen when a trap, or an `exit` inside a trap, comes between the start of a child and the wait for it. This fits `rm` in the trap at the exit, started from within the trap of TERM.
  It proves nothing. The plan does not claim more than that, and its repair fits.

## Open, not run
- `timeout -v` itself, the flaky case with the container's bash, a crash and a hang in RPCS3: step 1 and 2 of the plan.
- The real time of the new tests.
