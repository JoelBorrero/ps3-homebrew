---
verdict: APPROVE
round: 1
---
# Code review

Reviewed: `git diff b28e472 -- . ':(exclude).pipeline'` (generated C only by sampling and by regenerating three
programs), the untracked `tools/expansion.py` and `tests/host/xlat_entry*`, against `01-plan.md` (its "Plan review
triage" and "Checks amendment" taken as the decisions), `00-plan-review.md` and `02-impl-report.md`.

## Lanes run again
Not re-run in full, as the coordinator asked (the owner's Mac is slow, D19; no RPCS3). The implementer's single
`checks.sh` run (`expansion: base 11.37, now 3.67`, ALL CHECKS PASSED, log in the session scratch
`impl028/checks.log`) is taken as the lane record. What I ran myself, in the lanes container (repo mounted read-only):
- xlat_entry: `bash tests/host/xlat_entry/generate.sh /tmp/w/entry` - passed: the seven `entered:` lines, exit 3,
  `recomp: no code at 0x40106c`.
- Regeneration, sampled: built `cswitch` (C), `calls` (assembly) and `cstr` (C library, `--map`) as `regenerate.sh`
  does and ran `recomp.py` on each - all three byte-identical to the committed `tests/translator/generated/*.c`.
  `--stats`: cswitch 208 of 483 entries, 1 kept whole; calls 62 of 226, 2 kept whole; cstr 127 of 725, 0 kept whole.
- Stripped ELF: `recomp.py` on a stripped `calls.elf` - refused, exit 2, `no symbol table (a stripped ELF ...)`.
- Expansion, without rebuilding: `tools/expansion.py`'s `attribute()`/`report()` over the implementer's kept
  `impl028/exp-base` and `impl028/exp-new` outputs (counts, generated C, `ppu-objdump -dl --inlines`): 027's
  attribution 11.37 before and 3.67 after, reproduced; inline-aware 5.64 after. Per hot loop, PPU instructions charged
  per iteration: loop A 29 (027's) / 48 (inline) before, 12 / 21 after; loop B 59 / 73 before, 12 / 12 after.
- Hot-loop path count, by hand in `exp-new/ppu/guest.dis`: loop A (`chunk_10000aa0`, 0x348 to 0x384) is 16 PPU
  instructions for two guest iterations, so 8 per iteration; loop B (`chunk_100008f0`, 0x1d8 to 0x204, `bdnz`) is 12.
  Both agree with the report.
- `.expected` files: `git diff --name-status b28e472 -- tests ':(exclude)tests/translator/generated'` is empty (only
  the untracked `xlat_entry` files are new).

## Plan conformance
- Acceptance criteria met / missed:
  - Every `.expected` unchanged, chunking and dispatch counts unchanged (`xlat_breakout_count.expected` untouched;
    70,480 dispatches in both the base and the new expansion run): met.
  - Expansion at most 4.2: **met, and honestly so** (see "The ratio" below). Base 11.37 agrees with 027's 11.4,
    including 027's 29 and 59 per loop iteration.
  - Missed-entry test: met (`xlat_entry`, exit 3 and the address; every entry kind checked). The ELF-instead-of-`--raw`
    deviation is justified: raw input has no symbols or data section.
  - Lanes and `checks.sh`: met on the implementer's run (not repeated here, by instruction).
  - Docs: `translator.md` has the three 028 sections; `assessment.md` has "After 028" with both attributions, the
    hand path counts and the estimate, labelled measured/estimated.
  - No personal data or build outputs added: nothing seen.
- Out-of-scope changes: none. `docs/plan.md` differs from base_sha only by the plan commits (not in the working tree).
- Owner's checks: the real-PS3 profiling run is still open. It does not block the verdict.

## Correctness of the generated code (what I checked)
- **Arena locals:** `rt_mem`, `rt_mem_start` and `rt_mem_size` are written only in `rt_layout` (runtime.c:69-71), at
  start-up; the heap is preallocated inside the arena (libc.c:151-153) and nothing in `translator/runtime`, `apps` or
  `engine` reallocates or moves it. No wrapper (malloc, realloc, syscalls) can grow it, so caching it per chunk is safe.
- **Sync with `cpu`:** every statement that passes `cpu` itself (`rt_syscall`, the C library and libnx wrappers,
  counted or not) gets write-back before and a full reload after (`emit_chunk`, recomp.py:1912-1920 and 1925-1926;
  sampled at cstr.c:6729-6735 around `rt_c_qsort`). None of those statements assigns a local, so the reload cannot
  overwrite a result. No compound assignment or `&cpu->x[n]` is emitted, so `LOCAL_SET` sees every write. The only
  `cpu->x[...]` left in chunk bodies is the write-back and reload; the `lib_*` stubs still use `cpu` directly, which is
  right. `--count`'s `memset`/`memcpy` byte counters read local `x2` after the write-back.
- **Flags:** the only flag setters are the four `g_*` helpers, `g_setnzcv` and CCMP/CCMN's else branch, and each sets
  all four flags on every path, so `writes = ALL_FLAGS` is exact. Reads come from `COND_C`, ADC's `cpu->cf` and
  calls (all four). All four are live at every exit, at calls, and at the fall-through out of the chunk; an entry in
  the middle reloads from `cpu`, which was written with all four live. Sound.
- **Entry points:** chunk starts, symbols, `prog.entry`, `BL`/`BLR` links, `ADR`, `ADRP`+`ADD` (per register,
  accumulated over the function: only over-approximates), relocated 8-aligned data words (nx: the RELR-patched image),
  cross-chunk direct targets, and whole functions with a `BR`. Labels are cases plus `goto` targets.
- **Fatal stops:** no write-back, as the triage allows; nothing reads `cpu` after them.

## The ratio (focus 2)
3.67 is the right figure to judge the 4.2 target, and it does not flatter:
- It is the method 027's 11.4 and the target were stated in, and it reproduces 027 exactly on base_sha (11.37; loops
  29 and 59), so before and after are in the same units.
- The direct evidence is the path count, which I checked in the disassembly: 8 (loop A) and 12 (loop B) PPU
  instructions per iteration, for 98.6% of the guest instructions. 027's attribution charges loop A **12** after 028,
  above its true 8 (it charges both copies of GCC's unroll-by-two), and loop B exactly 12. Everything outside the two
  loops is about 0.25 million PPU instructions per frame under either attribution. So the true figure is about
  11.8 M / 4.2 M = **2.8**, and 3.67 is an upper-side estimate.
- 5.64 is not the fairer figure: it charges loop A 21 per iteration against a path of 8 (the unrolled copies plus the
  check instructions charged per word run). Its 41.6 ms upper bound rests on that overcount.
- `assessment.md` "After 028" states all of this: both ratios, which one the target uses, the 41.6 ms that would not
  fit, why it is the pessimistic end, and that no PS3 or RPCS3 timing was used.
So the ticket meets its goal on the measure the plan set. The time estimate is still an estimate until the owner's PS3
run, and 027's memory-bandwidth risk is still unmeasured, which the doc says.

## Findings
No blockers or majors.

### [minor] Each dispatch now costs about three times as much, which is not measured outside Breakout
- Where: `translator/recomp.py:2005-2021` (all used locals loaded before the `switch`) and the write-back at every exit.
- Failing scenario: in the expansion data, the instructions charged per chunk dispatch (entry plus tail, inline-aware
  attribution) went from about 22 (base: 1,067,833 + 447,124 over 70,480 dispatches) to about 63 (3,276,923 +
  1,142,348). Breakout dispatches about 117 times a frame, so this does not matter there. But every `BL` to another
  chunk and every `RET` is a dispatch. In call-heavy code (small functions called from loops, as in SDL2 games),
  roughly 80 more PPU instructions per call-and-return can cancel the gain, or make it slower than base_sha. No test
  or doc measures this.
- Suggested fix: no change needed in this ticket. Add a backlog line and a sentence under "After 028": the dispatch
  cost went up, and 031/033 should measure a call-heavy program. Later, the locals could be loaded per entry, or the
  chunk-to-chunk returns kept inside one function.

### [minor] Code pointers in literal pools inside `.text` are never found
- Where: `translator/recomp.py:1850-1857` (`prog.skip` leaves every executable section out of the data-word scan); no
  rule for `LDR (literal)`.
- Failing scenario: hand-written or `-mcmodel=large` code that does `ldr x0, =label` (or `ldr x0, lit` with `lit:
  .quad label`) where `label` is not a function symbol. The pool sits in `.text`, so the address is never an entry;
  `blr x0` stops with `no code at`. The stop is loud, as designed, so this is not wrong behaviour. No current test does
  this, and GCC's default small model uses `ADRP`+`ADD`.
- Suggested fix: add the target of each `LDR (literal)` with a 64-bit destination, read from the image, to the entry
  set, or scan the executable sections too. Two adjacent instruction words almost never form an in-range code address.
  Or list the case under "Limits".

### [nit] xlat_entry's "symbol" line would pass without the symbol rule
- Where: `tests/host/xlat_entry/gen.py` (`f_sym`); `recomp.py:1832` (`chunks_of` cuts at every function symbol).
- Failing scenario: every function symbol already starts a chunk, and chunk starts are entries, so removing
  `set(prog.funcs)` from `Entries` leaves the test green. The other six kinds do depend on their rule (each target is
  reached only through its kind; checked by reading the program).
- Suggested fix: none needed (the rule is redundant by construction). Optionally note in `gen.py` that the symbol kind
  is covered through chunk starts.

### [nit] The "3.10x gain" mixes an under-count with an over-count
- Where: `docs/assessment.md`, "After 028", first table.
- Failing scenario: a reader takes 3.10x as the speed-up. 027's attribution charges base loop A 29 where its path is 41
  (the doc's own second table), and charges it 12 after 028 where the path is 8. The real gain on the hot loops is
  about 5x (41 to 8). The target conclusion does not change.
- Suggested fix: add one sentence saying that 027's attribution under-counts base loop A and over-counts it after
  028, so 3.67 is above the path figure (about 2.8).
