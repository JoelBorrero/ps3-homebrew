---
verdict: APPROVE
round: 1
---
# Code review

No blocker, no major. 3 minors, 3 nits.

## Lanes run again
`checks.sh` was run once, whole, in the lanes container: `ALL CHECKS PASSED`. Its lanes:
- host: `bash tools/host-lane.sh` - 44 passed, 0 failed
- big-endian: `bash tools/big-endian-lane.sh` - 31 passed, 0 failed
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh` - 7 passed, 0 failed
- switch-ps3-emulator: `PS3_TESTS_DIR=tests/switch-ps3-emulator PS3_TIMEOUT=180 bash tools/ps3-emulator-lane.sh` with
  the four SDL tests - 4 passed, 0 failed

Also run, on a scratch copy, as `checks.sh` leaves out these users of the changed runtime: `nxhello_frames` and
`breakout_frames` (2 passed, 0 failed) and `tests/ps3-emulator/xlat_cthreads` (1 passed, 0 failed).

## Plan conformance
- Acceptance criteria met / missed: all met. No existing expected output changed.
- Out-of-scope changes: none.
- Owner's checks: empty (optional). This keeps the ticket In review and does not block the verdict.

## What was checked
- **Against the library (2.28.5, disassembled).** These agree with `sdl.c`: the axis rule (409; 8190; initial values
  -32768, -32767 and 32767; the second-change flag), the button rule, the Switch driver's update order and its separate
  pad state, init reading buttons and not axes, `SDL_InitSubSystem` and `SDL_QuitSubSystem` with the extra `EVENTS`
  counts, the wait loop with its signed end time, `SDL_EventState`'s flush only on a change, `SDL_PushEvent` stamping
  before the controller watcher runs (so the controller event is queued first and stamped later), the 8 added events
  whatever their state, both close counts, the button mapping, ticks and the counter.
  So does the sentinel: the pump replaces a queued one, a wait copies each one it passes into `*event`, a poll that takes
  it gives 0, and a NULL poll or wait counts as `sdl.c` does.
- **The expected file.** A new model, written from the plan and `input.h` alone, gives the same 213 event lines of the
  main loop, in the same order. The two `user` lines before it were checked by hand. The hashes cannot be checked that way.
- **Mutations** in a scratch copy: 32 of `sdl.c` against the host test, 3 of `padmap.h`, 1 of byte order. 28 of the 32
  fail the host test, all 3 of `padmap.h` fail theirs, and a native-order store fails the big-endian test while the host
  one passes. Of the 4 that survive: one changes nothing (the queue is also reset at the next start), one (the queue's
  compaction) is caught by `xlat_sdlinput`, and two are test gaps, below.
- **`checks.sh`'s correction** is right and weakens nothing: it names the two objects that the app builds, a missing one
  fails, and the symbol checks are unchanged.
- **`main.c`'s hooks**, by reading only: `len` 0 keeps the last data, an unplugged pad is forgotten, index 7 never reads
  the arrays, the nanoseconds and each delay piece fit their types, and with `VIDEO` running `SDL_WaitEvent` polls the
  sysutil callback about every 1 ms and ends with `SDL_QUIT`. No deadlock or busy loop found.
- **Deviations:** the stop for types above `0xFFFF` is right (the library looks only up to `0xFFFF`), and so is leaving
  out `SDL_JoystickOpen`'s clock read (only the virtual clock could show it). For `SDL_QuitSubSystem`, see below.

## Findings
### [minor] No test covers a wait whose clock passes the end without landing on it
- Where: `translator/runtime/sdl.c:1302`, `tests/host/sdl_input_test.c:589`
- Failing scenario: the code is right today. Change `if (!left || left >> 31)` to `if (!left)` and the unit test still
  passes: the virtual clock moves 1 ms at a time and always lands on the end. With a real clock that skips a
  millisecond, `SDL_WaitEventTimeout` would then go on for up to 49 days. The plan names this signed comparison as an
  edge case.
- Suggested fix: a case where the clock jumps past the end during the wait, for example the running hook adding 10 ms to
  `sdl_clock` at one pump, expecting 0.

### [minor] `SDL_QuitSubSystem` stops for subsystems that can never be running
- Where: `translator/runtime/sdl.c:1404` (through `rt_sdl_SDL_QuitSubSystem`)
- Failing scenario: a game without sound that ends with `SDL_QuitSubSystem(SDL_INIT_EVERYTHING)`, or calls
  `SDL_QuitSubSystem(SDL_INIT_AUDIO)` in shared clean-up code, stops with exit 3. In SDL a count of 0 is left alone.
  `SDL_Quit` is not affected. The behaviour follows the plan's "accepted flags" and is documented, so it is a choice to
  revisit, not a mistake.
- Suggested fix: ignore the three flags when quitting, but keep `AUDIO`'s implied `EVENTS` (the library has it). Or put
  it in the backlog for the audio ticket.

### [minor] The PS3 delay polls the system only every 1,000,000 ms
- Where: `apps/sdlrender/source/main.c:118`, `docs/sdlrender.md:94`
- Failing scenario: a program in `SDL_Delay(60000)` when the owner picks "Quit game" in the PS button menu: no callback
  runs for the rest of the minute, because the first piece is 16.7 minutes long. The callback between pieces is in effect
  never reached. The program could not end earlier anyway, as the delay must finish, but the system gets no answer
  meanwhile. This is the plan's own number. What a real PS3 does then was not tested.
- Suggested fix: pieces of about 100 ms.

### [nit] `SDL_EventState(type, 0)` on a disabled type is not tested
- Where: `translator/runtime/sdl.c:1317`
- Dropping `&& old`, so that it flushes again, passes the unit test. The library does not flush there, and the docs say so.
- Suggested fix: disable a type, push an event of it, disable it again, and expect the event.

### [nit] Enabling `SDL_TEXTINPUT` stops the pads on a Switch, not here
- Where: `docs/translator.md`, "Deviations from SDL"
- The Switch driver skips a joystick's update while `SDL_IsTextInputActive`. Text input is out of scope.
- Suggested fix: one line in the list of deviations.

### [nit] Comment layout
- Where: `apps/sdlrender/Makefile:8`, `apps/sdlrender/source/main.c:21`
- A 135-column comment line, and "Byte order", once its own paragraph, now runs on from the sentence before it.
- Suggested fix: wrap the first and start a new line at the second.

## Not verified
- The real pad, clock and delay hooks have never run: they are compiled and linked, and the pad conversion is tested on
  the host. What `ioPadGetData` gives while the PS button menu is open, so whether a held button can stay held there, is
  unknown; Switch Breakout reads its pads the same way.
- The rules were compared with the library's code, not with SDL2 running on a Switch.
- Buttons 16 to 23's threshold is the project's choice and was not compared with a Switch's.
