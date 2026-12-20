---
verdict: APPROVE
round: 1
---
# Code review

Code mode, light (D19): no `checks.sh`, no full lanes, no RPCS3. Reviewed
`git diff 84884e4 -- . ':(exclude).pipeline' ':(exclude)tests/translator/generated'`, the untracked files and
`tests/translator/generated/simd2.c`. I ran a few targeted commands in the lanes container, with the repo mounted
read-only and scratch output kept outside the repo.

## Lanes run again
Not run, per D19. The implementer's `checks.sh` reports `ALL CHECKS PASSED` (host 35/0, switch-host 3/0, big-endian
25 tests, switch-ps3-emulator `nxhello_frames` and `breakout_frames` with frame hashes unchanged). I did not repeat
it. My own targeted checks:
- **Decode sweep**: I decoded 10,368 encodings with `recomp.decode` and compared every supported one with
  `aarch64-linux-gnu-objdump`. The sweep covered:
  - all of the copy class (Q, op, every imm5 × imm4, regs 3/9 and 31/31)
  - all of the permute class (Q, size, opc, bit 21)
  - the LD/ST single- and multiple-structure classes (Q, bits 23/22/21, Rm ∈ {0,5,31}, bits 15:10)

  Exactly 17 decode: INS `.s[0..3]` from w3 and wzr (8), UMOV `x9`/`xzr` from `.d[0..1]` (4), `zip1 v0.4s` (1),
  `ld1 {v7.s}[0..3], [sp]` (4). Every text matches objdump. Nothing else is captured: no DUP (element or general),
  INS (element), SMOV, UMOV W/B/H/S, ZIP2/UZP/TRN, other sizes or Q=0 ZIP1, LD1 multiple, post-index, LD1R, LD2-4,
  `.B/.H/.D` lanes, or stores.
- `simd2.S` built and run under `qemu-aarch64`: rc 0, output `cmp`-identical to `tests/translator/expected/simd2.txt`
  (and to both `xlat_simd2.expected` files).
- `recomp.py s.elf g.c`: byte-identical to the committed `tests/translator/generated/simd2.c`.
- `tests/host/xlat_simd2/main.c` built with `cc -std=c11 -O2 -Wall` (no warnings) and run: output identical to QEMU's.

## Plan conformance
- Acceptance criteria: met as far as I can verify without lanes.
  - The survey list (4 forms, 18 words, plus nxhello 0) is in `docs/translator.md` "SIMD forms (030)", with the
    commands. It matches the triage scope.
  - `generate.sh` drops `DEFINES` and still requires `unsupported: 0`.
  - simd2's expected output comes from QEMU (checked).
  - Only `xlat_breakout_count.expected` changed among existing expected files. The count changes are plausible:
    +57 guest instructions per frame in `gamelogic.o` from vectorised `updateWorld`, renderer −8. Dispatches, memcpy
    and calls are unchanged.
- Out-of-scope changes: none. `docs/plan.md` changes are in the committed pipeline commits, not the implementation.
  `CFLAGS_LIBC` keeps `-fno-tree-vectorize` as the triage says. The only remaining `-fno-tree-vectorize` mentions
  outside `.pipeline` are historical text and the LPROGS flags.
- Owner's checks: none new. An optional `impl030/breakout.pkg` play test is offered; it does not block.

## Semantics (verified against the Arm pseudocode)
- **INS (general) `.S`**: `recomp.py:1014`, mask `0xffe08400 == 0x4e000400`.
  - Q=1 is required. Q=0 is unallocated for INS, so it is correctly excluded.
  - `imm5 = i:100` and `idx = imm5 >> 3` match the pseudocode. `imm4 = 0011` matches.
  - It writes only `v[d][i>>1]`, masking out bits `32*(i&1)` and keeping the other three elements. The top half is
    not zeroed, which is correct for INS.
  - `(uint64_t)(uint32_t)xN` drops the garbage upper 32 bits; the test covers it with x14..x17.
  - WZR reads as `0u`.
- **UMOV to X `.D`**: `imm5 = i:1000`, `imm4 = 0111`, Q=1. The UMOV W of a D element (Q=0) is unallocated and is not
  captured; UMOV W/B/H/S stay unsupported (sweep). `wr()` drops XZR; the generated C emits an empty block.
- **ZIP1 `.4S`**: mask `0xbf208c00 == 0x0e000800`, `opc == 3`, and only `4S` is listed.
  - Result is `r0 = n0 | m0<<32`, `r1 = n1 | m1<<32`.
  - It is a full 128-bit write; both temporaries are computed before `d` is written, so d=n, d=m and n=m are safe.
    All three are tested.
  - The temporaries are scoped by the per-instruction `{}` block, so there is no redeclaration.
- **LD1 single-structure `.S` lane**: `recomp.py:1166`, mask `0xbfffec00 == 0x0d408000`.
  - The mask fixes L=1, R=0, bit 23=0 (no post-index), Rm=0, opcode 100 and size 00. `idx = Q:S`.
  - It uses `g_ld32` (guest little-endian), which 028 localises to `g_ld32m(mem, …, xsp, pc)`. It keeps the other
    elements and does not zero the top half.
  - SP base works (`cpu->sp` → `xsp`), and the test checks that there is no writeback.
  - The `.data` buffer has distinct bytes, so the big-endian lane would catch a byte-order slip; that lane passed
    in checks.sh.
- **Fit with 028**: all vector state is still `cpu->v[...]`, as in every pre-existing SIMD entry; 028 never
  localised it. GPR reads go through `rd_()`/`wr()` (`cpu->x[n]`/`cpu->sp`), which 028 rewrites to locals; the
  generated C shows `x14`, `x18`, `xsp`. No `cpu->x` access bypasses the locals, there are no flags, and no `cpu` is
  passed to helpers.

## Findings
### nit: `umov xzr` test cannot fail
- Where: `tests/translator/src/simd2.S` ("the destination register 31 is XZR"), the `PQ "umov.xzr", 20` line.
- Failing scenario: none. The test prints v20, which UMOV never writes. A translator that wrote to some stray
  location for XZR would still pass. It only shows that the decode exists and does not crash. `wr()` already drops
  register 31, so there is no real bug.
- Suggested fix (optional): after `umov xzr, …`, `CHECK` a value read through `xzr` (for example
  `add x13, xzr, #0`), or leave it as is.

### nit: fpgen not extended
- Where: `tests/translator/fpgen.py` (not touched; the report notes it).
- Failing scenario: none today. simd2 enumerates every lane index exhaustively, and these are pure bit moves.
- Suggested fix: none needed for 030; it could become a backlog note for when 022's wider coverage lands.

No blockers, no majors.
