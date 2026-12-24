---
verdict: APPROVE
round: 2
---
# Code review

## Lanes run again
None, as the coordinator asked: another ticket holds the lock. The lane results are those of the implementer's one complete run of
`checks.sh`, on 2026-12-24 from 13:54 to 14:23. Its log ends `ALL CHECKS PASSED`, exit 0, after 1,709 s.
- host: `bash tools/host-lane.sh` - `host lane: 53 passed, 0 failed`
- big-endian: `bash tools/big-endian-lane.sh` - `big-endian lane: 38 passed, 0 failed`
- ps3-emulator: `PS3_TIMEOUT=300 bash tools/ps3-emulator-lane.sh`, in four parts - 4, 3, 4 and 1 passed, 0 failed, all 12 tests

**The run is of the final files, as far as times show.** The source, the generated files and `checks.sh` were last written between 13:04 and
13:08, before the run started. Only the report changed after it. The log holds no checksums, so this rests on the file times. The files
reviewed have these SHA-256 values (first 16 digits):

| File | SHA-256 |
|---|---|
| `.pipeline/043-threads-test-race/checks.sh` | `2ad083a61c56848b` |
| `tests/translator/libsrc/cthreads.c` | `71515aa957aae577` |
| `tests/translator/generated/cthreads.c` | `26093c26d26a9dc8` |
| `tests/translator/generated/cthreads_lse.c` | `d11a740f2037fd4c` |

The log shows git working (HEAD, the base commit, 692 files) and every lane. The other checks (the source, `regenerate.sh`, no `.expected`
change, nothing written in the repo, private words, scope) print only when they fail. No `FAIL` line and the last line show they passed.

## Plan conformance
- Acceptance criteria: all met.
- Out-of-scope changes: none.
- Owner's checks: none.

## Round 1's findings
1. **Major, the committed test missed a recursive mutex that never locks: closed.** The reviewer planted the same fault as in round 1 and built
   the committed generated files on the host:

   | Program | Runtime | Runs | Failed |
   |---|---|---|---|
   | `cthreads` | planted fault | 50 | 46 |
   | `cthreads_lse` | planted fault | 50 | 45 |
   | `cthreads` | as it is | 50 | 0 |
   | `cthreads_lse` | as it is | 50 | 0 |

   In every failed run only the `recursive` line was wrong. ThreadSanitizer, on the C source built for the Mac, ran 3 times and reports
   nothing in `recurse` nor at the last `printf`; its one report is the spin test's `volatile` flag, as before.
2. **Minor, `saves_disk` waits for disk syncs: closed.** Only that test gets the memory disk, and it passed in the complete run.
3. **Nit, the report's table: closed.**

Also checked:
- **Generated files:** made again in a copy whose `generated` and `expected` folders were emptied first. `tests` was identical.
- **`checks.sh` is no looser.** The time limit is still 300 s. The four parts must pass 4, 3, 4 and 1 tests, and 12 different tests in all.
  The new part's exit code is checked too. With no `/memdisk`, and with a plain folder there, it stops with exit 2. It has one new
  check, for the yield in the source.

## Findings
None.

## Still open
- One run of a program can miss the planted fault by chance (4 and 5 of 50 here). The report says so. It is not a finding: a working
  mutex never fails the test, so the lanes stay deterministic.
