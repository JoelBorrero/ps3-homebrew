---
verdict: PLAN_CHANGES
round: 1
---
# 055: plan review

All eight faults are real and the eight fixes hold. Nothing needs a new design. One thing must change before the code: the plan must say how the test's cases stay independent of load and of the jobs beside them.
Three of them, written as in the planner's experiments, would not. 0 blockers, 1 major, 7 minors, 8 nits. No finding makes the ticket larger, and m1 can halve the emulator work of the complete run.

"Measured" is on copies in my scratch folder: Python and the volume's commands on the Mac, the shell scripts in the lanes container. "Prototype" is the planner's changed copy.

## Checked and found right
- **`rpcs3-run.sh`.** 23 cases with stand-ins, 14 of them with the old script beside the prototype. Exit code and last line are the same for ok, exit 9, 124 and 143, SIGSEGV, SIGKILL and SIGTERM from inside, missing firmware, a timeout, a timeout of an emulator
  that ignores TERM, and a child left behind. The whole output is byte for byte the same for ok and exit 9. A caller with `set -e`, a pipe and `bash -m` see no difference, and stdin is empty as before.
  After TERM or INT, to the script or to its group, the emulator, its child and the run folder are gone in 0.5 s. With an emulator that ignores both, or with two signals, it takes 5.1 s; the first signal gives the exit code.
