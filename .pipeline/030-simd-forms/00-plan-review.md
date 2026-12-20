---
verdict: PLAN_CHANGES
round: 1
---
# 030 plan review (round 1)

Light review (D19): no lanes, no RPCS3. One survey run in the lanes container, built in `/var/tmp` with the repo
mounted read-only.

## Survey run (what the plan's Decision 1 will find)
I built the patched switch-breakout with devkitA64 and no `DEFINES` (upstream's `-O2`, vectoriser on) and ran
`recomp.py --stats` with `--nx-map`. I did the same for `tests/switch/hello`, built as `xlat_nxhello/generate.sh`
builds it.

- switch-breakout: `unsupported: 18`. `objdump -d build/*.o` lists every instruction that uses a vector register:
  - `mov v30/v31.s[1], wN` (INS from a general register, .S element): 7
  - `zip1 v31.4s, v31.4s, v30.4s`: 4
  - `mov xN, v31.d[0]` and `mov xN, v31.d[1]` (UMOV X): 6
  - `ld1 {v31.s}[1], [x1]` (LD1 to one lane, no writeback): 1

  That is 7 + 4 + 6 + 1 = 18. `ldr q` and `stur q` are already supported. These are exactly 026's four forms and
  nothing else.
- nxhello: `unsupported: 0`. It already builds with upstream's flags: its generate.sh passes no `DEFINES`.

The vector code moves pairs of 32-bit integers around. Breakout has no `float` or `double` anywhere in
`third_party/switch-breakout/source/*`, so `updateWorld` is integer-only and the vectorised code does the same
integer moves the scalar code did. **Expecting unchanged frame hashes (Decision 5) is correct.** If a hash changes,
the cause is a translation bug, not a legitimate difference. `breakout_frames` needs no change: its Makefile
includes `apps/breakout/Makefile`, which calls `generate.sh`, so dropping the flag there covers it. Only
`xlat_breakout_count.expected` changes, as the plan says.

## Findings

### 1. major: files in scope miss four places that document the flag (Decision 4, Files in scope, checks.sh §6)
These files describe the `-fno-tree-vectorize` build, and none of them is in scope or in §6's regex:
- `ports/breakout/breakout.patch:5-6`: header comment, outside the hunks
- `ports/breakout/README.md:22`: a recipe command
- `docs/switch-toolchain.md:114`
- `docs/assessment.md:188,246,285`

**Why it matters:** either the implementer updates them and §6 fails with "files outside scope", or the docs are
left saying Breakout needs the flag.

**Fix:** add `ports/breakout/breakout.patch` (header comment only: `git apply` ignores text before the first
`diff`), `ports/breakout/README.md` and `docs/switch-toolchain.md` to Files in scope and to §6's regex. For
`docs/assessment.md`, either do the same or say it is a dated snapshot that stays as written.

### 2. major: Decision 1's survey set is wider than the ticket and leaves the scope open (Decision 1, Decision 4)
Decision 1 also surveys "the translator's C test programs at `-O3` (as `cvec`)". Then it makes scope "exactly that
list".

**Why it matters:**
- The 030 row in `docs/plan.md` names only switch-breakout and the libnx programs.
- The `CPROGS` other than `cfloat` and `cvec` use `-mgeneral-regs-only`, so they make no SIMD at any `-O` level.
- `cfloat` at `-O3` could pull in new forms (FP vector arithmetic, widening) that no shipped program uses.
- `cvec` is already built at `-O3`.
- The program set Decision 4 actually talks about, the `LPROGS` without `-fno-tree-vectorize`, is not in the survey
  at all. So "unless the survey's forms cover them too" can never be decided.

**Fix:** survey exactly switch-breakout and nxhello, with the recipe above. The expected result is the four forms
and 18 instructions. Keep `CFLAGS_LIBC`'s `-fno-tree-vectorize` as a non-goal (023's choice; backlog). Drop the
"unless" clause from Decision 4.

### 3. minor: the survey's reproducibility
Put the exact commands in `docs/translator.md` next to the list, so the next game's survey is the same procedure:

- the build: devkitA64, no `DEFINES`, patched copy in `/var/tmp`
- `recomp.py --stats ... --nx-map ...`
- `objdump -d --no-show-raw-insn build/*.o | grep -E '\b[vq][0-9]+'`

`--stats` prints only the unsupported count, not the forms. So the per-form list comes from objdump, or from
`rt_unsupported` lines in the generated C. The plan should say which.

### 4. minor: checks.sh §4 rebuilds Breakout a third time
§3's switch-host lane already runs `xlat_breakout/generate.sh` and `xlat_breakout_count/generate.sh`, which build
Breakout again. Both exit non-zero unless `unsupported: 0`. The switch-ps3-emulator lane builds it once more through
`apps/breakout/Makefile`.

§4 adds another devkitA64 build on a slow Mac (D19). Its comment, "the switch-host run above built it", is wrong:
§4 runs generate.sh again.

**Fix:** keep §4 if you want an explicit AC check, but fix the comment. Or make it cheap: run `recomp.py --stats`
on the ELF that `apps/breakout`'s build or the lane left behind, if one survives. Otherwise accept the cost knowingly.

### 5. minor: §1's grep also matches comments (checks.sh:21)
`apps/breakout/Makefile` never passes the flag. It appears only in the comment at line 8. `generate.sh` has it in
its header comment (line 4) as well as on line 26. The grep forces those comments to be reworded, which is the
right outcome, but the plan should say so. Otherwise the implementer may be confused by a "still builds with" FAIL
on a file that passes no flag.

### 6. nit: other checks.sh sections are correct
- §2: `--diff-filter=a` excludes only additions, so the new simd2 files are allowed. The regenerate copy is taken
  before the lanes run, and `diff -rq tests` compares against the working tree, which is right.
- §3: `xlat_simd2` is a directory, so the host lane's count picks it up. The `PASS <name>` greps match
  `tools/*-lane.sh`'s `echo "PASS $1"`.
- §6: `translator/runtime/[a-z_]+\.[ch]` matches the runtime files (`guest.h libc.c nx.c runtime.c`).

### 7. nit: simd2.S under QEMU and the error tests
`simd2.S` fits the existing `ASM` path in `regenerate.sh` (`-nostdlib`, `-I tests/translator`, `print.inc`), the
same as `simd.S`. Adding it to `ASM=` is all that is needed.

`tests/translator/src/err_vec.S` uses a four-register `TBX` as its unsupported example, which none of the four
forms touches. Its test still holds.

## Size
With the survey fixed at four forms, the ticket fits in one round:
- two inline bit moves: INS from a general register and UMOV X
- one permute: ZIP1 .4S
- one lane load: LD1 one lane, which must go through the guest little-endian load, as the big-endian lane will check
- one `.S` test
- flag and doc edits

The only extra cost is lane time, which §4 makes worse.

## Verdict
PLAN_CHANGES: fix findings 1 and 2 (scope list and regex; survey set and Decision 4). The rest is optional.
