---
verdict: PLAN_CHANGES
round: 1
---
# 027 plan review (round 1)

A light review, as the owner asked: I read the plan, checks.sh, AGENTS.md's pipeline rules, the 026 summary,
`translator/recomp.py` (`chunks_of`, `emit_chunk`, `generate_lib`), `translator/runtime/runtime.c`,
`tools/host-lane.sh`, `tests/switch-host/xlat_breakout/*`, `apps/breakout/Makefile` and the Breakout source.
No lanes, builds or RPCS3 were run.

The ticket is the right size and the right shape (measure, give the owner a profiling build, decide). Breakout has
no `rand` or time source, so the counts can be deterministic. The files and commands the plan relies on exist, and
`third_party/switch-breakout` is vendored (not a submodule), so section 2's worktree at `base_sha` can build it.
The problems are in how the counts are taken and turned into a PS3 figure. As written, they could give a wrong
number, and the go or no-go rests on that number.

## Findings

### 1. major: "per basic block" does not match how recomp.py emits code (Decision 1)
`emit_chunk` (recomp.py:1766) gives every guest word a label `L_<addr>` **and** a `case` in the chunk's dispatch
`switch`. Control can therefore enter a chunk at any word. It does so after every out-of-chunk call: the callee
returns with `cpu->pc = x30`, and `rt_run` dispatches to the word after the `BL`. It also does so for indirect
branches (`br xN`, jump tables, function pointers). If the counter is added only at "block starts" chosen from
in-chunk branch targets, every entry in the middle of a block skips its counter, and the count comes out low with
no sign of it. Mid-block exits are just as easy to get wrong (conditional library tail calls in `outside`).
**Fix:** in `--count` mode, add `rt_guest_insns++` (or the 64-bit add) at every `L_<addr>` label. That is exact
whatever the entry point, simple, and costs nothing that matters, since timing comes from a build without
`--count` (see finding 3). If basic blocks are kept, the plan must define the leaders (chunk start, every
direct-branch target, the word after every branch, `BL`, indirect branch and library call) and must accept that
indirect targets can still land mid-block. Add a check that the per-block total equals the per-word total for
`xlat_nxhello`.

### 2. major: one counter cannot split render from updateWorld (Decision 1)
A single `rt_guest_insns` cannot say how much of a frame is spent "inside `render`". Splitting by "the map's
function ranges" only counts code inside `render`'s own symbol, not its callees. `renderBlocks`, `renderBall`,
`renderScore`, `renderFontChar` and the others are separate functions in `renderer.c`, and gcc may or may not
inline them, so the split would depend on inlining. **Fix:** in `--count` mode, emit one counter per **object
file** from the map (`renderer.o`, `gamelogic.o`, `main.o`, `utilities.o`, libnx/newlib), indexed by a small table
in the generated C. Report the split per object file, which inlining cannot shift. Each chunk lies inside one
symbol, so each chunk has one counter index. Say in the plan where the array lives: generated C, with an extern
size, or the runtime.

### 3. major: timing lines would fail the lane (Decision 2)
`tools/host-lane.sh` runs the test with `> "$W/out" 2>&1` (line 80) and then does `cmp -s "$exp" "$W/out"`.
The **whole** of stdout and stderr is compared, so "timing lines are printed but not compared" cannot hold for a
lane test. Timing taken in a `--count` build would also include the counter's own cost. **Fix:** in the plan, put
timing behind an environment variable that is unset in the lanes (for example `BREAKOUT_TIMING=1`), in a build
made **without** `--count`. Give the exact command in `docs/assessment.md` (generate.sh into a scratch folder,
`cc -O2`, run 3 times). The lane test prints only counts. If the conversion is timed, include
`apps/breakout/source/rgba.c` and say so.

