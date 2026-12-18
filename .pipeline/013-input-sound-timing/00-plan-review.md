---
verdict: PLAN_CHANGES
round: 1
---
# Plan review: 013 Input, sound, timing

## What was measured
All runs were in the lanes container (`ps3-homebrew-lanes`, the PS3 SDK from `tools/ps3dev-env.sh`, RPCS3 through
`tools/rpcs3-run.sh`). The experiments were in `/scratch/pr013` and are not in the repo.
- **Audio in RPCS3 headless (the lane's config: HLE, no firmware, Null audio).** A probe that calls `audioInit`,
  `audioPortOpen` (2 channels, 8 blocks, `AUDIO_PORT_INITLEVEL`, level 1.0), `audioGetPortConfig` and
  `audioPortStart`, then polls `*readIndex` for 2 s, got:
  `audioInit 80010002` (RPCS3 log: `'cellAudioInit' failed with 0x80010002 : CELL_EINVAL`), then
  `audioPortOpen 80310703` (`CELL_AUDIO_ERROR_NOT_INIT`). RPCS3's audio thread did start (`cellAudio initializing.
  Backend: Null`, `sampling_rate=48000`), but the guest cannot initialise it. Two changes did not help:
  `sysModuleLoad(SYSMODULE_AUDIO)` first (it fails with `0x800120ff`, `CELL_SYSMODULE_ERROR_FATAL`, because
  `external/libaudio.sprx` needs firmware), and a copy of `rpcs3-run.sh` that also forces `libaudio.sprx:hle`. **The port
  never opens, so the read index could not be measured.**
- **Pads in RPCS3 headless.** Right after `ioPadInit(7)`: `ioPadGetInfo` gives `max 7 connected 0`. The first
  `ioPadGetData(0)` returned `0x80121107` (no device). The next one returned 0 with `len 8`, buttons `0000 0000` and all
  four sticks at 128. After that it gave `len 0` (unchanged). After 0.5 s: `connected 1, status 1 0 0 0 0 0 0`, and every
  read gave `len 0`. So pad 0 connects a few frames after init, `len 0` means "no change", and sticks rest at 128.
- **Linking.** Every app's Makefile compiles all of `engine/ps3/*.c` (hello, triangle, sprites, basics3d and split
  list `engine/ps3` in `SOURCES`, and none links `-laudio`). In a copy of the repo with a one-function
  `engine/ps3/audio.c` that calls `audioInit`, `make -C apps/split` fails:
  `undefined reference to 'audioInit'`.
- **Frame time in RPCS3 headless.** Split-Screen's normal build in the lane: `frame time avg 16554 us`, `16664 us`,
  `16680 us` per 120 frames, so 300 frames take about 5 s.
- **Timebase.** `sysGetTimebaseFrequency()` is 80,000,000 in RPCS3 (79,800,000 on a real PS3). `__gettime()` was
  about 1.2 M ticks at program start.
- **Float determinism across lanes.** A float accumulate loop hashed the same on x86-64 `gcc -std=c11` and on
  `powerpc64-linux-gnu-gcc -std=c11 -mcpu=cell` (`52e69773`). With `-std=gnu11` the result differs (`dbba292a`):
  GCC contracts the operations into `fmadd`.
- **Lane counts.** The host lane has 5 `.c` files and 17 folders (22), plus 3 new = 25. The big-endian lane has 3 and
  17 (20), plus 1 = 21. The emulator lane has 6 folders, plus 1 = 7. All three planned totals are right.

## Findings

### [blocker] The emulator test and the normal-run check need an audio port that RPCS3 headless cannot open
- Where: Decisions 5 and 7; Acceptance criteria 3 and 4; `checks.sh` section 2 (`input_frames.expected`) and section 3
  (`input: audio port open`, no `input: error`).
- Why: as measured above, `cellAudioInit` returns `CELL_EINVAL` in the lane's RPCS3, and `audioPortOpen` returns
  `NOT_INIT`. The app would print `input: error audio audioInit 80010002` and never `input: audio port open`. The
  blip never finishes, so the test always ends `sound not finished`. `input_frames` and checks section 3 fail every
  time. No implementation can pass them without firmware, and the lane is firmware-free by design (D16,
  `docs/rpcs3.md`).
- Suggested change: make the lane test check what the lane can show. Pick one:
  - (a) The expected TTY holds the measured failure line (`input: error audio audioInit 80010002`) followed by
    `input: done after 300 frames, sound not finished`. This proves the app survives with no sound.
  - (b) Better: the test build drives `audio_pump`'s block arithmetic against a fake read index when the port fails.
    This tests the ring logic, not RPCS3.
  
  Either way, the mixer's finish rule stays in the host lane. "The port opens and consumes blocks" moves to the owner's
  checks (RPCS3 with firmware on the Mac), with the TTY line as evidence. Change the normal-run check to accept that
  error line, or to require it. Record the RPCS3 limit in `docs/input.md` and `docs/rpcs3.md` (Limits).

### [blocker] `engine/ps3/audio.c` breaks the build of every other app
- Where: Decisions 4 and 5 (file placement); `checks.sh` section 3 (builds all six apps, and requires
  `apps/hello` to `apps/split` to stay unchanged).
- Why: the other five apps compile every `.c` file in `engine/ps3`, and none of them link `-laudio`. Measured: split
  fails to link with `undefined reference to 'audioInit'`. The plan forbids touching those Makefiles, so
  checks section 3 can never pass. (`pad.c` only needs `-lio`, which every app already links.)
- Suggested change: put the PS3 audio and pad back ends where only `apps/input` compiles them. Either use
  `apps/input/source/`, or use a new folder such as `engine/ps3/sound/` that only `apps/input/Makefile` lists in
  `SOURCES`. Update "Files in scope", the `checks.sh` allowed-paths regex, the file list and the
  `src=` grep list to match. Alternatively, allow adding `-laudio` to the five Makefiles, but that changes
  apps that are out of scope.

### [major] Pump lead too short for the owner's RPCS3 frame rate; no rule for underrun recovery
- Where: Decision 5; owner's check 3.
- Why: filling at most 4 blocks ahead covers 21.3 ms. RPCS3 on the owner's Mac ran at 25 ms per frame
  (012 summary) and 25 to 29 ms (016 summary). That is longer than the lead, so the port replays stale blocks
  every frame, and check 3 ("without crackles or gaps") will fail there. The plan also does not say what the pump
  does when the read index has passed the last written block. Without a rule it keeps writing behind the reader,
  so the glitch lasts.
- Suggested change: use `AUDIO_BLOCK_16` and fill up to `numBlocks - 2` ahead. That is 14 blocks, 75 ms, enough
  for frames up to about 70 ms. Alternatively, keep 8 blocks and fill 6 ahead (32 ms), and record that frames
  slower than that will glitch. Define the ring precisely:
  - `*readIndex` is the block being read now, 0 to numBlocks-1, and wraps.
  - The pump writes blocks `read+1 ... read+lead` modulo numBlocks and never writes block `read`.
  - When the next block to write is no longer ahead of `read`, the pump re-syncs to `read+1` and counts an underrun
    (TTY in the normal build).
  - The pump zeroes the whole port buffer before `audioPortStart`.
  
  Put this arithmetic in a portable function with a host test, because the emulator cannot test it (first finding).

### [major] Presses are lost on frames that run no logic step
- Where: Decision 6 Logic ("pressed bits are handed to the first logic step of that frame only").
- Why: frames are not exactly 1/60 s. The lane measured 16,554 to 16,680 us against a 16,667 us step, so a frame
  with 0 steps due comes every few hundred frames, and often with jitter. A press read on such a frame goes to no step
  and is lost. A quick tap of X or a D-pad tap then does nothing. 017's replays will build on this rule.
- Suggested change: OR each frame's `pressed` and `released` into a pending mask. The first logic step that runs
  consumes the mask and clears it. Add a host test: a press on a frame with 0 steps reaches the next step.

### [major] `checks.sh`'s floating-point greps fail on ordinary comments and on the rest of `mixer.c`
- Where: `checks.sh` section 1, the `awk '/synth_blip *\(/ ...' | grep -qE '(float|double|sin|cos)'` line and the
  `grep -qE '(float|double)' engine/src/fixedstep.c engine/src/input.c` line.
- Why: there are two problems.
  - The awk range starts at the first `synth_blip(` anywhere in `mixer.c`, such as a file-header comment or a
    forward declaration. It ends at the first `^}`, so it can take in `mixer_render`, whose output is `float *`.
  - `sin` and `cos` match inside words: "using" (the plan's own wording, "using an integer phase accumulator"),
    "since", "rising", "cost". In the same way, a comment such as "no floating point" in `fixedstep.c` fails the
    second grep.
  
  A correct implementation fails the check.
- Suggested change: start the range at the definition line (`/^[a-z].*[^a-z_]synth_blip *\(/`, the first line
  without a trailing `;`). Strip comments before grepping (for example with `gcc -fpreprocessed -dD -E` or a
  small sed). Match whole words: `\b(float|double|sinf?|cosf?)\b`.

### [minor] Stick mapping and pan law are not exact enough to pin test values
- Where: Decisions 1 and 3.
- Why: the host tests and the big-endian checksum need exact numbers. "Grows linearly" does not fix the value
  at 153, and "pan linear" does not say whether the centre is 0.5 + 0.5 or 1.0 + 1.0, or how `gain*pan` is rounded.
- Suggested change: write the formulas. For example, `raw >= 153` maps to `(raw - 152) * 1000 / 103`, `raw <= 103`
  maps to `-(104 - raw) * 1000 / 104`, and the pan gains are `l = gain * (256 - pan) / 512`, `r = gain * (256 + pan) / 512`
  in int32. Do the mixing in int32 and convert to float once (`/ 32768.0f`). The result is then exact on any
  compiler: the lanes match only because both use `-std=c11`, and PSL1GHT's `gnu` default fuses to `fmadd` (measured).

### [minor] The PS3 pad mapping is untested and the raw state after reconnect is ambiguous
- Where: Decision 4.
- Why: the planned code has to place several values correctly:
  - `PAD_CTRL_*` bits: `button[2]` (SELECT bit 0 to LEFT bit 7) and `button[3]` (L2 bit 0 to SQUARE bit 7).
  - The stick offsets: right stick in `button[4]` and `[5]`, left stick in `[6]` and `[7]`.
  
  Swapping the left and right sticks is an easy mistake, and only the owner would see it. "Keeps its last buttons" on
  `len 0` does not say whether those are the buttons from before a disconnect.
- Suggested change: add a portable `input_from_pad(uint16_t d1, uint16_t d2)` that maps the bits, with a host test.
  Read the sticks from the named fields (`ANA_L_H` and the others). Clear a pad's stored raw state when it
  disconnects. Measured: the first read after connecting returns `len 8` with the full state, and later reads return `len 0`.

### [minor] PS3 clock conversion and `hz` range
- Where: Decision 2; Edge cases (Fixed step).
- Why: the conversion from `__gettime()` to `now_us` is not specified.
  - `ticks * 1000000` overflows u64 after about 230 s of timebase (80 MHz).
  - `ticks / (freq / 1000000)` truncates 79.8 to 79 on a real PS3, which is about 1 % fast and affects owner's
    check 7.
  
  Separately, the overflow claim ("any gap under 2^64 / 240") assumes `hz <= 240`, but nothing refuses a larger `hz`.
- Suggested change: convert as `(ticks / freq) * 1000000 + (ticks % freq) * 1000000 / freq`, or use
  `sysGetCurrentTime`. Refuse `hz` outside 1 to 1000 in `fixedstep_init` and add a test for it. Restate the bound as
  "the gap is capped at 10 s, so `acc` stays below `10^7 * hz + 10^6`".

### [nit] Scope
The ticket covers three portable modules, two PS3 back ends, an app, four tests and docs. That is large but
coherent. If the audio ring logic moves into a portable, tested function (finding 3), the PS3 audio file stays thin.

## Verdict
PLAN_CHANGES. The two blockers are measured: the lane cannot open an audio port, and `engine/ps3/audio.c` breaks
linking for the other five apps. Both need plan and `checks.sh` changes before implementation. The two majors
(pump lead and underrun, lost presses) and the check-script false failures should be fixed in the same revision.
