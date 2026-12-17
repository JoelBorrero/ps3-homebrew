---
status: done
base_sha: e1e251a
rounds: 1 of 3
---
# 010: Hello PS3

**Goal:** the first PS3 program of our own: clear the screen every frame, show and print the frame count, and exit
on START or Quit, or after 300 frames in a test build; and the host lane.

## What changed
- **`apps/hello`.** A dark blue screen with the frame count in white seven-segment digits in the middle, each digit
  a tenth of the screen tall, drawn only with scissored RSX clears (no shaders, text or assets). It prints
  `hello: start`, `hello: frame <n>` every 60 frames and `hello: done after <n> frames` to the TTY, and exits on START
  (any of 7 pads) or Quit Game from the PS button menu. `make -C apps/hello` builds `hello.self`; `make pkg` builds
  `hello.pkg` and `hello.gnpdrm.pkg` ("Hello PS3", `HBKR00010`). `HELLO_TEST_FRAMES=300` makes the test build.
- **`engine/src/segments.c`.** Portable C11: `seg_layout` turns a number into the rectangles of its digits, with
  exact geometry documented in `engine/include/engine/segments.h`.
- **Host lane.** `bash tools/host-lane.sh` builds each test in `tests/host/` with the host's `gcc` and runs it:
  `host lane: 1 passed, 0 failed`. `AGENTS.md` names it as the Host lane's command.
- **PS3 emulator lane.** It now also runs `tests/ps3-emulator/hello_frames` (the test build, compared with its
  `.expected`): `ps3-emulator lane: 2 passed, 0 failed`. The lane exports `PS3_REPO` so a test can include a
  `Makefile` from the repo.
- **`docs/hello-ps3.md`.** Build, what it shows, RPCS3 on the Mac, a PS3 with HEN, and the owner's checklist.

## Decisions
- The frame count is drawn as rectangles cleared with the RSX scissor, the simplest drawing with no assets; the
  digit layout is portable C with host tests, the PS3 code only clears rectangles.
- START exits (CROSS is left for games); Quit from the PS button menu exits too.
- The app's `Makefile` can be included from another folder (its own folder captured before `ppu_rules`, absolute
  paths in `VPATH` and `INCLUDE`), which is how the emulator lane builds the test build.
- The owner gets builds as files in the chat, never in the repo; the packages embed the SDK's default icon.
- The video mode is the first the TV offers from 960x1080, 720p, 480 and 576, as in PSL1GHT's `rsxtest`; in
  960x1080 the digits look stretched sideways.

## Deferred
- The real-PS3 check (checklist item 5) waits until it is known whether the target PS3 can run HEN (`backlog.md`).

## Lanes and results
- host: `bash tools/host-lane.sh` printed `host lane: 1 passed, 0 failed`.
- ps3-emulator: `bash tools/ps3-emulator-lane.sh` printed `ps3-emulator lane: 2 passed, 0 failed`.
- The ticket's checks script printed `ALL CHECKS PASSED` for the implementer, the adversary and the main session.
- real-ps3: not run yet (see Deferred).

## Owner's checks and results
Run by the owner in RPCS3 on the Mac, with PS3 firmware 4.93 installed there (outside the repo), started from the
game list with the owner's normal RPCS3 settings.
1. RPCS3 picture: passed. A dark blue screen with white counting digits in the middle (seen at 2925, then 3540).
2. Exit with START: passed. RPCS3 went back to its game list.
3. TTY: passed. The last line was `hello: done after 3790 frames`.
4. Install `hello.pkg` in RPCS3: passed. "Hello PS3" starts from the game list.
5. Real PS3: skipped, not tested (HEN on the target PS3 is still an open question).

## Plan doc update
none
