---
status: draft
ticket: 043
base_sha: 66555165bf43cfbecb5312ff765228111e960d6a
lanes: host, big-endian, ps3-emulator
round: 1
---
# 043: The lost count in the threads test

## Goal
`xlat_cthreads` and `xlat_cthreads_lse` print `recursive 27` in place of 28 now and then. The mistake is in the test program:
`recurse` in `tests/translator/libsrc/cthreads.c` does `rec_count++` under the mutex it is given, and the threads give it two
different ones. Two threads can then change the count at once, and one change is lost. Fix the test, not the runtime.

## Non-goals
- The runtime (`translator/runtime`) and the translator.
- The expected output: it stays the same.

## Acceptance criteria (testable)
- [ ] Each recursive mutex has its own count, changed only while that mutex is held. The program prints their sum, still 28.
- [ ] With a yield between the read and the write of the count, the old source fails and the fixed one never does.
- [ ] The test still finds a recursive mutex that lets two threads in: a fault planted in a copy of the runtime makes it fail.
- [ ] The two host tests pass several hundred runs in a row.
- [ ] The committed files are what `regenerate.sh` makes, and no `.expected` file changes.

## Files in scope
- `tests/translator/libsrc/cthreads.c` - one count for each mutex.
- `tests/translator/generated/cthreads.c`, `cthreads_lse.c` - made again by `tests/translator/regenerate.sh`.
- No other test starts a guest thread, so none has the same mistake (see the report).

## Steps
1. Reproduce the fault on a scratch copy with a yield.
2. Give `recurse` a pointer to the count that goes with its mutex.
3. Run `regenerate.sh`, then the proofs and the lanes.

**Why not an atomic add** (the backlog's suggestion): it hides the lost count, but it is also right when the mutex does not work.
The test would then no longer show that a recursive mutex keeps other threads out. A plain add under the count's own mutex does.

## Edge cases
- Both counts are read after the joins, so the last `printf` needs no lock.
- Determinism: the sum does not depend on the order the threads run in.

## Lanes and checks
`PRIVATE_WORDS=<word list> bash .pipeline/043-threads-test-race/checks.sh` in the lanes container ends `ALL CHECKS PASSED`. It runs:
- host: `bash tools/host-lane.sh`: `host lane: 53 passed, 0 failed`
- big-endian: `bash tools/big-endian-lane.sh`: `big-endian lane: 38 passed, 0 failed`
- ps3-emulator: `bash tools/ps3-emulator-lane.sh`: `ps3-emulator lane: 12 passed, 0 failed`

## Checks for the owner
none
