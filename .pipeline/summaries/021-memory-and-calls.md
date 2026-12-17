---
status: done
base_sha: cdb3732
rounds: 1 of 3
---
# 021: Memory and calls

**Goal:** loads and stores of every size, the stack, calls, function pointers and jump tables pass the same tests in
the host and big-endian lanes; indirect branches go through a table from guest address to code, and a missing entry
stops with an error.

## What changed
- **`translator/recomp.py`:** integer loads and stores of every size and addressing form (unsigned offset, register
  offset with extends, unscaled, pre- and post-index, literal, pairs, `LDAR`/`STLR`, `PRFM` as a no-op), with
  register 31 per class and the unpredictable writeback cases unsupported; `BR`, `BLR`, `RET`. The generated C is
  split into chunks, one per ELF function symbol and at most 1,024 words, each a `switch` on the PC; every transfer
  out of a chunk returns to a dispatch loop. `--stats` reports the addressing forms. The ELF reader accepts a
  `.bss`-only segment whose file offset is past the end of the file (GCC makes one).
- **`translator/runtime/`:** one guest arena with a single bounds check (`rt_ptr`, inline in `guest.h`);
  `rt_run` finds the chunk by binary search and stops with `recomp: no code at 0x..` for an address in no chunk;
  `recomp: bad guest address 0x.. at 0x..` for an access outside the arena.
- **Tests:** new assembly programs `memory` and `calls`; C programs written for this project (`cfuncs`, `cswitch`
  with a jump table, `cmem`) built freestanding with a tiny support file; error programs `err_dispatch`, `err_addr`,
  `err_edge`. `print.inc`'s macros now call shared print routines, so 020's generated tests shrank from 2.22 MB to
  1.77 MB. Lanes: five more tests each.
- **`docs/translator.md`** updated (memory, chunks, dispatch, limits).

## Decisions
- Every word is a `case`, so any address can be entered indirectly; chunks keep GCC's compile time roughly linear
  (the plan review measured one 20,000-word function at about 57 s and 200,000 words not finishing).
- The dispatch loop lives in the runtime, not in each generated file; the chunk table is generated.
- At review, the NOP padding that kept 020's ADR/ADRP output was removed; two lines of `arith.txt` changed
  (both `qemu-aarch64` output).

## Deferred
- The jump-table check looks for `br` in the whole `cswitch` binary; chunk dispatch speed on big-endian (all in
  `backlog.md`).

## Lanes and results
- host: `host lane: 14 passed, 0 failed`; big-endian: `big-endian lane: 13 passed, 0 failed`.
- `checks.sh` printed `ALL CHECKS PASSED` for the implementer, the adversary and the main session after the review
  fixes, including 20,000 random words and `ppu-gcc` builds.
- Differential tests against `qemu-aarch64`: the implementer's 3,200 load, store and branch-register cases (host and
  big-endian), and the adversary's edge-case programs plus the C programs at `-O0`, `-O1`, `-O3` and `-Os`: no
  difference.
- Cost, recorded in an x86-64 container on an Apple-silicon Mac (not a real Cell): 020's compute loop went from
  0.23–0.26 s to 0.37–0.38 s on the host and from 0.34–0.42 s to about 1.0 s on the big-endian lane; recursive
  fib(32) took 0.16 s under `qemu-aarch64`, 0.17 s on the host, 0.88 s big-endian. Compiling all ten generated tests:
  12.5 s host `gcc`, 16.6 s `powerpc64-linux-gnu-gcc`, 56.7 s `ppu-gcc`.

## Owner's checks and results
none

## Plan doc update
The Claude Docs connector still refused access at close, so the doc was not updated by this session. Make these
changes there (the same ones are in `docs/plan.md`): Status board: 021 Done. "Where we are": 021 added to the done
tickets with a sentence; "Done": 021 closed after one round; "Next": 013 or 016 on the engine track, 022 on the
translator track. 020's changes, listed in its summary, are also still to make.
