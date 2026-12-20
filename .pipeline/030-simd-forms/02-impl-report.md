---
status: ready-for-review
round: 1
---
# Implementation report

The plan's "Checks for the owner" names none new (027's PS3 profiling run is still open), so the status is
`ready-for-review`.

## Survey (Decision 1 as the plan review triage narrowed it)
Run in the lanes container with devkitPro's volume, in `/var/tmp` outside the repo, with the commands now in
`docs/translator.md`, "SIMD forms (030)": plain `make` (upstream's flags, no `DEFINES`), `recomp.py --stats
--nx-map`, `aarch64-none-elf-objdump -d --no-show-raw-insn build/*.o | grep -E '\b[vq][0-9]+'`.

| Program | `unsupported` before 030 | Vector instructions (objdump) |
|---|---|---|
| switch-breakout | 18 | `mov v.s[1], w` (INS, general) 7; `zip1 v.4s` 4; `mov x, v.d[0]` 3 and `mov x, v.d[1]` 3 (UMOV X) = 6; `ld1 {v.s}[1], [x]` 1; plus `ldr q` 1 and `stur q` 1, already supported |
| nxhello (`tests/switch/hello`) | 0 | none |

The 18 unsupported words in the generated C (`0d40903f`, `4e083fe0` x2, `4e083ff4`, `4e0c1c1e/1f/5e/5f/7e/7f`,
`4e0c1e7e`, `4e183fe1` x2, `4e183ff5`, `4e9e3bff` x4) are exactly those four forms. This matches the reviewer's survey
(026's four forms, 18 instructions), so the scope did not change.

## Done (map to acceptance criteria)
- [x] The survey list is in `docs/translator.md` ("SIMD forms (030)", with encodings, semantics, counts and the
      survey commands); every form on it is supported. New vector list entries (24 now, sorted, in `recomp.py` and
      the doc's `vector-list` block): `INS S from-w`, `LD1 S lane`, `UMOV D to-x`, `ZIP1 4S vec`.
  - `INS` (general, `.S`, any index 0 to 3): inline mask and shift into `v[d][i >> 1]`, the other elements kept;
    WZR reads 0.
  - `UMOV` to X (`.D`, index 0 or 1): `wr()` of `v[n][i]`; XZR discards.
  - `ZIP1 .4S`: inline, both result halves computed into temporaries before d is written (aliasing safe).
  - `LD1 {v.s}[i], [xN|sp]` (no writeback; i = Q:S): the guest little-endian `g_ld32` (localized to `g_ld32m` by
    028's generator), inserted by mask and shift. Decoded at the top of `decode_ldst_fp`.
  - 028's generator: SIMD state stays in `cpu->v` (028 did not move it into locals); the new statements use only
    `cpu->x[n]` (localized), `cpu->v[...]` and the memory helpers, set no flags and pass no `cpu`, so they fit the
    entry-point, locals and per-flag liveness code unchanged.
- [x] `recomp.py --stats` reports `unsupported: 0` for switch-breakout built with upstream's flags (the switch-host
      lane's `generate.sh` requires it and passed; also seen in the `apps/breakout` build).
- [x] `xlat_simd2` passes in the host and big-endian lanes; `tests/translator/expected/simd2.txt` (129 lines) comes
      from `qemu-aarch64` through `regenerate.sh` (`simd2` added to its `ASM` list).
- [x] Every other `.expected` file and `tests/translator/expected/*.txt` unchanged, except
      `tests/switch-host/xlat_breakout_count.expected`. Every other `tests/translator/generated/*.c` is also
      byte-identical after regenerating.
- [x] host, switch-host, big-endian and switch-ps3-emulator lanes pass (in checks.sh).
- [x] The committed translator test C is what `regenerate.sh` makes (checks.sh §2).
- [x] No personal data; nothing built from libnx in the repo.
- [x] `.pipeline/030-simd-forms/checks.sh` ends `ALL CHECKS PASSED`.

Flags and docs: `generate.sh` and `apps/breakout/Makefile` no longer pass or name `-fno-tree-vectorize` (comments
reworded); `ports/breakout/breakout.patch` (header text before the first `diff` only), `ports/breakout/README.md`,
`docs/switch-toolchain.md`, `docs/breakout.md` describe upstream's flags; `docs/assessment.md` gets a one-line note in
its SIMD row; `docs/translator.md` gets the vector list, "SIMD forms (030)", the `simd2` test entry and the Framebuffer
(026) sentence. `CFLAGS_LIBC` keeps `-fno-tree-vectorize` (non-goal).

### New `xlat_breakout_count.expected` (guest instructions, 600 frames)
| Line | Before (026 flag) | After (upstream's flags) |
|---|---|---|
| first frame | 4,357,749 | 4,357,741 |
| attract, per frame min / median / mean / max | 4,356,414 / 4,356,414 / 4,356,421 / 4,356,443 | 4,356,406 / 4,356,406 / 4,356,413 / 4,356,435 |
| play, per frame min / median / mean / max | 4,198,414 / 4,209,699 / 4,207,079 / 4,214,504 | 4,198,414 / 4,209,699 / 4,207,136 / 4,214,677 |
| first: renderer.o | 4,356,387 | 4,356,379 |
| attract: renderer.o | 34,851,096 | 34,851,032 |
| play: gamelogic.o | 716,508 | 750,124 |

Dispatches, memset and memcpy bytes and the call counts are unchanged. Vectorised `updateWorld` runs about 5% more
guest instructions in `gamelogic.o` during play (+57 per frame on the mean); `renderer.o` is 8 fewer per frame in the
first and attract frames. The frame hashes (`xlat_breakout.expected`, `breakout_frames.expected`) are unchanged.

## Deviations from plan (and why)
- `docs/plan.md` not edited: its 030 row is updated by the main session at close.
- Element sizes: only the `.S` INS and LD1 lanes and the `.D` UMOV the survey found are on the list (plan
  non-goal: no wider coverage); other sizes and the LD1 post-index form stay unsupported.
- `tests/translator/fpgen.py` (022's random differential test) was not extended to the new entries: it is outside
  030's files in scope and not in checks.sh; `simd2` covers the forms exhaustively by lane index instead.

## Lanes run
All in the lanes container, one at a time (D19), headless (no RPCS3 on the screen).
- Single-test iteration: `simd2.S` under `qemu-aarch64` vs translated on the host (`cmp`: same); big-endian lane on
  a folder holding only `xlat_simd2`: `big-endian lane: 1 passed, 0 failed`.
- `bash tests/translator/regenerate.sh`: exit 0; only the `simd2` files are new, nothing else changed.
- `tests/switch-host/xlat_breakout_count/generate.sh` + the lane's compile and run, to make the new count file:
  `unsupported: 0`.
- `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/030-simd-forms/checks.sh`: `ALL CHECKS PASSED` (first
  run). It runs and checks:
  - host: `bash tools/host-lane.sh` - `host lane: 35 passed, 0 failed`, `PASS ... xlat_simd2`
  - switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh` - `host lane: 3 passed, 0 failed`
  - big-endian: `bash tools/big-endian-lane.sh` - exit 0 (25 tests), `PASS ... xlat_simd2`
  - switch-ps3-emulator: `PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh` - exit 0,
    `PASS ... nxhello_frames`, `PASS ... breakout_frames` (headless RPCS3; frame hashes unchanged)
  (checks.sh deletes its logs on success, so the counts are the ones checks.sh asserts, computed from the test
  folders.)

## Known gaps / doubts
- `apps/breakout` built with upstream's flags as a package for a possible RPCS3 or PS3 play test: the session
  scratch folder's `impl030/breakout.pkg` (not run: D19).
- checks.sh: no problem found.

## Owner's checklist and results
none new (027's PS3 profiling run is still open; `impl030/breakout.pkg` is available for an optional play test).
