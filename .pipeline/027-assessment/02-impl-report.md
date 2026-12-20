---
status: awaiting-owner
round: 1
---
# Implementation report

## Done (map to acceptance criteria)
- [x] `recomp.py --count` exists (with `--map` or `--nx-map` translations only; anything else prints the usage, exit
      2). It follows the triage:
  - one `rt_guest_insns[i]++` after every `L_<addr>` label, with one counter per object file of the map;
  - `rt_count_dispatches++` at the top of each chunk, `lib_*` stub and `nx_entry`;
  - a counter per runtime wrapper at each call site and stub;
  - a counter per out-of-line helper (`rt_f*`, `rt_icvtf_*`, `rt_v_*`, `rt_syscall`), written as
    `(rt_count_calls[i]++, rt_x)(...)` so a conditional call (`FCCMP`) counts only when made;
  - `memset` and `memcpy` bytes (`x2`).

  The counters are defined in the generated C (which also defines `RT_COUNTING`) and declared in
  `translator/runtime/guest.h`. That is the only runtime change. Without `--count`, Breakout's C is byte-identical to
  base_sha's recompiler's (checked by hand on the same ELF, and by checks.sh section 2 for `xlat_nxhello` and
  `xlat_breakout`).
- [x] `tests/switch-host/xlat_breakout_count` prints per-frame guest instruction counts (min, median, mean, max) for
      frame 1, attract (2 to 9) and play (10 to 600), and per phase the counts by object, dispatches, calls and bytes.
      `.expected` holds those counts.
- [x] host and switch-host lanes pass (inside checks.sh, below).
- [x] `apps/breakout` builds with `BREAKOUT_PROFILE=1` (`ifeq ($(strip $(BREAKOUT_PROFILE)),1)`) and without it.
      The profile string is in one ELF only (checks.sh section 4).
- [x] `docs/assessment.md`: measurements labelled by source, the PS3 estimate with assumptions and a range,
      completeness, the SDL2 step's cost, the verdict by the fixed criteria, and the owner's real-PS3 check.
- [x] No personal data; nothing built from libnx in the repo (checks.sh section 6).
- [ ] checks.sh does not end `ALL CHECKS PASSED` yet: section 2 is wrong (it compares builds from two folders,
      whose build-id differs); the exact fix is under "Lanes run". Everything else passed.

Numbers (details and sources in `docs/assessment.md`):
- **counted:** 4,207,079 guest instructions per play frame (mean; median 4,209,699), 99.96% in `renderer.o`, 119
  dispatches, 8,304 `memcpy` bytes, no `memset` and no FP or SIMD helpers. Two fill loops are 98.6% of the work.
- **measured, emulated x86-64 (lanes container, Rosetta):** guest 5.71 ms per play frame, conversion 0.62 ms
  (median of 3 runs).
- **measured, PPU code:** 11.4 PPU instructions per guest instruction run (19.1 static). Loop A is 29 PPU
  instructions per iteration (3 guest), loop B 59 (4 guest).
- **estimated:** guest 20 to 66 ms per frame, conversion and upload 2 to 9 ms, so guest + conversion 22 to 75 ms
  (CPI 1.5 to 4 at 3.2 GHz).

  The optimisation (028) was estimated from hand-shaped C compiled with `ppu-gcc`: 4.0x fewer PPU instructions,
  giving 7 to 25 ms.
- **Verdict: go**, provisional. Applied exactly as written:
  - the upper bound of 75 ms does not fit 33.3 ms;
  - the lower bound of 22 ms is not above 100 ms;
  - the named ticket 028's estimated 4.0x gain against the 2.7x needed closes the gap at the upper bound.
- **SDL2:** 11 to 14 tickets. devkitPro's SDL 2.28.5 calls 50 libnx functions, 21 EGL functions and 143 other
  library functions. The route is SDL2 by symbol to the PS3 SDK's own SDL 2.0.13 portlib.

## Deviations from plan (and why)
- **The profile line also goes to a USB file.** The profiling build appends each line to
  `/dev_usb000/breakout-profile.txt` when a USB stick takes it, as well as printing it on the TTY. The plan doc
  (`docs/plan.md`, lanes) says a real PS3 has no TTY log, so the owner's check, "send its TTY lines", could not be
  done on a PS3 otherwise. This file route is **untested**: no RPCS3 or PS3 run in this ticket.
