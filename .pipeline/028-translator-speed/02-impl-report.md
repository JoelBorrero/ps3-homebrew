---
status: awaiting-owner
round: 1
---
# Implementation report

Done in the plan review triage's order, one lane at a time (D19), with no RPCS3 on the owner's screen.

## Done (map to acceptance criteria)
- [x] **Step 1 first: `--count=words` and `tools/expansion.py`, checked on base_sha's generator before any generator
  change.** `recomp.py --count=words` is `--count` plus `rt_count_word[i]++` at every word and `rt_count_chunk[j]++` at
  each chunk entry (with address tables), defined in the generated C; `--count` is unchanged. `tools/expansion.py
  --breakout <dir> [--recomp <recomp.py>]` does what M4 says: per-word counts from the current recompiler's
  `--count=words` run of the 600 scripted frames (a harness around `xlat_breakout_count/main.c`), the uncounted C from
  the recompiler under test with `dirname(recomp)/runtime`, `ppu-gcc` at the app's flags plus `-g`, and
  `ppu-objdump -dl --inlines`; chunk prologue and tail instructions are charged per chunk dispatch; it prints the
  unassigned share (fails above 5%) and ends `ratio: <float>`. On the unchanged generator it gave **11.37** (027: 11.4;
  loops A and B 29 and 59 PPU instructions per iteration, as 027 found).
- [x] **Step 2: entry points and the missed-entry test.** `Entries` in `recomp.py`: chunk starts, `STT_FUNC` symbols,
  the program start (ELF entry; `main` for `--map`/`--nx-map`), the word after each `BL`/`BLR`, `ADR` values,
  `ADRP`+`ADD` pairs (per function), 8-aligned data words of the loaded (relocated for `--nx-map`) image outside the
  executable sections whose value is a translated word, direct branches from another chunk, and every word of a
  function holding a `BR` (B1's conservative rule; idiom decoding not done). Cases and labels only at entries (plus
  goto targets). `--stats` prints `entries: <n> of <m> words` and `functions kept whole: <k>` before `unsupported:`.
  A stripped ELF is refused. `tests/host/xlat_entry` added. Test C regenerated; all host xlat tests and the
  switch-host lane passed at this step.
- [x] **Step 3: locals, per-flag liveness, the arena once per chunk.** `x0`..`x30`, `xsp`, `nf`..`vf` are locals,
  loaded unconditionally before the `switch` (only those used), written back (only those written) before every
  `return` and before every call that receives `cpu` (wrappers, `rt_syscall`), all reloaded after such a call; no
  write-back before the stops. Flag helpers (`g_adc*`, `g_nz*`, `g_setnzcv`) take pointers to the flag locals, 0 for
  dead flags, from a backward per-flag liveness pass (all four live at exits and calls). `--count` code reads the
  locals. Loads and stores take `mem`, `mem_lo`, `mem_n` (new `g_ld*m`/`g_st*m` in `guest.h`, always inlined); the
  runtime keeps `g_ld*`/`g_st*` on the globals. Chunking and `rt_run` round trips unchanged. Test C regenerated.
- [x] `tools/expansion.py` on Breakout: **3.67** after 028 (at most 4.2), **11.37** on base_sha's generator (10 to 13).
  Gain 3.10x.
- [x] Missed-entry test (host lane): `tests/host/xlat_entry` (gen.py builds the ELF, generate.sh translates, builds
  and runs it): exit 3 and `recomp: no code at 0x40106c` for `t_adr + 4` reached through `ADR` + `ADD #4`; and the
  symbol, return-address, `ADR`, `ADRP`+`ADD`, data-word, jump-table and cross-chunk entries all entered.
- [x] All `tests/host/xlat_*`, `tests/switch-host/*`, `tests/switch-ps3-emulator/*` pass; every `.expected` file and
  `tests/translator/expected` unchanged from base_sha (checks §2); the committed generated C is what regenerate.sh
  makes (§2b).