- **With the real RPCS3** (one container, the script with m2's change): `lane_selftest` passes. TERM and INT during Hello PS3 end in 0.3 s with 143 and 130, and no process or folder is left.
- **`split-reference.py` on real screenshots.** The owner's three from 016 are still on the Mac. With the right number of viewports: 4388, 4388 and 4530 passed, 0 failed. Every wrong number fails. The dividers are 4 pixels of exactly (64,64,64).
  So the plan's "never on a real screenshot" is settled, except for 3 viewports, of which there is no picture. The same picture at half size also passes. At 1.5 times one sample fails, with the old tool too.
- **Every pair of picture and `--viewports`** at 320x240, 640x360, 641x361, 720x480, 960x1080 and 1283x725: only the right one has 0 failures. `make` writes the same bytes as before (one exception, m3).
- **`assetc.py`, `make-pack.py`.** All 31 committed inputs and the three packs give the same bytes. The usual exporters write version `"2.0"` and no `minVersion` (from memory, not looked up). A `minVersion` below 2.0 is refused too: right, since a 1.0 reader is another format.
- **`devkitpro-volume.sh`.** I made each `mv`, `rm` and `cp` of the copy step fail, and killed the shell at each, old and prototype (28 runs). No half copy ever becomes `devkitpro`, and the old copy is deleted only when a whole new one exists. A second run repairs every state. See m5 for what stays behind.
- **`rpcs3-setup.sh`.** `mv -T` with the stamp check works: `already installed`, exit 0, nothing nested. The stamp is written before the move, so it never marks a half install.
- **`build-sample.sh`.** Only an SDK that was put on `PATH` by hand, outside `PS3DEV_PREFIX`, builds today and not afterwards. The docs already ask for that variable, and the emulator lane does the same.
- **Lanes.** None is missing: no test in big-endian or switch-host runs or compiles a changed file.

## Major

### M1. Three cases of the new test depend on load or on other jobs
"Files in scope", `tests/tools/small_tools_test.sh`, and the first criterion. In the complete run `tests-tools` runs beside the emulator jobs, on busy processors. The plan says nothing about this, and the experiments it rests on were run alone.
- **Case 2 counts run folders.** The experiment counts `/var/tmp/rpcs3-run.*`. Failing scenario: a `ps3-emulator` job has its own folder there at that moment, and the case fails with nothing wrong. A complete run is lost.
  **Change:** the stand-in emulator notes `$XDG_CONFIG_HOME`; the case looks only at that folder.
- **Case 7 needs luck.** Two setups must both pass the check for `$dest` before the first one moves. Failing scenario: under load the second starts late, finds the install and says `already installed`. The case then passes with the old script too, so it proves nothing.
  **Change:** one setup, whose stand-in `--appimage-extract` puts a finished install with its stamp at `$dest`. Measured: the old script nests every time, the new one says `already installed`. Reword criterion 7 to match.
- **Case 2 and INT.** A shell starts a command with `&` with INT ignored, and bash cannot trap a signal that was ignored at its start. Measured: the fixed script then runs on after INT, also with `set -m` when the test itself was started with `&`.
  **Change:** start the script from Python with SIGINT set back to its default, as the planner's second experiment does.

Also say in the plan: a case waits for a state (the stand-in's process number), not for a time; no upper limit on the 5 s; the stand-in sleeps far longer than the case, so that "gone" never means "ended by itself".

## Minors
- **m1. The switch-ps3-emulator lane is half of the work and tests nothing of its own.** In 051's run its 13 tests took 4,949 of 10,357 job seconds. `rpcs3-run.sh` sees only a `.self`, and does not know which lane it comes from. The ps3-emulator lane already has a short and a long run, large output, threads and files on disk.
  **Change:** take the lane out of `lanes:`, and run one of its tests (`nxhello_frames`, 243 s) from `ticket_after` in `checks.sh`. Say why in the plan: the run then prints `NOT RUN` for the lane. Keep all of ps3-emulator. If the coordinator prefers the whole lane, that is safe, only dear.
- **m2. A signal just after the start still leaves the emulator alive.** The plan names this edge case but no answer, and the prototype has the fault. Measured, with the signal placed between `&` and `run=$!`: exit 143, emulator alive.
  **Change:** let the trap use `$!`, which bash sets together with the start, and note when `wait` has returned, so that an old number is never signalled. Tried: nothing is left. Make it a case, on a copy of the script with the signal put in that place.
- **m3. The rule for "at least 100 samples" needs its case.** The plan has the rule, the prototype breaks it: `make --viewports 3` at 320x240 has 98 samples and is refused today, and the prototype writes the picture.
  **Change:** use exactly this size as the check.
- **m4. The link check is too wide and too narrow.** Measured with the prototype:

  | Pack | Today | Prototype |
  |---|---|---|
  | `comet.png` is a link to `art/comet.png` inside the pack folder | packed | refused, "points outside the pack folder", which is wrong |
  | The mesh's buffer `m.bin` is a link to a file outside | packed | packed |
  | `pack.txt` is a link to a file outside | packed | packed |

  **Change:** refuse only when the real path is not below the real pack folder, and use the same small function for `pack.txt`. The buffer is opened in `assetc.py`: either check it there against the mesh's folder, or write in `docs/packs.md` that it is not checked.
- **m5. An interrupted copy can leave 1.2 GB in the volume for ever.** The prototype writes the record and then deletes `devkitpro.old`. Failing scenario, measured: the run stops in between, and every later run says "nothing to do", with the old copy still there.
  **Change:** delete `devkitpro.old` before the record is written, and also where a copy without a record is found to match.
  Also measured: killed between the two moves, the volume has no `devkitpro`, only a whole `.old` and `.new`, until the next run. One line at the start of the copy step, which moves `.old` back when `devkitpro` is missing, also covers a second run whose copy fails.
- **m6. Two rows of the table of stale lines delete something that is still open.**
  - 023, `putc`: it is only in `LIB_NEWLIB`, which serves `--nx-map`. For glibc programs `putchar` at `-O2` still ends in a missing `putc` (`docs/translator.md:577` says so). Keep the line, shortened to glibc.
  - 021, dispatch: "From 028" has the cost, but not the idea of a one-entry dispatch cache, and no such cache is in `recomp.py` or the runtime. The PS3 timing of the FP and vector helpers is not there either. Move both into the line that stays.

  The other rows are right: I found each named place in the code, the tests or the summaries. For 020 the search for a segment also has no limit any more. I did not repeat the two "not faults" (`:` and spaces).
- **m7. Bytes after `IEND` do come from common programs.** Older versions of the Windows Snipping Tool and of the Pixel's Markup left the rest of the old file there when a picture was cropped and saved over (from memory). Such a texture packs correctly today and is refused after the fix.
  Refusing is a fair choice, and the backlog allows it. **Change:** say so in `docs/packs.md` and `docs/asset-converter.md`, with the remedy: save the picture again.

## Nits
- `docs/split.md` has more numbers that change than the sample counts: `--no-scissor` now fails 1877 of 4388, not 611 of 2942. `--swap-cameras` stays at 731. The docstring's "never sampled" (`tools/split-reference.py:31`) goes too.
- With 3 viewports the grid's lines give about 28,000 grey samples against 2,196 of the players. The 16-pixel grid is enough inside the empty quadrant; the lines are needed only for the dividers.
- Below 448 pixels of width the counter covers part of the divider, and its box is not left out for grey samples. A right picture could fail there (worked out, not run). The program has no such mode. Skipping the box costs nothing.
- `rpcs3-run.sh`: HUP (a closed terminal) still leaves the emulator alive, as today. Adding it with 129 is one more line.
- After a stubborn emulator bash prints `Killed` with a process number and the whole command. Send the `wait` in the trap to `/dev/null`.
- `triangle-reference.py make` should print its reason to stderr, as `split-reference.py make` does. The prototype uses stdout.
- `rpcs3-setup.sh`: compare the stamp with the SHA-256 after a failed move, not only its presence. Case 8's stand-in for docker must replace `/opt/devkitpro` as well: in the lanes container that is the real toolchain, 1.2 GB.
- `docs/sdlrender.md:70` still says that the translator does not support `ADD` and `SHL` `2S`, which 051 added. Not for this ticket; put it with the backlog line that stays from 036.

## What stays open
- No real screenshot with 3 viewports: the grey quadrant was checked only on made pictures.
- The real volume and the real install were never touched. A copy step beside a lane container that is running was read, not run.
- How exporters behave (`minVersion`, bytes after `IEND`) is from memory: there was no network.
- No complete run, as asked.
