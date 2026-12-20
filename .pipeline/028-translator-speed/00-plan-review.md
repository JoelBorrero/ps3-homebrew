---
verdict: PLAN_CHANGES
round: 1
---
# 028 plan review (adversary, plan mode)

Light review (D19): I read the plan, checks.sh, AGENTS.md, the 028 row and D19, `translator/recomp.py` (chunking,
`emit_chunk`, `generate`, `generate_lib`, `Counting`), `translator/runtime/guest.h`, `runtime.c`, parts of `libc.c`,
`tests/translator/regenerate.sh`, `tests/translator/src/calls.S`, `tests/translator/csrc/cswitch.c`,
`tools/host-lane.sh`, the switch-host generate scripts, `docs/assessment.md` (shape and estimate sections) and
`docs/translator.md` (tests section). I ran no lanes and built nothing.

The direction is right, and the 027 hand-written loops make 4.2 a fair target. But the entry-point set as written
leaves out a pattern that two existing tests already use, and the plan misses that translator test C is committed and
must be regenerated. Both would come up on the first lane run. The other findings are things the plan leaves
unspecified, where a literal reading gives wrong code or a misleading measurement.

## Blockers

### B1. Jump-table targets are not in the entry set (Decision 1)
GCC's AArch64 switch tables hold offsets, not pointers: `adr xB, .Lrtx; ldrb/ldrh wI, [xT, wK, uxtw]; add xD, xB,
wI, sxtb #2; br xD`. Only `.Lrtx` is an ADR target. Every other case address is computed at run time, and no data
word holds it. Each BR returns to `rt_run`, which re-enters the chunk through its `switch`. With the planned set,
every case but the first lands on `default: rt_stop_dispatch`. Two existing tests do this:
- `tests/translator/src/calls.S` `classify` (`adr x1, .Lcase_offsets; ldrb; adr x3, .Lcases; add x3, x3, x2, lsl
  #2; br x3`; the cases are `.Lcases + 4k`), so `xlat_calls` fails;
- `tests/translator/csrc/cswitch.c` `run()` (generated `cswitch.c` at 0x400228 to 0x40026c: `ldrh`, `adr x0,
  0x400270`, `br x3`), so `xlat_cswitch` fails on host and big-endian.

The stop would be loud, so this is not silent wrong behaviour. But a plan that claims "every existing test passes
unchanged" with this set cannot pass, and Breakout or any later program with a dense `switch` hits it on paths the
600 scripted frames may never take.
**Fix:** add a rule for indirect branches. The minimum is a conservative fallback: every function (symbol range, or
the chunk when there is no symbol) that holds a `BR xN` keeps every word as an entry. `BR` here means not `RET` and
not `BLR`, whose target is not already known as a symbol start. Optionally, decode the idiom: the bound comes from the
preceding `CMP wK, #n` + `B.HI`, the table from `ADRP+ADD` or `ADR`, the element size from `LDRB`/`LDRH`, the
extend/shift from the `ADD`, and the targets are `base + 4*elem`. Fall back when any part does not match.
`--stats` should print how many functions used the fallback. Name `calls` and `cswitch` in the plan as the tests
for this.

### B2. Translator test C is committed and must be regenerated, but it is out of scope and unchecked (Files in scope; checks.sh §6)
`tests/host/xlat_*/main.c` and `tests/big-endian/xlat_*/main.c` only `#include` the runtime and
`tests/translator/generated/<name>.c`. That C is committed output of `tests/translator/regenerate.sh`, not built in
the lane. So:
- once `guest.h` changes the load/store helpers (Decision 4), the committed C no longer compiles until it is
  regenerated;
- if it is not regenerated, the host and big-endian lanes test the base_sha generator and prove nothing about 028;
- regenerating it changes `tests/translator/generated/*.c`, which §6's `allowed` regex rejects ("files outside
  scope"), so checks.sh cannot end `ALL CHECKS PASSED` for a correct implementation.

**Fix:**
- Add `tests/translator/generated/*.c` to "Files in scope" and to §6's regex.
- Keep `tests/translator/expected/*.txt` and every `xlat_*.expected` unchanged (add `tests/translator/expected` to
  §2's no-change list).
- Add a check that the committed generated C is current: run `bash tests/translator/regenerate.sh` in a
  `git worktree`/copy at HEAD and require `git diff --exit-code` there. The container has the cross tools.
- Steps should say "regenerate with `tests/translator/regenerate.sh`" after each generator change.

## Majors

### M1. Write-back without reload; helpers that write `cpu` (Decision 2)
The plan says locals are written back before wrapper and helper calls, but not that they are reloaded after. Wrappers
write guest state:
- every C library and libnx wrapper sets x0 (and may set others);
- `rt_syscall` sets x0;
- `rt_c_qsort` runs guest comparators through a nested `c_loop`, which re-enters chunk functions (perhaps the same
  one, recursively) and then does `*cpu = saved`;
- `exit`-style wrappers read sp and x30.

Flag helpers take `cpu` and write `cpu->nf..vf` directly: `g_adc64/32`, `g_nz64/32`, and `g_setnzcv` (used by
FCMP). `--count`'s `count.wrapper` reads `cpu->x[2]` for the memset/memcpy bytes.

**Fix:** state the rule. Before any call that gets `cpu`: write back every local the chunk may have modified. After
it: reload every loaded local (simplest and safe; qsort can change any of them). Change the flag helpers to return
flags, or take pointers to flag locals (static inline, so GCC still promotes them). Make the counting statements use
the locals or come after the write-back. Write-back before `rt_stop`/`rt_unsupported`/`rt_bad_address` is not
needed: `rt_fatal` dumps nothing and the loads cannot do it anyway. Drop it, or keep it only where it costs nothing.
Vector registers stay in `cpu->v`, which the plan implies. Say so.

### M2. The data-word scan and the start addresses need spelling out (Decision 1)
- For `--nx-map` (Breakout), pointers in data are RELR-relocated. The scan must read the relocated image (NxImage's
  bytes, values plus NX_BASE), not the file's bytes, or it finds no function pointers (GOT entries included). Test:
  a libnx program with a function pointer in `.data`. Breakout may or may not have one, so say which.
- The scan should cover only translated code ranges (`--map` translates only the program's own code, and stubs are
  separate `lib_*` table entries that need nothing).
- Add the program starts explicitly: `prog.entry` (asm tests' `_start` has no `.type`, so it is not STT_FUNC and not
  always the section base), `lp.main`, and the nx entry function. qsort comparators and `strlen`-through-pointer in
  `cstr` work today only because they are symbol starts or stubs. Name that dependency in docs/translator.md.
- A stripped ELF would lose most entries. Recomp should fail at translate time ("no symbols") rather than at run
  time, or document it.

### M3. The missed-entry test does not fit the host lane as described (Acceptance 3; checks §1, §3)
`tools/host-lane.sh` fails any test that exits non-zero. The test must stop with exit 3. The existing stop tests
(`err_dispatch` and the others) are run by older tickets' checks, not by a lane, and `regenerate.sh` requires the
original to exit 0 under QEMU, which a "jump into the middle" program need not. The plan names
`tests/host/xlat_entry/*` but not how it works.
**Fix:**
- Specify `tests/host/xlat_entry/generate.sh`. It writes the guest words with Python (so the host lane needs no
  cross tools), translates with `recomp.py --raw`, compiles and runs the result with the host `gcc`, and asserts exit
  3 and `recomp: no code at 0x<expected address>`. It then writes a header that `main.c` prints, so
  `xlat_entry.expected` holds e.g. `missed entry: stopped at 0x...`.
- Also make the same program enter correctly through each analysed kind (return address, ADR, ADRP+ADD, data word,
  cross-chunk branch, jump table), so the positive side is tested too, not only by the larger programs.

### M4. `tools/expansion.py` is under-specified, and its ratio can be met by attribution artefacts (Decision 5; checks §4)
- **Counts with `--recomp <base>`:** base_sha's recompiler has no `--count=labels`. The tool must take the
  per-word counts from the current recompiler, which is valid because counts are a property of the program, and use
  `--recomp` only for the uncounted C that is disassembled. Say so.
- **The runtime that goes with `--recomp`:** the base's generated C needs the base's `guest.h`/`runtime.c`
  (Decision 4 changes the helper signatures). Use `dirname(--recomp)/runtime`; checks §4 already extracts all of
  `translator/` from base_sha, which fits.
- **One counter per word, not per label:** after 028 most words have no label. `--count=labels` must count every
  guest word, as 027's experiment did, or it cannot weight the line attribution. The name `labels` misleads;
  `--count=words` is clearer. The `L_` labels and `rt_guest_insns` in the existing `--count` must stay at every word,
  or `xlat_breakout_count.expected` changes.
- **Attribution:** map `ppu-objdump -dl` source lines to guest addresses by the nearest preceding `/* <addr>: ... */`
  comment, not by `L_` labels. Instructions with no line, or on the chunk's prologue lines (entry loads, the
  `switch`, write-back at returns), must be counted per chunk dispatch (`rt_count_dispatches` per chunk, or a
  per-chunk entry counter), not dropped. 027 dropped 2,969 such instructions. 028 moves work into exactly those
  places, so dropping them flatters "after". Print `unassigned:` with its weighted share, and make checks fail if
  that share is above a small bound (e.g. 5%).
- **Interface:** say that `--breakout <dir>` is a fresh working folder (it builds Breakout with devkitPro, runs the
  scripted 600 frames on the host, and compiles `guest.c` with the app's Makefile flags plus `-g` with `ppu-gcc`).
  Say the tool needs the container with both volumes, and that the last output line is `ratio: <float>`.

  The 10–13 band for base_sha around 027's 11.4 (±10% attribution) is reasonable once the above is fixed.

## Minors
- **Flag liveness per flag, not per NZCV group (Decision 3).** 027 found only Z read in the hot loops. `B.EQ`/`CBZ`-
  style readers need one flag, and `CMP` + `B.NE` then needs only `zf`. Liveness across chunk exits: "all four live
  at every return, wrapper call and indirect branch" is correct (AAPCS says flags are dead across calls, but the
  runtime does not rely on that). Keep it.
- **`--stats` last line.** `tests/switch-host/xlat_breakout/generate.sh` checks `tail -n 1` equals `unsupported: 0`.
  Print the entry count before it.
- **Step order.** Do Step 3 (the tool, and the base_sha ratio about 11.4) first, so the method is checked before the
  generator changes, and the after-number is measured with a tool already known to agree with 027.
- **Backlog item not addressed.** From 027: "028 must measure whether memory writes, not instructions, cap the 4.0x".
  Measure it or move it to non-goals or the backlog explicitly.
- **`-Werror` and large goto functions.** The lanes build with `-Wall -Wextra -Werror`. Locals loaded only when used
  and only partly written can trip `-Wmaybe-uninitialized` in big chunks (up to 1024 words). Load every used local
  unconditionally before the `switch`.
- **`.expected` files unchanged is right.** Guest instruction counts, dispatches (`play: dispatches 70408`) and
  wrapper calls are program properties as long as chunk boundaries and the rt_run round trips (indirect branches,
  returns, calls out of chunk) stay as they are. Say that 028 does not change chunking or make cross-chunk branches
  direct calls, since either would change `dispatches` in `xlat_breakout_count.expected`.
- **If the ratio lands above 4.2 (e.g. 4.5),** the plan should say whether that is a failure to fix or a result to
  report to the owner. As written, checks.sh fails.

## Size
This is a lot for one round on a slow Mac, but the parts depend on each other: the tool is needed to judge the
rest, and entries alone buy little without locals. If you keep one ticket, use the step order above (tool, then
entries with B1's fallback and the entry test, then locals, flags and arena) and regenerate the committed test C
after each step. If you split, the clean cut is: 028a, the tool, `--count` per word, the entry analysis with
jump-table handling and the missed-entry test (target: base about 11.4 reproduced, all tests green, entries counted);
028b, locals, flags and the arena (target: at most 4.2).

## Verdict
PLAN_CHANGES: B1 and B2 must be fixed in the plan and in checks.sh. M1 to M4 should be specified before
implementation.
