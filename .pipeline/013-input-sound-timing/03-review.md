---
verdict: APPROVE
round: 1
---
# Code review

Reviewed `git diff a66f475 -- . ':(exclude).pipeline/013-input-sound-timing'` (docs/rpcs3.md, docs/third-party.md)
and the untracked files from `git ls-files --others --exclude-standard` (apps/input, engine/src/{input,fixedstep,mixer}.c,
their headers, engine/ps3/extra/{pad,audio}.{c,h}, the four tests, input_frames, docs/input.md). The tree reviewed
is the one after the main session's rename to `engine/ps3/extra/`; no `#include_next` is left anywhere.

## Lanes run again
All in the lanes container, in a copy of the working tree under /scratch/r013 (the repo itself was not built in).
- host: `bash tools/host-lane.sh` - `host lane: 25 passed, 0 failed` (PASS fixedstep_test.c, input_test.c, mixer_test.c).
- big-endian: `bash tools/big-endian-lane.sh` - `big-endian lane: 21 passed, 0 failed` (PASS mixer_bytes.c).
- ps3-emulator: `bash tools/ps3-emulator-lane.sh` - `ps3-emulator lane: 7 passed, 0 failed` (PASS input_frames and
  the six earlier tests).
- checks: `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/013-input-sound-timing/checks.sh` -
  `ALL CHECKS PASSED` (includes the normal input.self run in RPCS3 until `rpcs3: timeout` with
  `input: error audio audioInit 80010002` as the only error line, the six app builds and `make pkg` in a copy, and the
  scope check).

## Plan conformance
- Acceptance criteria met / missed: all agent criteria met (the three lane totals, the app builds with
  `-std=c11 -fasm -Wall -Wextra -Werror`, the normal run, checks.sh). The owner's checks are empty.
- Verified by reading, against the plan and PSL1GHT's headers in the SDK:
  - **Audio ring** (`engine/src/mixer.c:78-97`): `ahead = (next - read - 1) & mask`; 0 to lead-1 writes blocks up to
    `read + lead`, `ahead == lead` is a full ring (no underrun), anything above is overtaken (`next` restarts at
    `read + 1`, one underrun). Never writes block `read`. The full-vs-overtaken rule deviates from the plan's literal
    wording, correctly (the literal rule would count a full ring as an underrun every idle frame); documented in
    `mixer.h` and the report, host-tested (full ring, wrap, reader on `next`, reader 15 blocks on, the app's
    3-blocks-a-frame reader for 1,000 frames).
  - **Port buffer layout** (`engine/ps3/extra/audio.c`): block `x` at `audioDataStart + x * 2 * AUDIO_BLOCK_SAMPLES`
    floats, as `audio/audio.h` describes; `readIndex` (a `u32` address in `audioPortConfig`) read as a volatile
    64-bit value, taken modulo 16; the whole `portSize` zeroed before start; config sanity-checked (16 blocks, 2ch).
  - **Mixer** integer maths: `l/r = gain * (256 -/+ pan) / 512` (0 to 256), 8 voices * 32768 * 256 = 2^26 fits
    `int32_t`; clamp to `[-32768*256, 32767*256]`; one division by 2^23 per output, exact. The checksums agree on
    x86-64 and PowerPC (QEMU).
  - **Pending presses**: ORed per update, survive frames with no step and a disconnect, cleared by `input_take`;
    only the first step of a frame sees them (`main.c` `logic_step`). Host-tested.
  - **Fixed step**: `acc += dt * hz` with dt capped at 10 s (no overflow at 1000 Hz), whole steps dropped past
    `max_steps` with the fraction kept; 600 steps in 10 s at six frame patterns. Clock conversion
    `(t / freq) * 1e6 + (t % freq) * 1e6 / freq` has no overflow (`t % freq < 8e7`).
  - **Pad bits and sticks** against `/opt/ps3dev/ppu/include/io/pad.h`: `button[2]` low byte is SELECT (bit 0) to
    LEFT (bit 7), `button[3]` low byte L2 (bit 0) to SQUARE (bit 7) (big-endian bit-fields after an 8-bit reserved
    field, and the `PAD_CTRL_*` values agree); sticks from the named fields `ANA_L_H/V`, `ANA_R_H/V`.
  - **Test build determinism**: the sound is played at frame 30 by count, the simulated reader advances by frame
    count, X/O from a pad play nothing in the test build, nothing timing-dependent is printed. Expected file is the
    planned one.
