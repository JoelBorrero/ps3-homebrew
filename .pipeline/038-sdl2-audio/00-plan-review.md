---
verdict: PLAN_CHANGES
ticket: 038
round: 1
---
# 038 plan review

Read against devkitPro's `libSDL2.a` (disassembled), the runtime, `apps/sdlrender`, `engine/` and 037's tests. No lane was
run. The mixing and conversion rules were also compared with the library's own object files, run under `qemu-aarch64`
(random samples, all ten formats).

Most of the plan is right about SDL. Three rules would make a wrong or hanging program as written, and several facts and
criteria need correcting. Every fix is a text change to the plan.

## Major

### 1. Closing replays old sound on the PS3, and the end of a drain is undefined
**Place:** "State", "Close, and ending `AUDIO`"; "On the PS3".

- The ring keeps 14 blocks ahead (74.7 ms) and the rule then waits 80 ms without writing. After 80 ms the reader is on the
  15th block, which was last written a lap (85.3 ms) earlier. `docs/input.md` ("Sound") already says unwritten blocks "play
  again". `sysUsleep` can only make the wait longer.
- Scenario: a program closes a device while a tone plays. One or more old blocks of the tone are heard after its end, at
  every `SDL_CloseAudioDevice`. Headless RPCS3 cannot show it, and the simulated device throws the samples away.
- The rule also does not say what is written when fewer frames are left than the host wants. The hook's contract is "writes
  them all before it asks again", and `audioblocks.h` keeps a cursor inside a block. A short write leaves a part-filled block
  with old samples in its second half. It also leaves the `audio <n> frames <f>` count open to interpretation.

**Replace the bullet's drain with:** "Close, and ending `AUDIO`: the device takes no new block. In a loop: ask the host how
many frames it wants; write exactly that many, from the frames of the last block still unused (through the converter, until
it needs an input frame that does not exist), then zeros; `rt_sdl_host_delay(10)`. The loop ends 80 ms (8 pieces) after the
first ask that wrote a zero, so the host is still fed silence while it plays what it holds. Then the host's device closes. The
lock count is ignored here." Add a unit test: every ask during a close is answered in full, and the last 3,000 frames written
are zeros.

### 2. D25 says a stall gives "a gap"; on the PS3 the last 85 ms loop
**Place:** "Decision for the log (D25)"; "On the PS3".

- `docs/input.md`: after a stall of more than about 85 ms "the 14 blocks already written play again and the stall is not
  counted" (about 1 in 16 is), because the read index is only known modulo 16.
- Scenario: a program loads a level for 2 s without calling SDL. The player hears the same 85 ms fragment about 23 times, not
  silence. The owner is asked to accept this decision, so its cost must be stated as it is.
- D25 also claims "one exception" for correct programs. There is another: a program that guards its shared data with its own
  lock (a C11 atomic spin lock, for example) instead of `SDL_LockAudio`. If it calls `SDL_GetTicks` while holding it, the
  callback runs on the same thread and spins forever.

**Replace D25's last sentence with:** "SDL lets a callback run at any moment outside a lock, so a correct program cannot tell,
with these exceptions: a program that makes no serving call for more than about 75 ms hears its last 85 ms repeated on the
PS3 until its next one (silence would need a second thread, in the backlog); one that waits for its callback without a
serving call waits forever; and one that guards data with a lock of its own, not SDL's, may hang if it makes a serving call
while holding it."
**Add to "On the PS3":** "`audioport.c` compares the time base with the last ask's. If more than 74 ms passed, it restarts the
ring just after the read index (`audio_ring_init`, then `next` = read + 1) instead of trusting the index modulo 16. It counts
these and prints one TTY line with the count at close." The owner then has something to report beyond "crackle". `engine/`
stays unchanged. The arithmetic belongs in `audioblocks.h`, where the unit test reaches it.

### 3. `SDL_Delay(0)` never serves
**Place:** "Making sound", the `SDL_Delay` bullet: "in pieces of at most 10 ms with a service after each".

- 0 ms has no pieces, so a loop `while (!done) SDL_Delay(0);` that waits for the callback never serves and hangs on every
  lane and on the PS3. On a Switch it yields and the callback runs. On the virtual clock no time passes either, so a service
  alone is not enough unless the service's own clock read moves it.

**Replace with:** "`SDL_Delay(ms)` with a device open: pieces of at most 10 ms, each `rt_sdl_host_delay(piece)` and then a
service; `ms` 0 is one piece of 0." Test: with the default device, a loop of `SDL_Delay(0)` reaches a second callback (each
service reads the clock, 1 us).