### 4. major: checks.sh section 4 may build the profile twice
`BREAKOUT_PROFILE=$p make` with `p=0` still sets the variable. If the Makefile copies the existing
`BREAKOUT_TEST_FRAMES` idiom (`ifneq ($(strip ...),)`, which is "on when non-empty"), `BREAKOUT_PROFILE=0` turns
profiling **on**. The "without" build would then be a second profile build, and nothing would notice.
**Fix:** state the semantics in the plan (`ifeq ($(strip $(BREAKOUT_PROFILE)),1)`). For the "without" build, run
`env -u BREAKOUT_PROFILE make`. Then check that the two builds differ: for example, the profile build's ELF contains
its TTY format string (`strings` or `grep -c` on `app1/app1.elf`) and the plain build's ELF does not. Also say
whether `BREAKOUT_PROFILE` is a dependency of the objects. Like `BREAKOUT_TEST_FRAMES`, it will not be, so note
"make clean between them" in the Makefile header.

### 5. major: the PS3 estimate leaves out host-side work and uses a weak expansion ratio (Decision 3)
Guest-instruction counts leave out everything done in host C:
- the libc and libnx wrappers (`memset`, `memcpy`, `itoa`, the framebuffer calls);
- the soft-float helpers (`rt_fadd_d` and the others are full IEEE routines, many PPU instructions per guest FP
  instruction);
- the SIMD helpers;
- the dispatcher round trip through `rt_run` and a `switch` on every call or return that leaves a chunk.

For a frame loop these can dominate. "Instructions of generated C per guest instruction" is also only a proxy:
what the PPU runs is `ppu-gcc -O2 -mcpu=cell` output, not C text.

**Fix:** under `--count`, also count chunk dispatches in `rt_run`, and calls per wrapper and per runtime helper.
Count bytes for `memset` and `memcpy`. Take the expansion ratio from the PPU object that section 4 already builds
(`ppu-objdump -d` of `guest.o`: PPU instructions per guest word, overall or per hot chunk). Then build the estimate
as:

  dynamic PPU instructions × a stated CPI range for the in-order PPU (with load-hit-store and mispredict
  penalties) at 3.2 GHz
  + the conversion (921,600 pixels per frame)
  + upload.

State plainly that RPCS3's 46 ms is **not** a measure of real-PPU speed. It is a sanity bound at most, and the
real number is the owner's profiling run.

### 6. major: the verdict has no stated criteria (Decision 6)
Without thresholds fixed before the numbers come in, the go or no-go is a judgement call made after the fact. It
also rests on an estimate, not a PS3 measurement. **Fix:** write the criteria into the plan now. For example:
"go" if the estimate's upper bound for guest code plus conversion fits the frame budget for 30 fps (33.3 ms, given
026's frame skip), or if a named optimisation ticket credibly closes the gap; otherwise "no-go". Also state that
the verdict is provisional until the owner's `BREAKOUT_PROFILE` run, and what result would reverse it. Then have
checks.sh look for a verdict line (see finding 7).

### 7. minor: the go or no-go grep always matches (checks.sh section 5)
`grep -qiE '\b(go|no-go)\b'` matches the word "go" anywhere in the document. **Fix:** require a set line, for
example `grep -qE '^\*\*Verdict:\*\* (go|no-go)\b' docs/assessment.md`, and say that format in the plan.

### 8. minor: section 2 can skip its comparison without a word (checks.sh section 2)
`for c in "$L/old/$t"/*.c; do test -f "$c" || continue` passes if the base run wrote no `.c`, or wrote it under
another name. **Fix:** compare the known names explicitly, `nxhello.c` and `breakout.c`, and fail if either is
missing on either side. Also add `git worktree prune` after the remove, so a run that stops halfway leaves no
registered worktree behind. Nit: the old and new runs build in different folders (`$L/old` and `$L/new`). That is
fine today, since Breakout uses no `__FILE__` or `assert`, but a path that leaks into the ELF would show up as a
false difference.

### 9. minor: the checks are heavy for a slow Mac
One checks.sh run builds Breakout with devkitA64 and translates it about six times: section 2 twice, the
switch-host lane twice (`xlat_breakout` and `xlat_breakout_count`), and section 4 twice. It also compiles the large
`breakout.c` with `ppu-gcc -O2` twice. **Fix (optional):** drop the native arm64 timing from Decision 2. For
section 4, consider one plain build plus a profile build that only compiles `main.c` again, or accept the cost
and say so.

## Verdict
PLAN_CHANGES: findings 1 to 6 are major. Findings 1, 2 and 5 decide whether the measured numbers mean what the
report will say they mean. Finding 6 decides whether the go or no-go can be checked against them.