- Out-of-scope changes: none (checks.sh's scope check passes; the other apps and `engine/ps3/video.*` are unchanged).
  `-fasm` beside `-std=c11` is a justified, minimal deviation (ISO mode still disables contraction).
- The implementer's report (`02-impl-report.md`) still describes `engine/ps3/io/` and the `#include_next`
  workaround, which no longer exist; the main session may want to note the rename there or in the summary.
- Owner's checks: an empty owner result keeps the ticket In review. It does not block the verdict.

## Findings
### [minor] Underruns longer than one ring period alias to "no underrun" (owner's check 3 can pass falsely)
- Where: `engine/src/mixer.c:84-85` (with `engine/ps3/extra/audio.c` `audio_pump`)
- Failing scenario: the port's read index is a block number modulo 16, so the ring only sees the reader's position
  modulo 85 ms. If one frame takes 85 to 160 ms (a stall, a shader compile in RPCS3), the reader moves 16 to 30 blocks;
  only a move of exactly 15 (mod 16) lands on `ahead > lead`. A move of 16 gives `ahead == 14` ("full": nothing
  written, `underruns` stays 0, and the 14 blocks already played are played again); 19 gives `ahead == 11` (3 blocks
  written as if normal). So `input: audio underruns 0`, which owner's check 3 relies on, does not prove there were no
  glitches; only about 1 in 16 long stalls is counted. Normal frames (25 to 29 ms in RPCS3, about 5 blocks) are fine.
- Suggested fix: in `audio_pump`, also count an underrun when the time since the last pump (timebase, already used
  for `now_us`) exceeds `lead` blocks (about 74.7 ms), and restart `next` at `read + 1`; or read the port's block tag
  / timestamp (`audioGetPortBlockTag`) instead of only the index. At least say in `docs/input.md` that the counter
  only sees stalls shorter than 85 ms.

### [minor] docs/third-party.md still names `engine/ps3/io`
- Where: `docs/third-party.md:9` (the PSL1GHT row, "013: `engine/ps3/io` uses PSL1GHT's pad library ...")
- Failing scenario: a reader looking for the code the row describes finds no `engine/ps3/io`; it was renamed to
  `engine/ps3/extra` after the implementation.
- Suggested fix: change `engine/ps3/io` to `engine/ps3/extra` in that row.

### [nit] `padInfo.status[i]` tested as a whole byte
- Where: `engine/ps3/extra/pad.c:43`
- Failing scenario: none measured. If a firmware sets a non-connect bit in the old-format `status` byte (the new
  `padInfo2.port_status` has bit 1 "assign changes"), a pulled-out pad would read as connected for a frame and keep
  its last raw state. RPCS3 clears that bit before copying, and PSL1GHT's samples test the whole byte too.
- Suggested fix: `if (!(info.status[i] & 1))`, the connected bit only.

### [nit] Sound latency is the full lead (about 75 ms)
- Where: `engine/ps3/extra/audio.h:13` (`AUDIO_LEAD 14`)
- Failing scenario: a press is mixed into the next block written, which is `read + 15` once the ring is full, so a blip
  starts about 70 to 80 ms after the frame that read X. This is what the plan chose (lead 14 for frames up to 70 ms);
  the owner may notice it in check 3.
- Suggested fix: none needed now; if the owner finds it laggy, lower the lead once RPCS3 and PS3 frame times are
  known, or re-render already-written future blocks when a voice starts.

### [nit] Plan text: "clamp at exactly 1.0" versus the formula
- Where: `01-plan.md` Edge cases (Mixer) vs Decision 3; `tests/host/mixer_test.c` clamp checks
- Failing scenario: none in code; the formula clamps the positive side at `32767/32768`, which the code and test
  follow (the report says so). Only the plan's sentence is inexact.
- Suggested fix: none in code; fix the wording in the summary if wanted.
