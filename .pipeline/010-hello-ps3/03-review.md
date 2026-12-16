---
verdict: APPROVE
round: 1
---
# Code review

## Lanes run again
- checks: `PRIVATE_WORDS=<private word list> bash .pipeline/010-hello-ps3/checks.sh` - tail: `ALL CHECKS PASSED`, exit 0
  (the script prints nothing else on success; it includes the host lane, the emulator lane with 2 passed, and the
  `make` / `make pkg` / `rpcs3-run.sh ... 20` run in a copy under `/var/tmp`).
- host and ps3-emulator lanes are inside checks.sh (checks 2 and 3); I did not run them separately.
- Own probes (all under fresh `/var/tmp` folders, removed afterwards; `git status` clean, no build output in the repo):
  `seg_layout` built with `-fsanitize=undefined` at extreme centres; host lane killed with SIGTERM mid-test; `make`
  then `HELLO_TEST_FRAMES=300 make` in one folder.
- A safety check blocked nothing.

## Plan conformance
- Acceptance criteria met / missed: all met as far as an agent can see. I compared `video.c` and `main.c` with
  `rsxtest` line by line: resolution list and `videoConfigure` arguments, `X8R8G8B8` surface, label wait, flip
  mode, display buffers (64-byte aligned, pitch `width * 4`), `flip()` order (wait and reset, or just reset on the
  first flip, then `gcmSetFlip`, flush, `gcmSetWaitFlip`), the render target set for the buffer being drawn, host
  buffer 128 MiB at 1 MiB alignment, command buffer 512 KiB, `ioPadInit(7)` with the status check every frame,
  `SYSUTIL_EXIT_GAME`, `sysUtilCheckCallback` once per loop. All match. Clear colour `0xff102040` is ARGB, which
  suits `X8R8G8B8`; the scissor is reset before every background clear and set again after `rsxSetSurface`; clipping
  to the screen happens before the `u16` casts, so rectangles partly off screen cannot wrap. Exit order is wait for
  RSX, unregister the callback, end the pads, flush, `sysProcessExit(0)`.
- Out-of-scope changes: none. The two deviations in the report (unindented diff in the lane output, the Host row's
  wording) are fine.
- Owner's checks: pending; they keep the ticket In review and do not block this verdict.

## Findings
### [minor] A stale test build is reused when `HELLO_TEST_FRAMES` changes
- Where: `apps/hello/Makefile:41-44` (the `-DHELLO_TEST_FRAMES` flag), `docs/hello-ps3.md:23-24`
- Failing scenario: `make -C apps/hello`, then `HELLO_TEST_FRAMES=300 make -C apps/hello` (or the reverse): I ran it
  and make says `hello.self is up to date`, so the value is not applied. Someone who builds a test build in
  `apps/hello` and then sends the owner `hello.self` gets the wrong program, or an owner build that stops at 300
  frames. The emulator lane is not hit (it builds a fresh copy of another folder every time), and the doc only warns
  about an exported variable.
- Suggested fix: add one sentence to the doc: run `make clean` when you change `HELLO_TEST_FRAMES`. (A real fix, a
  flag file that the objects depend on, is more than this ticket needs.)

### [minor] The owner will probably see stretched digits, and the checklist does not say so
- Where: `apps/hello/source/video.c:27-28` (960x1080 is first in the list, as in `rsxtest`), `docs/hello-ps3.md:41-42`
  (checklist 1)
- Failing scenario: on a 1080 TV the PS3 usually accepts `VIDEO_RESOLUTION_960x1080`, so the buffer is 960x1080 and is
  shown 2:1 wide. Digits are 54 x 108 in the buffer and about 108 x 108 on screen: readable but fat. The owner asked
  "do the digits look like digits" may report a failure for what is only the plan's accepted resolution choice.
- Suggested fix: add to checklist 1 "on a 1080 TV the digits may look about twice as wide as tall; that is expected
  for now", or have `video_init` prefer 720 (a later ticket decides the resolution).

### [minor] `seg_layout` has signed overflow for extreme centres
- Where: `engine/src/segments.c:41, 45, 53, 54`
- Failing scenario: `cx = INT32_MAX` or `cy = INT32_MAX` or `cx = INT32_MIN` with `digit_h` 10000: UBSan reports
  `signed integer overflow` in the additions (undefined behaviour). The app only passes the screen centre, so nothing
  fails today, but the header does not say the centre must be in a sane range and the function is meant to become an
  engine API.
- Suggested fix: say in `segments.h` that the result must fit in `int32_t` (centre within about +-2^30), or compute
  in `int64_t` and return -1 when a rectangle does not fit.

### [nit] The owner is never told where the files come from
- Where: `docs/hello-ps3.md:49-53` (RPCS3 and HEN sections), checklist
- Failing scenario: a non-expert reads "pick `hello.self`" with no file. The plan (decision 7) says the files are
  sent in the chat; the doc and the report's checklist never say it.
- Suggested fix: one line at the top of "Checklist": "The main session sends you `hello.self`, `hello.pkg` and
  `hello.gnpdrm.pkg` in the chat."

### [nit] `video_init` leaks the host buffer on its error paths and `video_finish` has no timeout
- Where: `apps/hello/source/video.c:84-88, 100-113`
- Failing scenario: none that matters: every error path ends in `sysProcessExit(1)`, and `rsxFinish` waiting forever
  is the same as in `rsxtest`. Noted only because nothing is drawn in the emulator lane, so a stuck `video_finish`
  would show as `rpcs3: timeout` with the frame lines, as the normal run does, rather than as a failure; the test
  build, which must print `done after 300 frames`, would catch it.
- Suggested fix: none needed.

### [nit] Not verifiable here, for the owner's run
- The scissored clear on a real RSX (the emulator draws nothing), and the clear honouring the default colour mask:
  `rsxtest` sets the colour mask and viewport in its `setDrawEnv`, but the PSL1GHT `blitting` sample clears the same
  way as this program without setting either, so the omission looks safe. If the real PS3 shows a plain dark blue
  screen with no digits, the first suspect is the scissored clear; if it shows black, the colour mask. Worth one
  line in the report's doubts, not a change.

## Things I checked and found fine
- Host lane script: quoting, arrays, `timeout -k 5`, exit 124/137 as timeout, exit 2 for setup problems, cleanup with
  `trap ... EXIT` (verified: killed with SIGTERM it removed its temp folder), relative test arguments, default tests
  found from the script's folder.
- `seg_layout`: 10 digits fit `digits[10]`; `max` and `digit_h` error cases write nothing; count is computed before
  any write.
- Makefile: included from `tests/ps3-emulator/hello_frames` with an absolute `HELLO_DIR`; `make clean` removes
  `build/` and all five output types (checked in my copy: only `Makefile` and `source` were left).
- `AGENTS.md` Host row and the PSL1GHT row in `docs/third-party.md` are accurate (the row notes the SDK's default
  `ICON0.PNG`); no personal data or email-shaped text found in the diff.
- Pads connecting mid-run (status read every frame), START held at launch (documented), `frames` wrap (never reached).