- **`frame_draw` was split.** It became `frame_convert(rgba, stride, texture)` plus `frame_draw(texture)`
  (`apps/breakout/source/frame.[ch]`), so the profiling build can time the conversion apart from draw and flip.
  Behaviour is unchanged. The switch-ps3-emulator lane, which would show that on the PS3 side, was not run (out of
  this ticket).
- **The counters live in the generated C**, declared in `guest.h`, not in the runtime. The plan's Decision 1 said
  "a counter in the runtime"; the triage asked for per-object counters, whose number only the generated C knows.
  `runtime.c`, `libc.c` and `nx.c` are unchanged.
- **The 'render versus updateWorld' split is per object file** (`renderer.o` versus `gamelogic.o`), as the triage
  says.
- **Two experiments outside the repo**, used only for the estimate and described in the assessment:
  - per-label counts (the `--count` C rewritten with one counter per label);
  - hand-written "optimised shape" loops compiled with `ppu-gcc`.

  Their scripts are in the session scratch folder (`/scratch/impl027/tools/`), not committed.
- `docs/plan.md` was not edited (the main session refreshes it at close); the proposed status-board rows are in the
  assessment's Verdict section.
- Native arm64 timing was dropped, as the triage says.

## Lanes run
In the lanes container (`ps3-homebrew-lanes`, `ps3dev-opt` at `/opt`, devkitPro's volume at `/opt/devkitpro`), once,
through checks.sh:
- checks.sh: `PRIVATE_WORDS=/scratch/private-words.txt bash .pipeline/027-assessment/checks.sh` - **CHECKS FAILED**,
  only in section 2:
  `FAIL: xlat_nxhello: nxhello.c differs from base_sha's without --count` and the same for `xlat_breakout`. Sections
  1 and 3 to 7 printed no failure: lanes, both apps/breakout builds, the profile string in one ELF only, the report's
  headings and verdict line, privacy, build outputs and scope.
- host (inside checks.sh): `bash tools/host-lane.sh` - `host lane: 33 passed, 0 failed`.
- switch-host (inside checks.sh): `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh` -
  `PASS tests/switch-host/xlat_breakout`, `PASS tests/switch-host/xlat_breakout_count`,
  `PASS tests/switch-host/xlat_nxhello`, `host lane: 3 passed, 0 failed`.

**checks.sh section 2 is wrong, not the code.** It builds the program twice, in `$L/new/<t>` and `$L/old/<t>`, and
compares the two translations. Two devkitA64 builds in different folders differ in their GNU build-id note, which
reaches `guest_bytes`. This is backlog 024: "The generated C differs between build folders in two `guest_bytes`
lines".

Confirmed here:
- this ticket's recompiler, without `--count`, on Breakout ELFs built in two folders gives C that differs only in
  those 3 lines of the build-id note;
- base_sha's `recomp.py` and this one, run on the **same** ELF and map, give byte-identical C for both `xlat_nxhello`
  and `xlat_breakout` (`cmp`: `NXHELLO_IDENTICAL`, `BREAKOUT_IDENTICAL`).

checks.sh was not edited, and was not rerun, since it fails the same way until section 2 is fixed. **Exact fix:**
translate the same ELF with both recompilers. This also drops the worktree and two devkitA64 builds. Replace section
2 (from `# 2.` to `git worktree prune`) with:

```bash
# 2. Without --count, generated C is unchanged from base_sha's recompiler. Both translate the same ELF: builds in
#    different folders differ in their GNU build-id note (backlog 024).
git show "$BASE:translator/recomp.py" > "$L/recomp-base.py" || bad "cannot read base_sha's recomp.py"
for t in xlat_nxhello xlat_breakout; do
  mkdir -p "$L/new/$t"
  bash tests/switch-host/$t/generate.sh "$L/new/$t" > "$L/new-$t.log" 2>&1 || bad "$t generate.sh failed (log: $L/new-$t.log)"
  case $t in
    xlat_nxhello) c=nxhello.c elf=hello/hello.elf map=hello/build/hello.map ;;
    *) c=breakout.c elf=src/switch-breakout.elf map=src/build/switch-breakout.map ;;
  esac
  python3 "$L/recomp-base.py" "$L/new/$t/$elf" "$L/old-$c" --nx-map "$L/new/$t/$map" > "$L/old-$t.log" 2>&1 \
    || bad "base_sha's recomp.py failed on $t (log: $L/old-$t.log)"
  if test -s "$L/old-$c" && test -s "$L/new/$t/$c"; then
    cmp -s "$L/old-$c" "$L/new/$t/$c" || bad "$t: $c differs from base_sha's without --count"
  else
    bad "$t: $c missing on one side (logs: $L/old-$t.log, $L/new-$t.log)"
  fi
done
```

Before checks.sh, run once by hand:
- The count test:
  - `generate.sh`, then `gcc -std=c11 -O2 -Wall -Wextra -Werror ...` and a run. The output became `.expected`.
  - The `--count` run takes 5.1 s in the container, against the lane's 10 s timeout. The margin is 2x.
- The byte-identical check: the same ELF translated by base_sha's `recomp.py` and by this one, without `--count`.
  `cmp` gave identical.
- The timing build: 3 runs with `BREAKOUT_TIMING=1`.
- `BREAKOUT_PROFILE=1 make pkg`: built twice, the second time after the USB-file change. The package is at
  `/scratch/impl027/breakout-profile.pkg`, the session scratchpad mounted at `/scratch`.

PS3 lanes, RPCS3 and the big-endian lane were not run, as the plan says.

## Known gaps / doubts
- **The PS3 numbers are estimates.**
  - The CPI range (1.5 to 4) is an assumption, not a measurement. It is the widest source of error.
  - The expansion ratio has about ±10% from attributing PPU instructions to labels through `-g` line tables. 2,969
    static instructions are unassigned, mostly the chunk-entry `switch`.
  - The RSX-memory write bandwidth (1 to 4 GB/s) is an assumption.
- **The optimisation gain (4.0x) is estimated** from hand-written C of the shape a better translator could emit, at
  equal CPI. 028 has to show it. The verdict "go" depends on it, as the criteria allow. If it were under 2.7x, the
  verdict would be "go, conditional".
- **Play speed:**
  - "Go" is at the criteria's 30 fps bound. Upstream play speed needs about 16.7 ms per loop iteration (the game
    updates every third iteration), and the optimised estimate (7 to 25 ms) reaches that only in its lower half.
  - The assessment says so and lists 029 (no conversion).