## Minor

### 4. The converter's deviation claim is wrong, and an exact rule is free
**Place:** "Each sample becomes a 16-bit one"; "Deviations".

Measured against the library's converters:

| Format | Plan's rule against the library |
|---|---|
| U8, S8, F32 | equal in every sample; the plan lists a deviation that is not there |
| S16, both orders | equal (a byte swap at most) |
| U16, both orders | differs by 1 in almost every sample; **not in the plan's list** |
| S32, both orders | differs by up to **2**; the plan says "the last bit" |

SDL sends every format but S16 through a float. The formulas below gave no difference on 200,000 or more samples a format,
with single float operations that x86-64 and PowerPC round the same way.
**Replace the U16 and S32 clauses with:** "U16: `(v - 32768) * 32767 / 32768`, toward 0. S32: `f = (float)(v >> 8) *
(1.0f / 8388607.0f)`, then as F32. F32: limited to -1..1, then `x * 32767.0f` as one float product, cut toward 0; NaN 0." Make
the deviation: "SDL's converters give -32768 or -32767 for a sample of exactly -1.0, depending on its place in the buffer;
this runtime always gives -32767. Rate conversion differs in quality."

### 5. `SDL_QueueAudio`'s checks are in the wrong order
**Place:** "`SDL_QueueAudio(dev, data, len)`: 0 for a len of 0; -1 if the device has a callback".

The library checks the callback before `len`, so a `len` of 0 on a callback device returns -1. Read in order, the rule returns 0.
**Replace with:** "-1 if the device has a callback; else 0 for a `len` of 0, without reading `data`; else copies ..."

### 6. `obtained` after a failed open is not stated
**Place:** "Opening".

SDL fills `obtained` with the desired spec and its defaults (`silence` and `size` too) before it looks at the name or for an
open device. It writes nothing if `AUDIO` is not running, `iscapture` is not 0, or `SDL_OpenAudio` finds device 1 open. For
more than 8 channels, `obtained` holds the copy with the freq and format defaults only. "Copied to `obtained` first" suits both
readings, and the criterion "`obtained` byte by byte" cannot be tested for failures. `desired` and `obtained` may also be the
same address.
**Add:** "`obtained` is written once `AUDIO` runs, `iscapture` is 0 and, for `SDL_OpenAudio`, device 1 is closed: the copy with
its defaults, `silence` and `size` stays there when the open then fails on the name, an open device or the host (over 8
channels: without the samples default, `silence` and `size`). `desired` is read whole before anything is written. A failed
`SDL_OpenAudio` with `obtained` NULL leaves `desired` alone."

### 7. "Delay in pieces with the same total" is false on the virtual clock
**Place:** acceptance criteria, "the simulated device"; "Host hooks", the default device.

`rt_sdl_host_ns` adds 1,000 ns at each read, and the simulated device reads it in `wanted`. `SDL_Delay(100)` with a device
open therefore moves the clock by 100 ms + 10 reads. The plan also does not say which hooks read the clock, yet the default
device in `sdl.c` and the lanes' `audio.h` must read it equally often to have "the default's timing".
**Add to the default's bullet:** "It reads the clock once in `open` and once in each `wanted`, never in `write` or `close`."
**Change the criterion to:** "delay in pieces: `rt_sdl_host_delay` gets the same total, and the virtual clock moves on by that
plus 1 us a service."

### 8. The `audio` lines pass with silence
**Place:** criterion on `audio.h`; `checks.sh` section 1.

Both lanes run the same runtime, and FNV-1a hashes of zeros differ by their count. If the callback were never called or the
queue never read, there would still be 3 equal-on-both-lanes, all-different lines.
**Change the line to** `audio <n> frames <f> loud <k> hash <16 digits>`, with k the frames in which either side's magnitude is over
1,000. In `checks.sh`, require k over 0 on each of the 3 lines (adjust both `grep`s and the `sed`).

### 9. The test build compiles `audioport.c` too
**Place:** "On the PS3"; "Host hooks".

`apps/sdlrender/Makefile` compiles every `source/*.c`. In the test build `audioport.c` and `audio.h` would both define the four
hooks, and the link fails with duplicate symbols.
**Add:** "`audioport.c` is empty under `SDLRENDER_TEST_FRAMES`; `guest.c` defines `RT_SDL_HOST_AUDIO` in both builds; `main.c`
includes `audio.h` in the test build, with `tests/switch-host/xlat_sdlaudio` on the include path. `xlat_sdlaudio/main.c` uses
`xlat_sdlinput/input.h`'s pads and quit script, as every PS3 test build does."

### 10. The port stays open if the program ends without closing it
**Place:** "On the PS3".

`main` returning, or `exit`, without `SDL_Quit` is common. The runtime calls `exit`, and `main.c`'s `done` then finishes the
video while the started port loops its ring (finding 2). Nothing calls `audioPortStop`, `audioPortClose` or `audioQuit`.
**Add:** "The first successful open registers an `atexit` that stops and closes the port if it is still open, without a drain."

### 11. `sdl_wrappers_test` has nothing to change
**Place:** last criterion; "Files in scope"; `checks.sh` sections 2 and 7.

It tests no audio, haptic or sensor flag. The one line that must change is in `sdl_input_test`: "an init of AUDIO, HAPTIC or
SENSOR stops". Excluding both `.expected` files from the unchanged check lets any of their other lines change unseen.
**Fix:** drop `sdl_wrappers_test` from the plan, the exclusion and `allowed`. For `sdl_input_test.expected`, check that
`git diff "$BASE"` removes only lines matching `AUDIO|HAPTIC|SENSOR|EVERYTHING`.

### 12. NaN from mixing F32 differs between the lanes
**Place:** "Mixing", F32.

`inf + -inf` gives a NaN with the sign bit set on x86-64 and clear on ARM and PowerPC. The library stores the NaN, since both limit
tests are false for it. A test of infinities in the mixer would then fail one lane, or leave the case out.
**Add:** "A result that is not a number is stored as `0x7fc00000`." (Known from the architectures, not measured here.)

## Nits
- **13.** "The Switch keeps two blocks ahead": `SWITCHAUDIO_PlayDevice` returns when the block it just added starts to play, so
  it is one block ahead of the next callback.
- **14.** SDL does not fill the buffer with silence before the callback; on a Switch it holds an old block. Keep the rule, but
  list it as a deviation.
- **15.** "Paused: silence" and the queue's "silence bytes": SDL uses the `silence` byte for both, so U16 gets `0x8080`, not `0x8000`. Say
  whether paused output is zeros or that byte.
- **16.** Give the added event's offsets: `which` 8, `iscapture` 12 (one byte).
- **17.** The `size` guest block: say that a full guest heap stops the program (`sdl_guest_alloc`), where SDL returns 0.
- **18.** "A close inside a callback stops" must name `SDL_Quit` and an `SDL_QuitSubSystem` that ends `AUDIO`. A close of a wrong
  id there does nothing.
- **19.** `qemu-aarch64` in the lanes container gave wrong vector results here (`cmlt` against zero returned `0x33333333`; the
  same code was right on a real ARM CPU). Do not take expected mixer values from SDL's vector code run there.

## Checked and right
- **Subsystems:** start and quit order; `AUDIO` implies `EVENTS` in both and holds no extra count; `SENSOR` holds one extra;
  haptic and sensor drivers are empty and succeed.
- **Devices:** driver and device names and counts, with their results for wrong arguments and without `AUDIO`; the added event.
- **Opening:** ids 1 and 2, one device at a time; default freq, format, channels and samples (integer steps; the 16-bit cut is
  not reached below 192,000); rounding to a power of two; format and samples in `obtained` for each flag; the flags of
  `SDL_OpenAudio`; `silence`, `size` and what is written to `desired`.
- **State:** status values; lock and unlock doing nothing on the callback's thread; queued size; clear; a close in a callback
  waiting forever.
- **Mixing:** all ten formats equal the library's one-at-a-time code, for volumes 1, 37, 64, 128, 255, -1, -128, 100,000 and both
  ends of `int`. The vector code of S16 and S32 was read and does the same. `SDL_MixAudio` uses the callback's format.
- **Nested run:** `c_nested`'s whole-`guest_cpu` save covers sp, x30, pc, flags and vectors; `sp` is aligned at any call. Serving
  at the end of a pump or present leaves no half-changed state behind.
- **Simulated device:** `ns * 3 / 62500` is 48,000 a second and cannot overflow; 3,584 is 14 blocks. With no device open, no
  hook runs, so existing clocks and hashes stay.
- **PS3:** one `audio_ring_due` an ask with the due list kept is right; `-std=c11` keeps GCC from fusing float operations.
- **Test program:** `-O2` turns `(float)x / 32768.0f` into a fixed-point `SCVTF`, which `recomp.py` supports.
- **`checks.sh`:** 87 names today, 22 in the plan.

## Verdict
`PLAN_CHANGES`: findings 1 to 3 before implementation; 4 to 12 are short text fixes worth folding in at the same time.
