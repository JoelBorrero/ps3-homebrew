---
status: draft
ticket: 028
base_sha: b28e472
lanes: host, switch-host, big-endian, switch-ps3-emulator
round: 1
---
# 028: Translator speed

## Goal
The C that `translator/recomp.py` emits runs far fewer PPU instructions per guest instruction, without changing what
any translated program does. 027 measured 11.4 PPU instructions per guest instruction run on Breakout and estimated
22 to 75 ms per frame on a real PS3; it needs at least 2.7x (to at most 4.2) for 30 fps at the estimate's upper
bound. Same guest instruction counts, same frame hashes, on x86-64 and on the PS3 in RPCS3.

## Non-goals
- Frame upload without conversion (029), SIMD forms (030), threads (031), floating-point speed (032).
- New guest instructions or library functions.
- A real-PS3 run (owner's check, later).

## Decisions
1. **Entry points only where control can enter.** A chunk's `switch` and its labels keep a `case` only for:
   - the chunk's start and every function symbol start in it;
   - the word after each `BL`/`BLR` (return addresses);
   - every address the program can compute as a code pointer: `ADR`, and `ADRP` followed by `ADD` (the pair,
     resolved statically), and every aligned 8-byte data word (in the ELF's loaded non-text sections) whose value
     lies in the text section;
   - targets of direct branches from other chunks.
   Any other entry still reaches `rt_stop_dispatch` (exit with the address), so a missed entry stops loudly rather
   than misbehaving. The recompiler prints the entry count with `--stats`.
2. **Guest registers in C locals.** Within a chunk, `x0`..`x30`, `sp` and the flags live in locals loaded on entry
   (only those the chunk uses) and written back to `cpu` before every `return`, every call into a runtime wrapper or
   helper that reads or writes `cpu`, and every `rt_stop`/`rt_unsupported`. Wrappers that take arguments by value
   get them from the locals.
3. **Flags only where read.** NZCV is computed only when a later instruction in the chunk can read it before it is
   overwritten (a backward liveness pass over the chunk's instructions and its internal branches), and always before
   a write-back point where it is live out (conservatively: live at every return).
4. **The arena once per chunk.** The guest memory's base and size are read into locals at chunk entry; the load and
   store helpers take them as arguments (inline functions in `guest.h`). Bounds checks and byte swaps stay: every
   access is still checked, as now.
5. **Measuring the gain.** `recomp.py --count=labels` (the existing `--count` stays as is) adds one counter per
   label; `tools/expansion.py` combines those counts with `ppu-objdump -dl` of the translated object (built with the
   app's flags plus `-g`) and prints PPU instructions per guest instruction run, the method of 027's assessment,
   now in the repo. A switch-host-side run of it on Breakout's scripted 600 frames gives the ratio before (027's
   generator, from base_sha) and after.
6. **Compatibility.** Every existing translator test (`tests/host/xlat_*`, the switch-host and switch-ps3-emulator
   tests) passes unchanged, with unchanged `.expected` files, including `xlat_breakout_count` (guest counts are a
   property of the program, not the translation).

## Acceptance criteria (testable)
- [ ] All `tests/host/xlat_*`, `tests/switch-host/*` and `tests/switch-ps3-emulator/*` pass with their `.expected`
      files unchanged from base_sha.
- [ ] `tools/expansion.py` on Breakout reports at most 4.2 PPU instructions per guest instruction after the change
      (and about 11.4 on base_sha's generator, to show the method agrees with 027).
- [ ] A test that a missed entry stops loudly: a hand-built guest program that jumps into the middle of a function
      through a pointer the analysis cannot see exits through `rt_stop_dispatch` with the address (host lane).
- [ ] host, switch-host, big-endian and switch-ps3-emulator lanes pass.
- [ ] `docs/translator.md` describes entry points, locals, flag liveness and the expansion tool;
      `docs/assessment.md` gets a short "After 028" section with the new ratio and the updated estimate (the same
      CPI and bandwidth ranges).
- [ ] No personal data; nothing built from libnx in the repo.
- [ ] `.pipeline/028-translator-speed/checks.sh` ends `ALL CHECKS PASSED`.

## Files in scope
- `translator/recomp.py`, `translator/runtime/*`
- `tools/expansion.py`
- `tests/host/xlat_entry/*` (new: the missed-entry test) and its `.expected`
- `docs/translator.md`, `docs/assessment.md`, `docs/plan.md`

## Steps
1. Entry-point analysis and `--stats`; the missed-entry test.
2. Locals and write-back; flag liveness; the arena once per chunk.
3. `--count=labels` and `tools/expansion.py`; measure before and after.
4. Docs.

## Lanes and checks
- host, switch-host, big-endian, switch-ps3-emulator (headless RPCS3 in the container, not on the owner's screen).
  The engine's ps3-emulator lane is not run: nothing outside the translator changes. Lanes run one at a time
  (the owner's Mac is slow, D19).

## Checks for the owner
1. When a PS3 is at hand: 027's profiling build, rebuilt after 028, on a real PS3.
