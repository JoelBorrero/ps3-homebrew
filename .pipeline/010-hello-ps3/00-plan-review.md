# Plan review: 010 Hello PS3 (round 1)

## Verdict
PLAN_CHANGES

The design is sound and the PS3 side is feasible (see Notes for what I confirmed). But one blocker would make the
chosen Makefile approach fail, and several checks pass a wrong `seg_layout` or fail a right host lane.

## Findings

1. **blocker: the Makefile include approach fails as the plan words it (plan lines 72-74, 82-85).** I built a probe
   (copy of `rsxtest`'s Makefile) with `SOURCES` derived from `$(dir $(lastword $(MAKEFILE_LIST)))`, which is an
   absolute path when `$(PS3_REPO)/apps/hello/Makefile` is included from `tests/ps3-emulator/hello_frames`. Result:
   `No rule to make target 'main.o'`. Cause: PSL1GHT's template builds `VPATH` and `INCLUDE` as
   `$(CURDIR)/$(dir)`, so an absolute `SOURCES` or `INCLUDES` entry becomes `<cwd>//abs/path` and nothing is found. It
   only works when the Makefile is run directly (the dir is `./`). Fix: say in the plan that the Makefile must
   (a) capture its own dir into a `:=` variable before `include $(PSL1GHT)/ppu_rules` (that include extends
   `MAKEFILE_LIST`), and (b) wrap `SOURCES`/`INCLUDES` with `$(abspath ...)` in the `VPATH` and `INCLUDE` lines (the
   template's two lines get edited, not just the variable lists). I verified that this builds `.self`, `.pkg` and
   `.gnpdrm.pkg` both directly and from a test folder that includes the app Makefile, and that the target is named
   after the including folder. Also say the engine source is reached by a path relative to the Makefile's own dir
   (`../../engine/src`), so `checks.sh` check 4's copy of `apps` and `engine` keeps working.

2. **major: `checks.sh` never tests `seg_layout` independently; a wrong implementation passes (checks lines 31-39, plan
   lines 57-60).** The only test is the implementer's own `segments_test.c`, and the planned assertions are counts,
   containment, non-overlap and centring. Counts are the same for many wrong digit shapes (0, 6 and 9 all have 6
   segments; 2, 3 and 5 all have 5), so swapped segment tables pass; "unreadable" digits cannot fail. Fix: the plan
   fixes the exact segment table (a to g per digit, including 6 with its top bar, 9 with its bottom bar, 7 with 3
   segments) and the exact rectangle geometry, and `checks.sh` carries its own golden test: compile a small C file
   (made by the check) against `engine/src/segments.c` and compare the rectangles for a few `(value, digit_h)` pairs,
   including an odd `digit_h` such as 57 (576p gives 57) with a literal expected list.

3. **major: `seg_layout`'s geometry is underspecified (plan lines 50-56).** Not stated: where the middle bar sits and
   where integer remainders go (`digit_h` 57, thickness 5: the two vertical halves are 26 tall with 1 left over);
   whether vertical segments overlap the horizontals at corners; whether `seg_rect`s within a digit may overlap
   (the test says only "boxes do not overlap"); whether "centred" means the digit boxes' extent (a lone `1` is
   right-aligned inside its box, so its rectangles are far off-centre) or the union of rectangles; whether the
   vertical centre also uses `cy - digit_h/2`; whether the total width is `n*w + (n-1)*gap` with the rounding of
   `cx - total/2`. "Margins differ by at most 1" is therefore untestable as written. Fix: write the formulas in the
   plan (box x of digit i, each segment's x, y, w, h) and define centring on the boxes.

4. **major: check 2 uses an interface the plan never defines (checks lines 57; plan lines 61-66).**
   `HOST_TESTS_DIR="$L/empty" bash tools/host-lane.sh` assumes an env var with that name. The plan says only that
   the lane "finds its default tests from its own folder". An implementer who names it otherwise (or follows
   `big-endian-lane.sh`'s `BE_TESTS_DIR` pattern with another name) makes the lane run the real test and exit 0, so a
   correct lane fails the check. Fix: name `HOST_TESTS_DIR` (default `tests/host` beside the script) in the criteria
   and in `docs/hello-ps3.md`. Likewise, define `HOST_CC` and `HOST_TIMEOUT` outputs (the check relies on
   `(exit 1)`, `(build)`, `(timeout)`, `(output)`, `(missing)` and on a diff with `+`/`-` lines starting at `bye` or
   `hello`).

5. **major: scissored clear rules missing from the plan (plan lines 29-31, 75-76).** The functions exist with the
   assumed signatures (`rsxSetScissor(ctx, u16 x, y, w, h)`, `rsxSetClearColor(ctx, u32)`,
   `rsxClearSurface(ctx, u32 mask)`, in `rsx/commands_inc.h`), and a probe with `-Wall -Wextra -Werror` compiles
   cleanly. But the plan has to state the order and the traps, because the Null renderer cannot show them:
   - The scissor persists, so each frame must call `rsxSetScissor` with the full screen before the background clear,
     and set it again after every `rsxSetSurface` (the surface is reset after each flip in `rsxtest`'s `flip()`).
     Otherwise frame 2 clears only the last digit's rectangle, or nothing.
   - `rsxSetClearColor` is needed before each colour change (background, then white); mask `GCM_CLEAR_R | G | B | A`
     (not `GCM_CLEAR_M`, which also clears Z/S). Colour value layout for `GCM_SURFACE_X8R8G8B8` is a 32-bit
     `0x00RRGGBB`/`0xAARRGGBB`; the plan names no values. Give constants (e.g. background and white) so the owner
     check "dark blue" and "white" is checkable by a reader of the code.
   - The scissor arguments are `u16`: `seg_layout` output is `int32`. Say that rectangles are clipped to the screen
     (and negative or oversized ones skipped) before the cast. `seg_layout` should also bound `digit_h` above (for
     example 4096) and return -1, or `n*w` can overflow `int32` (undefined behaviour) for huge values.
   - If the emulator's clear ignored the scissor, the owner would see an all-white screen; say what the implementer
     does then (stop and report, do not draw triangles, since those are 011).

6. **major: the frame-count semantics are ambiguous and can break the expected file (plan lines 77, 4-5; expected
   output in `checks.sh` line 70).** "`hello: frame <n>` when `n` is a multiple of 60": zero is a multiple of 60, so a
   counter that starts at 0 prints `hello: frame 0` and the expected file fails. Say the count starts at 1 for the
   first flipped frame (or is incremented before the test), that the on-screen number is the same `n` as the TTY
   number, and that `done after <n> frames` is the number of flips made (300). Also say that a START exit prints
   `done after <n> frames` through the same path as the test-build exit (one `quit` flag leaves the loop), because
   neither lane can press START.

7. **major: the START and Quit paths are verified only by `grep` (checks lines 87-89).** `grep -q BTN_START` and
   `sysUtilRegisterCallback` pass dead code or a comment. Fix at least: grep must not match comment lines, and the
   plan should state that the exit path is covered only by the owner (checks 2 and 5). Better: the test build could
   also request exit through the same `quit` flag code as the callback, but if that is too much, state the gap in the
   plan so nobody reads "agents verified exit".

8. **minor: `make clean` leaves the packages (plan lines 69-70, 106-108).** `rsxtest`'s `clean` removes `build`,
   `.elf`, `.self`, `.fake.self` but not `.pkg` and `.gnpdrm.pkg`. Step 2 builds the pkg in the repo folder; step 4's
   `make clean` then leaves two files that `checks.sh` line 127 reports. (They are git-ignored, so line 124's untracked
   scan misses them; the `find` catches them.) Fix: the Makefile's `clean` also removes `$(OUTPUT).pkg` and
   `$(OUTPUT).gnpdrm.pkg`, or step 2 builds in a `/var/tmp` copy as `checks.sh` does.

9. **minor: environment leakage.** `HELLO_TEST_FRAMES` is read from the environment ("exported, default empty", plan
   line 74). If set in the caller's shell, check 4's "normal" build becomes a test build and the 20 s run ends with
   `rpcs3: ok` instead of timeout. Fix: `checks.sh` runs the build in a subshell with `unset HELLO_TEST_FRAMES`, or
   the Makefile only takes it from the Makefile (`override`/`?=` before include) and the plan says so. Also a changed
   value does not rebuild existing objects (no dependency on the define): document `make clean` in
   `docs/hello-ps3.md`, or put the define in a generated header.

10. **minor: running the test Makefile without `PS3_REPO` gives a cryptic `include` error (plan lines 82-85).** Give it a
    default: `PS3_REPO ?= $(abspath $(CURDIR)/../../..)` would be wrong once the lane copies the folder to a temp
    dir, so keep it required but add `$(if $(PS3_REPO),,$(error set PS3_REPO ...))` before the `include`. The lane
    script's header comment ("a folder with a PSL1GHT Makefile and `source/`") and `docs/rpcs3.md` line 87 area say a
    test has its own `source/`; `hello_frames` has none. Update that comment in `tools/ps3-emulator-lane.sh`
    (in scope) and mention it in `docs/hello-ps3.md`, or the lane doc stays wrong.

11. **minor: determinism claim (plan line 116) is incomplete.** The test build's TTY does not depend on resolution only
    if nothing else prints: `rsxtest`'s `initVideoConfiguration` prints errors and `unknown aspect ratio` on odd
    states. Say the app prints nothing else on the success path, so the exact-match `.expected` holds. Resolution
    does change the geometry (960x1080 is `rsxtest`'s first choice, so 108-pixel digits; 576p gives 57); the host test
    should therefore run `seg_layout` at digit heights 48, 57, 72, 108 and check they stay on a 4:3 and 16:9 sized
    screen (the widest case is 10 digits: `10*h/2 + 9*h/4`, about 7.25 h, which fits 480p).

12. **minor: the owner checklist is unclear for a non-expert (plan lines 138-152).**
    - Check 1 says "counting up smoothly (about 60 a second)": a number that changes every frame is unreadable at
      60 Hz, so "digits readable" is the wrong question. Ask instead: "Do the left digits stay still while the right
      digits flicker, and does the number keep growing?" and add the wanted speed: "about 60 per second; slower is
      OK in RPCS3, tell me roughly how fast".
    - Menu names: say "File > Boot SELF/ELF" if that is what the installed RPCS3 shows (the plan and
      `docs/rpcs3.md` say "File > Boot"); tell the owner to use the entry that lets them pick a file, and to say what
      their menu shows if it is not there. The same for "Install Packages/Raps/Edats" versus "Install Packages".
    - RPCS3 on a Mac needs the PS3 firmware to boot most things; say the one-time install is in `docs/rpcs3.md`
      steps 1 to 6 and link it. Say the controller mapping: START has a keyboard key in RPCS3's pad settings (tell
      them to check Configuration > Pads), or the owner cannot test check 2.
    - Check 4: say where the game list entry shows ("Hello PS3", app id `HBKR00010`) and that installing takes
      seconds. If `hello.pkg` fails, say to try `hello.gnpdrm.pkg`. Ask them to report the exact error text.
    - Check 5: say HEN must be enabled again after each boot (if that is the owner's HEN), the USB stick must hold the
      `.pkg` in its root, and the installed game appears in the Game column after the package manager says done.
      Say what to do if the screen is black (resolution): report what the TV shows and the TV's own input mode.
      Add "PS button > Quit Game" result to the reported items (the plan has it in the text but not in "Report").

13. **minor: privacy and scope.** All fine in design: no names, SDK icon is not copied into the repo. Two points:
    (a) the `.pkg` embeds the SDK's `ICON0.PNG` and the SDK has no licence file (`docs/third-party.md` row 7);
    the plan keeps the package out of the repo and sends it only to the owner (decision 7), so say in the doc that the
    package is not to be redistributed. (b) `checks.sh` line 115's email regex scans the whole tree, including this
    folder and `docs/`: the implementer must not write anything shaped like an address (for example a USB or path
    example). Not a plan defect, but a likely accidental failure, so say it in the plan's Edge cases.

14. **minor: lane coverage.** `segments.c` is the first portable engine code and the AGENTS invariant stresses byte
    order. It has no data crossing machines, but a cheap extra assurance is to build the same `segments_test.c` in
    the big-endian lane (`tests/big-endian/` can include it); it catches signed shift or sign assumptions on the real
    PPC ABI. Optional; if skipped, keep `lanes:` as is.

## Notes
- Confirmed in this session: `rsxSetScissor`, `rsxSetClearColor`, `rsxClearSurface` (`rsx/commands_inc.h`), `GCM_CLEAR_*`
  (`rsx/gcm_sys.h`), `ioPadInit/ioPadGetInfo/ioPadGetData/ioPadEnd`, `padData.BTN_START`, `sysUtilRegisterCallback`,
  `sysUtilUnregisterCallback`, `SYSUTIL_EXIT_GAME`, `sysProcessExit` all exist; a C file using them builds with
  `ppu-gcc -mcpu=cell -Wall -Wextra -Werror` and PSL1GHT's headers (so `-Wextra -Werror` in plan line 80 is fine).
  `rsxtest`'s own source is C++ (`rsxutil.cpp`); `main.c`/`video.c` in C need `rsxMemalign`, `gcmSetDisplayBuffer`
  etc. taken from the C headers, which work in C.
- `ppu_rules` `%.pkg` rule makes `hello.pkg` and `hello.gnpdrm.pkg` in the same folder as the `.self` (confirmed in a
  probe), and works from a `Makefile` that includes another one (after the fix in finding 1).
- A program that never exits still gets its TTY lines out when RPCS3 is killed by the timeout (probe printed every 60
  loops, `rpcs3-run.sh ... 15` showed lines to frame 540 and ended `rpcs3: timeout`), so check 4's timeout design
  works; no `fflush` per line is needed.
- Check 7's allowed list does not include `.gitignore`, `docs/rpcs3.md`, or `docs/plan.md`; that is consistent with the
  plan's scope (but finding 10 touches only in-scope files).
- The probe folders are under `/var/tmp` only, nothing in the repo was changed except this file.