- **SDL2:**
  - The ticket count is an estimate from the import analysis, not from any SDL2 game.
  - Floating-point cost on the PPU, which SDL2 games will have, is unmeasured: Breakout has no floating point.
- **The count test's runtime margin:** 5.1 s against the 10 s lane timeout. It could fail on a heavily loaded Mac.
  If it does, the fix is not a longer timeout. It is cheaper counting, for example one add per straight-line run of
  labels, keeping the per-label exactness at entries.
- `frame.c`'s split changes the normal build's code: same behaviour, not run in an emulator here.

## Owner's checklist and results
1. When a PS3 is at hand: run the profiling build of Switch Breakout and send its TTY lines.

   How to do it:
   - Install `breakout-profile.pkg` (built at `/scratch/impl027/breakout-profile.pkg`, or rebuild with the command in
     `docs/assessment.md`). It replaces "Switch Breakout", with the same title ID.
   - Have a FAT32 USB stick in so that it is mounted as `/dev_usb000`.
   - Play for 30 s or more, then quit with START.
   - Send the `breakout: profile ...` lines from `breakout-profile.txt` on the stick, or from the TTY.

   What would reverse the verdict is in `docs/assessment.md`, "Owner's check on a real PS3": it becomes go,
   conditional if C + G/4.0 > 33,300 us.

   Result:
   Log or screenshot:

## Rerun after the checks amendment (main session)
- checks.sh with section 2 rewritten (same ELF, base_sha's `translator/` and this one): **ALL CHECKS PASSED**.
