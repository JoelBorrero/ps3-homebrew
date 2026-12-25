---
status: approved
ticket: 055
base_sha: 55822f1abf886ea85fa2db0629ca50d12932829d
lanes: host, ps3-emulator
round: 1
---
# 055: Small fixes in the tools

## Goal
Eight tools stop doing the wrong thing in silence, or stop leaving something behind, and each fix has a test that fails today.
The backlog loses its stale lines.

**Is it worth it?** Only as a filler. No player sees it, and no committed file or package is wrong today. Three faults can mislead
someone in normal work: `split-reference.py`, `rpcs3-run.sh` and `build-sample.sh`. The other five are rare, but cost a few lines each. The dear part is
the complete run, not the code. If it does not end in one code round, keep those three and drop the rest. The stale lines need no ticket.

## Non-goals
- `translator/`, `ports/`, `apps/capture`, `apps/kart`, `game/kart`, and every engine source. See "Left for later".
- Any package. No program changes, so nothing is handed over.
- New features in the tools, and `tools/checks.sh`.
- Passing TERM on from `tools/ps3-emulator-lane.sh`. In the lanes container the emulator ends with the container.

## The faults, made to happen at e4fade6
All measured, on copies or with stand-ins for docker, make, curl and the emulator. Each fix below was tried the same way and works.

| # | File | Today | Smallest fix |
|---|---|---|---|
| 1 | `tools/split-reference.py` | `check --viewports 3` on the 4-viewport picture: `2196 passed, 0 failed` | Also sample the grey: the dividers and the empty quadrant |
| 2 | `tools/rpcs3-run.sh` | TERM: the script is gone in 0.4 s, its run folder too, and the emulator lives on. INT: the script still runs after 9 s | Run `timeout` in the background and wait; on TERM, INT or HUP, send TERM to it, wait, exit 143, 130 or 129 |
| 3 | `tools/build-sample.sh` | With only `ppu-gcc` on `PATH`, `make` gets `PSL1GHT=[]`, `PS3DEV=[]`, `LD_LIBRARY_PATH=[]` | Always source `ps3dev-env.sh`, as the emulator lane does |
| 4 | `tools/assetc.py` | Versions `20.7`, `2x`, `2.1` and the number `2.0`, and `minVersion` `2.1`, are converted. So are a PNG with an unknown critical chunk and one with bytes after `IEND` | Version exactly `"2.0"`, `minVersion` absent or `"2.0"`; refuse such a chunk and such bytes |
| 5 | `tools/make-pack.py` | A texture that is a link to a file outside the pack folder is packed, exit 0 | Refuse a file whose real path is not below the real pack folder: `pack.txt`, the files it names and a mesh's buffer. A link inside the folder is allowed |
| 6 | `tools/triangle-reference.py` | `check` on 2x2, 3x3 or 4x40 pixels, and `make` at such a size: `AssertionError` traceback, exit 1 | `triangle-reference: <reason>`, exit 2 |
| 7 | `tools/rpcs3-setup.sh` | Two at once: both say `installed`, and the second lies inside the first (`rpcs3/squashfs-root`). The install still works | `mv -T`. If it fails and the stamp there has the right SHA-256: `already installed`, exit 0 |
| 8 | `tools/devkitpro-volume.sh` | When the last `mv` fails, the volume has no toolchain, only `devkitpro.new`. A second run repairs it | Move the old copy aside, move the new one in, delete the old one, then write the record. If the move fails, put the old one back; a run that finds only the old one puts it back first |

**Not faults, so not fixed.** Propose to delete these lines:
- `tools/switch-build.sh` and a path with `:` (005): Docker refuses it at once (`invalid mode: /project`), exit 1, and nothing is built.
- Spaces in a test's folder name (003): the lane fails with `(build)`, and `docs/rpcs3.md` already says that they are not allowed.

## Acceptance criteria (testable)
- [ ] Each case of the new `tests/tools/small_tools_test.sh` fails with the file of e4fade6 in place of the new one, and passes after the fix.
      The report shows both runs.
- [ ] 1: `check --viewports N` passes on the N-viewport picture and fails on the others, for N = 1 to 4. `make` writes the same bytes as before, and
      still refuses 3 viewports at 320x240 (98 samples of the players).
- [ ] 2: after TERM, INT and HUP the emulator and the run folder are gone, also when the emulator ignores TERM (about 5 s), and when TERM comes
      right after the emulator's start. Exit 143, 130 and 129.
      The last line and exit code for ok, failed (exit 9) and timeout are as before.
- [ ] 3: with only `ppu-gcc` on `PATH`, `make` gets the SDK's three variables.
- [ ] 4: the seven bad inputs above, and version `2`, exit 2 with one line and no output file. An unknown ancillary chunk still passes. Every committed `.gltf`, `.glb` and
      `.png` outside `docs/` gives the same bytes, or the same exit code, as before (31 files, measured).