- [x] host, switch-host, big-endian and switch-ps3-emulator lanes pass (checks §3).
- [x] `docs/translator.md`: new sections "Entry points (028)", "Locals and flags (028)", "Measuring the translated
  code (028)"; Overview, `--stats`, Input (stripped ELFs), Guest state (the arena helpers), Generated C, Calls,
  Counting, Tests and Limits updated. `docs/assessment.md`: "After 028" (ratios, hot-loop path counts, the estimate
  with 027's CPI and bandwidth ranges, labelled measured/estimated).
- [x] No personal data; nothing built from libnx in the repo (checks §5).
- [x] `checks.sh`: ALL CHECKS PASSED (`expansion: base 11.37, now 3.67`).
- [x] `/scratch/impl028/breakout-profile.pkg` (the session scratch folder's `impl028/breakout-profile.pkg`):
  `apps/breakout` built with `BREAKOUT_PROFILE=1 make pkg` after 028, in the container (ppu-gcc `-Werror` passes on
  the new C).

## Deviations from plan (and why)
- **`xlat_entry` translates an ELF, not `--raw` words.** M3 says `recomp.py --raw`. Raw input has no symbols and no
  data section, so it cannot show the symbol and data-word kinds (and the whole raw program would be one function,
  kept whole by the jump-table rule). `gen.py` writes a minimal static ELF in Python instead (text, data, symtab); it
  still needs only python3 and the host gcc.
- **Two attributions in `tools/expansion.py`.** With `--inlines` and each instruction charged to the outermost line in
  the generated C (what M4 describes), base_sha's generator gives **15.51**, not 11.4: 027's method used the
  innermost line (inlined `guest.h` code went with the instruction before it). To keep the target's units and the
  checks' 10-13 band meaningful, `ratio:` (the last line) is 027's attribution, reproduced exactly (11.37; loops 29 and
  59). The inline-aware ratio is printed too (`ratio (inline-aware):`, with stop paths and `.cold` parts not charged):
  15.51 before, **5.64** after (2.75x). The unassigned share is checked for both (0.0000 and < 0.0001). This is
  documented in translator.md and assessment.md.
- **Jump-table data skipped.** GCC puts the `switch` tables in `.text` as `.long` words; 027's static count (13,007)
  included them. The tool does not count them as instructions (they never run).
- **`docs/plan.md` not edited** (in scope, but the 028 row is the close's job).

## Lanes run
- host (step 2, step 3): `bash tools/host-lane.sh tests/host/xlat_*/` in the lanes container: 18 passed, 0 failed
  (both times).
- switch-host (step 2, step 3): `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh`: 3 passed, 0 failed (both
  times; `xlat_breakout` hashes and `xlat_breakout_count` counts unchanged).
- big-endian: `bash tools/big-endian-lane.sh`: 24 passed, 0 failed.
- expansion: `python3 tools/expansion.py --breakout /scratch/impl028/exp-base` before any generator change: ratio
  11.37; after step 3, `--breakout /scratch/impl028/exp-new`: ratio 3.67 (inline-aware 15.51 and 5.64).
- `apps/breakout` profiling build: `BREAKOUT_PROFILE=1 make -C /scratch/impl028/breakout-profile pkg`: rc 0.
- checks (includes host 34 passed, switch-host 3, big-endian, switch-ps3-emulator with `nxhello_frames` and
  `breakout_frames`, both expansion runs, regenerate in a copy, scope, personal data):
  `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/028-translator-speed/checks.sh` in the lanes container:
  `expansion: base 11.37, now 3.67`, **ALL CHECKS PASSED** (5 min 41 s). The switch-ps3-emulator lane ran only there,
  headless.
- Extra, not lanes: 20,000 seeded random words through `--raw` (8 files) compiled with `gcc -O1 -Werror`, two with
  `gcc -O2 -Werror` and one with `ppu-gcc -O2 -Werror`: all compile. The six `err_*` programs still stop with their
  messages and exit 3; `cexit` still matches `qemu-aarch64` (stdout, stderr, exit 3).

## Known gaps / doubts
- **Both ratios are static attributions.** Code GCC duplicates (loop A is unrolled by two; preheaders) is charged each
  time its word runs. Counted by hand on the paths, loop A is **8** PPU instructions per iteration after 028 (41
  before) and loop B **12**, about 2.8 per guest instruction for 98.6% of the work, so the true figure is probably
  below 3.67. The inline-aware 5.64 is the pessimistic end; under it the estimate's upper bound is 41.6 ms, not 30.2
  (assessment.md, "After 028").
- **Jump tables keep their function whole** (B1's minimum). Breakout's hot loops are not affected; a `switch`-heavy
  hot function would be. Decoding the idiom is left for later.
- **Entries the analysis cannot see stop the program** (by design): a pointer computed by arithmetic on a code
  address into the middle of a function. No translated test does that; `xlat_entry` checks the stop.
- **checks.sh at close:** §2 lists `tests/host/*.expected` against base_sha; once `tests/host/xlat_entry.expected` is
  committed, `git diff --name-only $BASE` will list it as added and §2 will fail on a re-run after the commit. Exact
  fix, in §2: add `--diff-filter=a` (leave out added files) to that `git diff` (`changed=$(git diff --name-only --diff-filter=a "$BASE" -- ...)`),
  or exclude the file with `':(exclude)tests/host/xlat_entry.expected'`. Before the commit it passes as is.
- 027's memory-write risk (the 3.7 MB frame against the 512 KB L2) is still unmeasured, as the plan says.

## Owner's checklist and results
1. When a PS3 is at hand: 027's profiling build, rebuilt after 028, on a real PS3. A ready-built package is in this
   session's scratch folder, `impl028/breakout-profile.pkg` (or build it as in docs/assessment.md, "Owner's check on
   a real PS3"). Compare `G + C` with 33,300 us directly (assessment.md, "After 028").
   Result:
   Log or screenshot:
