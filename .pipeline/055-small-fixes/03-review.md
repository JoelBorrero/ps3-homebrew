---
verdict: APPROVE
round: 1
---
# Code review

The eight fixes do what the plan says, and no result of an emulator test can change. One rare hole is left in `rpcs3-run.sh`: a TERM at a bad moment can
still leave the emulator alive (m1). It is one line to close, and I advise to take it before the complete run. 0 blockers, 0 majors, 1 minor, 4 nits.

## Lanes run again
All in containers with at most 3 processors, on the worktree or on copies. No complete run, as asked.
- host: `bash tools/host-lane.sh tests/host/kart_default_pack tests/host/kart_pack_test.c tests/host/asset_test.c` - 3 passed, 0 failed
- ps3-emulator: `bash tools/ps3-emulator-lane.sh tests/ps3-emulator/lane_selftest tests/ps3-emulator/hello_frames`, `PS3_TIMEOUT=300` - 2 passed, 0 failed.
  The rest of the lane was not run
- `ticket_after` of `checks.sh`, its comparisons and `nxhello_frames` started apart - 31 images and meshes, 3 packs, 4 pictures the same; `nxhello_frames` passed
- `bash tests/tools/lanes_test.sh ps3_environment` - 1 passed, 0 failed
- `bash tests/tools/small_tools_test.sh` - 8 passed with the new tools (3 times, two of them side by side beside a load); 0 passed, 8 failed with those of e4fade6, each for the
  reason that the report gives. Nothing was left in `/tmp`, `/var/tmp` or the process list
- the real RPCS3 with signals: Hello PS3, TERM after 0.3, 1.5 and 6 s and INT after 6 s - 143 and 130, each in 0.3 s, no process and no folder left. HUP after 0.1 s
  came before the script had started anything (ended by HUP, nothing left). With a limit of 8 s: `rpcs3: timeout`

## The first question: `tools/rpcs3-run.sh`
- **Result, exit code, last line: the same.** 16 cases with stand-ins, old beside new: ok, exit 9, 124, 137 and 143, missing firmware, SEGV, TERM, KILL and ABRT from inside, 20,000 lines
  with no newline at the end, a child left behind, stdin, a timeout, one that ignores TERM, one with a child. Exit code and stdout are the same bytes in all of them. Stderr differs
  in one: bash no longer prints `Terminated` when the emulator dies of TERM. The lane does not read that line as a result.
- **Is the cause right? Yes, for what it says.** I sent one TERM right after the start, 600 times, and noted what the new process was at that moment. The one TERM that got
  lost found it still being `bash`. None of the 597 that found `env` or `timeout` was lost. Repeating is the right answer to that. It is not the only gap: see m1.
- **Does the loop always end? Yes.** 1,221 runs of the script with the loop (600, 101, 118, 118 with m1's fix, 284 beside the test) all ended with 143. `timeout` ignores TERM after the first one, and its
  5 seconds do not start again. Only a stopped `timeout` (SIGSTOP) would hold it, and that held the old script too.
- **A number used again: no.** The loop looks every 0.2 s, and the container has 4,194,304 process numbers. After the `wait`, `ended` stops it. Read, not provoked.

## Plan conformance
- Acceptance criteria met / missed: all met, criterion 2 except for m1.
- Findings of the plan review: M1, m1 to m7 are in, and do what they say.
  - m2: the signal between `&` and the `wait` is a case, on a copy of the script.
  - m3: 3 viewports at 320x240 are refused. The 16 pairs at 1280x720: only the right one passes.
  - m4: refused: a link to a neighbour folder whose name starts with the pack's name, to `pack.txt` or a buffer outside. Packed: a link inside, a pack given as `.`, a mesh and its buffer that
    are both links inside. A link to nothing and a link to itself give one line and exit 2.
  - m5: the copy commands in `dash`, on small folders, killed before each command in the middle of `cp` and right after the last `mv`, over an old copy and in an empty volume (20 states).
    With an old copy, a whole one is there in every state. A next run whose `cp` fails brings it back, and a good run leaves only `devkitpro` and the record.
  - m7: in both docs, and in the message.
- Out-of-scope changes: none. No private word in the changed files. `SCOPE` has every changed file.
- `checks.sh`: `nxhello_frames` is in `ticket_after`. The reason for leaving the switch-ps3-emulator lane out is in the plan and is right: `rpcs3-run.sh` gets only a `.self`.
- 053 and 054 as pushed, and `main`, merge with this change without a conflict (tried in a clone). 053's pictures come into the comparison by themselves.
- Owner's checks: none.

## Findings
### [minor] m1. A TERM can still leave the emulator alive, when `timeout` has just started it
- Where: `tools/rpcs3-run.sh:130`; also `docs/rpcs3.md:84`, which promises it without exception
- Failing scenario: `timeout` has started the emulator but has not yet noted its number. A TERM at that moment ends `timeout` at once, and it passes nothing on. The loop sees that `timeout` is
  gone, the script removes the folder and exits 143. The emulator runs on under process 1 with no time limit, and makes its folder again.
  - Measured with the shipped script beside a load: 1 of 284 runs, with the emulator and `/var/tmp/rpcs3-run.*` left. After the 1,200 runs of the first question
    (600 of them with the loop), 2 were left.
  - Measured with `timeout` (coreutils 9.4) alone, TERM just after its handlers are in place: 16 of 981 runs.
  - Every time, not by chance: a stand-in for `timeout` on `PATH` that starts the emulator and ends on TERM.
- Why not major: only a signal in the first moment does it, no lane sends one, and the container's end takes the emulator along. Without a signal nothing changes. The old script left it every time.
- Suggested fix: `timeout` makes a process group of its own, so after the `wait` in `stop`: `kill -KILL -- "-$!"`. The number cannot be another's while a member lives, and with none the
  call fails, silently. Tried: the stand-in's emulator is gone, 118 more runs gave 143, and all 16 of `timeout` alone were ended this way. Make the stand-in a case, and correct the comment.

### Nits
- `tests/tools/small_tools_test.sh`, `case_make_pack`: no case has a neighbour folder with the pack's name as its beginning (`pack` and `pack-old`). `below` without its last slash
  passes the test. The code is right.
- The same file, `case_rpcs3_run`: no case sends a second signal, and none sends one after the emulator has ended. `trap ''` in `stop` and `ended=1` can both go unnoticed.
- `tools/rpcs3-run.sh:130`: the `wait` after the loop does nothing: the loop ends only when bash has already collected the process. Keep it or not.
- Size: the tools grow by about 60 lines and the test has 379, nearly the longest in `tests/tools`. Nothing in it is without use. The first thing to drop would be the
  counter's box in `case_split_reference`.

## My planted faults
19, one at a time, each against its own case. 13 caught, 6 not.

| Tool | Caught | Not caught |
|---|---|---|
| `rpcs3-run.sh` | exit code thrown away; `-k 5` removed | `ended=1` removed; signals not ignored in `stop`; the `wait` after the loop removed (no effect) |
| `rpcs3-setup.sh` | any install counts as this one | |
| `devkitpro-volume.sh` | old copy not put back at the start; not put back after a failed move; deleted before the move; kept after the move; kept when a copy without a record matches | |
| `make-pack.py`, `assetc.py` | buffer not checked; `pack.txt` not checked; `minVersion` not checked | `below` without the last slash; the wrong letter of a PNG chunk's name looked at |
| `split-reference.py` | | grey samples between the grid's lines also deep in the quadrant (only the counts change) |
| `triangle-reference.py` | another exception than the caught one | |
| `build-sample.sh` | only `PS3DEV` set | |

The chunk's letter: the test's two names, `abCd` and `ABCD`, have the same case in the first two letters. Too unlikely to add a case for it.

## What is still open
- The one complete run, with `main` merged in: `tools/checks.sh`, `checks_test.sh`, `package_test.sh`, the rest of `lanes_test.sh` and of the emulator lane.
- The real volume and the real RPCS3 install were not touched. No real screenshot with 3 viewports exists.
