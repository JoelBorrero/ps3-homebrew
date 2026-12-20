---
status: done
base_sha: 8d65d41
rounds: 1 of 3
---
# 027: Assessment

**Goal:** a report on the translator's speed, limits and the cost of a next step, ending in go or no-go, measured
without a PS3 and with light use of the owner's Mac.

## What changed
- `translator/recomp.py --count`: a counter at every label, per object file from the map, plus chunk dispatches,
  wrapper and helper calls and `memset`/`memcpy` bytes; off by default, and without it the generated C is
  byte-identical to base_sha's.
- `tests/switch-host/xlat_breakout_count`: Breakout's per-frame counts over the scripted 600 frames.
- `apps/breakout`: `BREAKOUT_TIMING=1` (host timing), `BREAKOUT_PROFILE=1` (PPU profile lines on the TTY and in
  `/dev_usb000/breakout-profile.txt`), `frame_draw` split into `frame_convert` and `frame_draw`.
- `docs/assessment.md` (with the optimised-shape experiment in an appendix), `docs/translator.md`, `docs/breakout.md`.

## Decisions
- Verdict criteria fixed before measuring (go / go, conditional / no-go).
- **Verdict: go, provisional:** 22 to 75 ms per frame estimated on a PS3 today; a translator speed ticket estimated at
  4.0x fewer PPU instructions (2.7x needed) brings it to 7 to 25 ms. SDL2 games: 11 to 14 tickets, through the PS3
  SDK's own SDL2 by symbol.

## Deferred
- Proposed tickets 028 to 033+, the owner's PS3 profiling run, the cache risk to the 4.0x (`backlog.md`).

## Lanes and results
- host 33 and switch-host 3 passed; both `apps/breakout` builds; checks.sh ALL CHECKS PASSED (main session, after
  section 2 was amended to translate one ELF with both recompilers). PS3 lanes and RPCS3 not run, by plan.

## Owner's checks and results
- Real PS3 profiling run: not run (no PS3 at hand). Package: the session scratch folder's
  `impl027/breakout-profile.pkg`, or `BREAKOUT_PROFILE=1 make pkg`.

## Plan doc update
The Claude Docs connector cannot be reached from this session, so the doc was not updated. Make these changes there
(the same ones are in `docs/plan.md`): Status board: 027 Done. "Where we are": 020 to 027 done (every planned
ticket), 027's sentence; "Done": 027 closed after one round in a light mode; "Next": the owner's decision on 028 to
033+ and the PS3 profiling run. The changes listed in 005's, 013's, 016's to 019's and 020's to 026's summaries are
also still to make.
