---
verdict: APPROVE
round: 1
---
# Code review

## Lanes run again
`PRIVATE_WORDS=<word list> bash .pipeline/038-sdl2-audio/checks.sh`, once, in the lanes container: `ALL CHECKS PASSED`, exit 0.
- host: `bash tools/host-lane.sh` - 46 passed, 0 failed
- big-endian: `bash tools/big-endian-lane.sh` - 33 passed, 0 failed
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh` - 8 passed, 0 failed
- switch-ps3-emulator: `PS3_TESTS_DIR=tests/switch-ps3-emulator PS3_TIMEOUT=180 bash tools/ps3-emulator-lane.sh` with the
  five SDL programs - 5 passed, 0 failed. I did not see this count myself: `checks.sh` deletes its logs, and passes only
  if the lane's last line says so.
- The same run built the `sdlaudio` package and passed the scope and personal-data scans.

## Plan conformance
- Acceptance criteria met / missed: all met.
- Out-of-scope changes: none. `engine/` is unchanged. In `sdl_input_test.expected` only the line about `AUDIO`, `HAPTIC` or
  `SENSOR` went.
- Owner's checks: optional listening, still empty. It does not block the verdict.
- The report's deviations are acceptable, and each is in the docs or the report.

## Checked beyond the lanes
- **The expected samples.** A separate model in Python, written from the plan's rules and the test program's source and
  sharing no code with the runtime, gives the same three `audio` lines (frames, loud and hash), callback counts (25 and 14),
  levels and queued sizes as `xlat_sdlaudio.expected`.
- **The library.** `open_audio_device`, `SDL_OpenAudio`, `SDL_RunAudio`, `close_audio_device`, the queue's drain and the Switch
  driver's open, disassembled from `libSDL2.a`, agree with the code: check order, defaults, when `obtained` is written, what
  the allowed flags do, `silence` bytes, and the wait of two blocks at a close.
- **Mutations** in a scratch copy: 20 small faults in `sdl.c` and 3 in `audioblocks.h`. The unit tests catch 21 of the 23;
  finding 3 has the other two.
- **`audioport.c`** compiled against a stub of the audio calls: each of the four failures is undone in the right order and
  gives 0; close and reopen work; left and right are in order; block 0 and block 15 stay untouched at the start; a 200 ms gap
  restarts the ring and is counted; the `atexit` closes an open port once. It is registered after `main.c`'s `done`, so it
  runs first.
- **Sanitizers**: `sdl_audio_test.c` with address and undefined behaviour checks: no report, same output.
- **The nested callback**, read: the buffer is a runtime-owned heap block, no pointer that a callback can free is kept, a
  close, `SDL_Quit` or `AUDIO`'s end inside it stops, and every wrapper reads its arguments before or after the restore.

## Findings
### [minor] 1. A close never returns if the host stops wanting frames
- Where: `translator/runtime/sdl.c:861`, `sdl_audio_close` (the `for (int left = 0; left != 1;)` loop)
- Failing scenario: the count of 8 starts only after an ask that wrote a zero. If the port's read index stands still, the ring
  stays full, `rt_sdl_host_audio_wanted` gives 0 for ever and nothing is written. Reproduced on the host with a device that
  wants 0: the close was still running after 5 s. The same holds for `SDL_Quit`. I know of no way a started port stops on a
  PS3, so this is not proven reachable; it is the plan's own rule. A device that is locked, paused or was never served closes
  normally (tested).
- Suggested fix: also end the loop after 100 asks in a row that wanted 0 frames (1 s). At 10 ms a piece a working device wants
  at least one block at nearly every ask, so no lane's output changes. Add it to the rule in `docs/translator.md` and a unit test
  with `want = 0`. Or put it in the backlog.

### [minor] 2. `SDL_Delay` with a device open lasts longer than asked, and the docs do not say so
- Where: `translator/runtime/sdl.c:926`, `rt_sdl_SDL_Delay`; `docs/translator.md`, "Deviations from SDL"
- Failing scenario: each piece sleeps its full 10 ms and then runs the service, whose time is not taken off. If making the sound
  takes a tenth of the time, `SDL_Delay(1000)` on the PS3 takes about 1.1 s; on a Switch the callback runs beside the delay. The
  virtual clock hides it. The plan asks for exactly these pieces, so the code conforms.
- Suggested fix: add one line to the deviations, and a backlog item to take the elapsed time off if the owner hears or sees it.

### [nit] 3. Two rules that `sdl_audio_test.c` does not pin
- Where: `tests/host/sdl_audio_test.c:900` (`states`) and `:1164` (`mixing`)
- Two mutations pass both unit tests. (a) A paused block filled with 0 instead of `silence`: a paused `AUDIO_U8` device would put out
  -32767. The switch-host lane does catch this one, through the third hash. (b) `sdl_volume` with a 64-bit product: "products
  wrap at 32 bits" is checked nowhere.
- Suggested fix: a paused U8 device's frames are 0; one S16 mix with a volume over 65,536.