- [ ] 5: a link to a file outside the pack folder (texture, `pack.txt`, a mesh's buffer) exits 2 and leaves no output. A link inside the folder is packed. The packs `default`, `example` and `pack_test` give the same bytes as before (measured).
- [ ] 6: exit 2, one line, no traceback and no output file. The committed reference picture still gives `9 passed, 0 failed`.
- [ ] 7: when another setup finishes while this one unpacks, this one says `already installed`, exit 0, and `rpcs3/` holds only that install.
      Over a folder that is not this install it exits 1 and changes nothing.
- [ ] 8: after a failed move the old copy is in place, exit 1. A good run leaves only `devkitpro` and `.devkitpro-source`. An empty volume still works.
      A run stopped between the two moves is repaired by the next one, also when its copy fails. No old copy stays behind for ever.
- [ ] No `.expected`, generated file or package changes.

## Files in scope
- `tools/split-reference.py`, `tools/rpcs3-run.sh`, `tools/build-sample.sh`, `tools/assetc.py`, `tools/make-pack.py`,
  `tools/triangle-reference.py`, `tools/rpcs3-setup.sh`, `tools/devkitpro-volume.sh` - the fixes above
- `tests/tools/small_tools_test.sh`, new - one case for each fault. `run.sh` finds it by its name.
  It depends on neither load nor other jobs: a case waits for a state, not for a time; it looks only at its own processes and folders; the
  stand-in emulator sleeps far longer than the case; the script under test is started from Python with INT, TERM and HUP at their defaults;
  the second setup of case 7 is planted, not raced
- `docs/split.md` (it states fault 1 as a limit, and the sample counts), `docs/asset-converter.md`, `docs/packs.md`, `docs/first-triangle.md`,
  `docs/rpcs3.md`, `docs/switch-toolchain.md` - one or two sentences each, where the behaviour is described
- `docs/sdlrender.md` - the sentence that says that `ADD` and `SHL` `2S` are not supported (051 added them). 053 does not touch that place
- `apps/input/Makefile` - only the comment that says no other app uses `engine/ps3/extra` (052)

## Steps
1. Write the test with its eight cases, and keep its output against the old tools for the report.
2. Fix 1, 4, 5 and 6 (Python), then 3, 7 and 8, then 2. Run the test after each.
3. Compare the converter's and the pack tool's output with the base's, for all committed inputs.
4. Docs and the comment. Write `checks.sh`: SCOPE as above, no packages, and `PS3_TESTS` empty, since every test there runs `rpcs3-run.sh`.
   `ticket_after` compares the Python tools' output with the base's, and runs `nxhello_frames`.
5. The complete run, once, after the code review and with `main` merged in.

## Edge cases
- 1: a grey sample needs a 3x3 square that is all grey, so that a divider's edge does not count. Of `make`'s "at least 100 samples", only the
  players' samples count. The grid is enough inside the empty quadrant; its lines are for the dividers. The counter's box is left out. The review tried
  three real screenshots, with 2 and 4 viewports: they pass. There is none with 3.
- 2: a signal between the start of `timeout` and the next line: the trap uses `$!`, which is set together with the start. After the `wait` it signals
  nothing. The exit code and last line are what the lane reads.
- 4: some programs leave bytes after `IEND` when they save a cropped picture over a larger one. The docs give the remedy: save it again.
- 7: `tools/checks.sh` sets `TMPDIR` below `/var/tmp`, and the setup refuses a prefix under `TMPDIR`. The case gives the script another `TMPDIR`.
- 7 and 8: `mv -T` is GNU's, and the setup is for Linux only. The volume's commands run in the image's `sh`.
- 8: a container that already runs keeps the folder it mounted. Deleting the old copy can still disturb it: say so in the doc, do not solve it.
- Time: split pictures of 640x360 are enough (430 samples and `0 failed` today for the wrong picture). No case may wait for a real emulator.
- Byte order: nothing changes. PNG chunk lengths stay big-endian, glTF little-endian.

## Lanes and checks
`bash tools/lanes-container.sh --whole 'bash tools/checks.sh 055-small-fixes'`, with `PRIVATE_WORDS` set, must end `ALL CHECKS PASSED`.
- host: `kart_default_pack` runs `make-pack.py` and `assetc.py`. Pass: 0 failed.
- ps3-emulator: every test runs `rpcs3-run.sh`, and the kart ones run `make-pack.py`. Pass: 0 failed.
- switch-ps3-emulator is not run as a lane: `rpcs3-run.sh` sees only a `.self` and does not know the lane, and those 13 tests are about half of a
  complete run's work. `ticket_after` runs one, `nxhello_frames`. `checks.sh` therefore prints `NOT RUN` for the lane.
- Not needed: big-endian and switch-host. No test there compiles or runs a changed file.
- `tests/tools/run.sh`, which `checks.sh` always runs, has the new cases.

Estimated: 25 to 40 minutes for the complete run (046's, with all lanes, took 42).

## Checks for the owner
none

## Left for later
| Fault | Seen today | Why not here |
|---|---|---|
| `engine/src/asset.c`: a bounding box with NaN or infinity, or inverted, is accepted (014) | Yes: `rc 0` for all three | 9 Makefiles in `apps/` build all of `engine/src` (seen in the program of Input and Sound and of Kart Racer), so nearly every package would change. `assetc.py` cannot write such a box, `pack.c` checks it again, and nothing else reads it. Take it up with the first program that does |
| `engine/ps3/extra/audio.c`: `input:` in every app (017) | Yes: Input and Sound prints `input: error audio audioInit 80010002` in RPCS3. Kart Racer has the same code, read and not run | Changes the packages of Input and Sound and Kart Racer. 054 takes it |
| `tests/switch-host/xlat_breakout/generate.sh` copies an old `build/` (045) | Yes: a planted `main.o` is linked, and `make` fails | One line, but it needs the switch-host lane. Give it to the next ticket that runs it |
| `tools/package.sh` in a container from the main checkout skips missing worktrees (045) | Read, not run: git marks them `prunable`, and the script skips those | `docs/toolchain.md` has it run on the Mac, where old entries are normal. Needs a decision |
| `printf("%*d", INT_MIN, 1)` (023) | Read, not run | In `translator/runtime/libc.c`, so translated packages would change |
| Kart lines of 017, 018, 047, 049 and 052 | Not looked at | 054 changes these sources |
| `tools/ps3dev-setup.sh` (002) | Not tried | Larger than this ticket. Wait for a fresh image |

## Stale backlog lines
For the coordinator, at the close. "Part" means that only the named part goes.

| Section | Line | Settled by | Seen in |
|---|---|---|---|
| Deferred | 004: big-endian lane polish. Part: keep "the doc should say stderr is compared too" | 046 | `tools/big-endian-lane.sh`: `diff -u`, `read -a cflags`, outer `2>` |
| 011 | 012: one shared video module | 012 | `engine/ps3/video.c`, used by all 10 app Makefiles that draw |
| 020 | One arena, and a larger stack | 021 | `runtime.c`: "Guest memory is one arena", 1 MiB stack; it was 64 KiB |
| 021 | Labels only for words entered indirectly. Part: the one-entry dispatch cache, and the cost of the FP and vector helpers on the Cell, stay open | 028 | `docs/translator.md`, "Entry points" |
| 021 | Fast path for non-NaN operands | 032 | `guest.h`: "Inline fast paths (ticket 032)" |
| 022 | `--stats` would print `MVNI` as `movi` | 051 | `recomp.py`: `MVNI 2S imm` is listed, and the name follows the bit |
| 023 | Add `putc`. Part: glibc programs still lack it, so the line stays, shortened to them | 041, for libnx programs | `recomp.py`: `putc` only in `LIB_NEWLIB` |
| 005 | 024: the toolchain in a volume | 024 | `tools/devkitpro-volume.sh` |
| 024 | `,readonly` on the lanes mount. Part: the rest of the line is fault 8 | 046 | `tools/lanes-container.sh`, the `devkitpro-opt` mount |
| 024 | 025: pad and console wrappers | 025 | `apps/nxhello/source/draw.c` and `main.c` |
| 026 | Four Advanced SIMD forms | 030 | `generate.sh` of `xlat_breakout`: "GCC's vectoriser on" |
| 026 | Where the time goes. Part: the time on a real PS3 stays open | 027, 028, 042 | `docs/assessment.md`; `apps/breakout/source/frame.c` copies rows without conversion |
| 027 | Proposed next tickets | 028, 030 to 034; 029 in 042 | `docs/plan.md`, the ticket table |
| 034, 035 | "035 ... done", "036 ... done" | 035 to 040 | `docs/plan.md` |
| 036, 037 | "Next for SDL2" | 037 to 040 | `recomp.py`: `SDL_PollEvent`, `SDL_OpenAudio`, `SDL_LoadBMP_RW` |
| 036 | `ADD` and `SHL` `2S`. Part: building `sdlsurface` without `-fno-tree-vectorize` stays open | 051 | `recomp.py`: `ADD 2S vec`, `SHL 2S imm` |
| 040 | `make -j pkg` fails in a clean folder | 045 | `tests/tools/package_test.sh` runs `make -j4 pkg` |
| 046 | "Done: the big-endian lane's difference ..." | 046 | As 004 above |
| 027, 031, 036 to 040, 042, 043 | Every line that starts with "Done in" | The ticket it names | The line itself. 031's first line is settled by 033 |

When 055 is merged, these go too: 002 `build-sample.sh`; 003 `rpcs3-run.sh`, `rpcs3-setup.sh` and the spaces; 005 the `:`; 011 `assert_samples`;
014 `asset.version`, critical chunks and `IEND` (the slow unfiltering stays); 016 the dividers; 018 the link; 024 the old copy; 046 the two lines on these scripts;
052 the comment in `apps/input/Makefile`.
