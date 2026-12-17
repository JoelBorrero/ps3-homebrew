---
status: done
round: 1
---
# Implementation report

## Done (map to acceptance criteria)
- [x] `engine/include/engine/segments.h`, `engine/src/segments.c`: portable C11, `seg_layout` with the plan's exact
  geometry (digit table as bit masks, segments a to g, most significant digit first); -1 for `digit_h` outside
  10..10000, NULL `out` or too small `max`, writing nothing.
- [x] `tests/host/segments_test.c`: hand-written rectangles for 0, 1, 8, 47, 300 at `digit_h` 72 (centre 100, 100),
  segment counts for 0 to 9 and 4294967295 (50), `max` exactly the count succeeds, one too small, `digit_h` 9 and
  10001 and `out` NULL give -1 and leave `out` untouched. It includes `../../engine/src/segments.c` by relative path.
- [x] `tools/host-lane.sh`: as planned (`HOST_CC`, `HOST_TESTS_DIR`, `HOST_TIMEOUT`, `.expected`, `PASS`/`FAIL`
  with reasons, diff for `output`, summary line, exit 2 with `host-lane:` messages for problems). Default tests
  folder found from the script's own folder.
- [x] `apps/hello/Makefile`, `source/main.c`, `source/video.c`, `source/video.h`: pure C. Makefile takes
  `HELLO_DIR` with `$(abspath ...)` before `ppu_rules`, absolute `SOURCES`/`INCLUDES`, `$(abspath)` in `VPATH` and
  `INCLUDE`, `HELLO_TEST_FRAMES` to `-DHELLO_TEST_FRAMES=<n>`, `-O2 -Wall -Wextra -Werror`, `make clean` removes
  build/, .elf, .self, .fake.self, .pkg, .gnpdrm.pkg. `make` and `make pkg` build all three outputs.
  Frame loop as planned: surface, full scissor, background clear `0xff102040`, one scissored clear per rectangle
  (clipped, `u16`), flip; `n` incremented after the flip; `frame <n>` every 60; `start` and `done` lines; exit via
  wait for RSX, unregister callback, `ioPadEnd`, flush, `sysProcessExit(0)`.
- [x] `tests/ps3-emulator/hello_frames/Makefile` (`$(error)` without `PS3_REPO`, exports `HELLO_TEST_FRAMES := 300`,
  includes the app's Makefile) and `hello_frames.expected`; `tools/ps3-emulator-lane.sh` exports `PS3_REPO` and its
  comments say a test is any PSL1GHT project folder with a Makefile.
- [x] `docs/hello-ps3.md` with the five required headings and the owner's checklist; `AGENTS.md` Host row;
  `docs/third-party.md` PSL1GHT row (rsxtest, ICON0, ticket 010 added to the Ticket column).
- [x] No personal data, binaries or build output left in the repo; `make -C apps/hello clean` run after each build.

## Deviations from plan (and why)
- `tools/host-lane.sh`'s `output` failure prints the diff unindented (the check greps lines starting with `+`/`-`),
  unlike the big-endian lane's indented output.
- `AGENTS.md` Host row's "Who runs it" cell now reads "Agents, Linux x86-64: the host's `gcc`" (a small addition).
- The app's Makefile is C only (no `CPPFILES`, `CXXFLAGS` or `SHADERS` logic), since the plan has no C++.

## Lanes run
- host: `bash tools/host-lane.sh` - `PASS .../tests/host/segments_test.c`, `host lane: 1 passed, 0 failed`
- ps3-emulator: `bash tools/ps3-emulator-lane.sh` - `PASS .../hello_frames`, `PASS .../lane_selftest`,
  `ps3-emulator lane: 2 passed, 0 failed`
- normal build: `bash tools/rpcs3-run.sh apps/hello/hello.self 20` - TTY `hello: start`, `hello: frame 60` ...
  `hello: frame 600` (and more), last line `rpcs3: timeout`
- checks: `PRIVATE_WORDS=<private word list> bash .pipeline/010-hello-ps3/checks.sh` - tail:
  `ALL CHECKS PASSED`

## Known gaps / doubts
- START, Quit and what the screen shows are untested by agents (RPCS3 headless: Null renderer, no input). The
  owner's checks cover them.
- `sysUtilCheckCallback` is called once per frame, before the flip wait; with VSYNC that is about 60 a second.
- The start-up "wait for RSX idle" follows `rsxtest` exactly; the frame loop was not run on real hardware.
- Plan: no errors found. The `hello_frames` test and the app share `HELLO_TEST_FRAMES`, so an exported
  `HELLO_TEST_FRAMES` in the shell makes a normal `make` a test build (documented in `docs/hello-ps3.md`).

## Owner's checklist and results
1. **RPCS3 on the Mac:** File > Boot (S)ELF / SELF, `hello.self`. Expected: dark blue screen, white number in the
   middle going up by about 60 a second. Report: shown or not, digits readable or not.
   Result: passed. Run in RPCS3 on the owner's Mac with the PS3 firmware 4.93 installed (from Sony's official update page, kept outside the repo), started from the game list with the owner's normal settings: a dark blue screen with white counting digits in the middle (seen at 2925, then 3540), the same picture as without firmware.
   Log or screenshot:
2. **Exit in RPCS3:** press START (or the key mapped to Start). Expected: the program ends, RPCS3 returns to its
   game list. Report: ended or not.
   Result: passed. START (the Return key on RPCS3's keyboard pad) ended the program and RPCS3 went back to its game list.
   Log or screenshot:
3. **TTY in RPCS3:** TTY tab or `TTY.log` shows `hello: start`, frame lines every 60 frames and
   `hello: done after <n> frames`. Report: the last line.
   Result: passed. The last TTY line was `hello: done after 3790 frames`.
   Log or screenshot:
4. **Install in RPCS3:** File > Install Packages > `hello.pkg`, then start "Hello PS3". Report: installed and
   started, or the error.
   Result: passed. `hello.pkg` installed through File > Install Packages, and "Hello PS3" starts from the game list with no firmware prompt.
   Log or screenshot:
5. **Real PS3 (only with HEN; otherwise "skipped: no HEN"):** install `hello.pkg` from a FAT32 USB stick through
   Package Manager, start it, check 1 and 2 on the TV (START and PS button > Quit Game); try
   `hello.gnpdrm.pkg` if `hello.pkg` will not install. Report: which package installed, what the screen showed,
   how it exited.
   Result: skipped: not tested (whether the target PS3 can run HEN is still open). Moved to the backlog.
   Log or screenshot:

### Notes from the owner's run
- Reported by the owner in the chat (from a session on the Mac) and written here by the main session.
- The first launch with firmware compiled the firmware's modules (about 10 minutes) and about 6,650 shader variants
  (about 5 minutes), once; RPCS3 caches both. The owner's global RPCS3 config has a `Shader Mode` value this RPCS3
  build rejects, so it fell back to its default; that is an RPCS3 setting on the Mac, not this program.
