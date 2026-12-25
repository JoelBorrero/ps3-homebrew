---
status: done
base_sha: 25157ed
rounds: 1 of 3
---
# 051: Maths functions and instruction forms

**Goal:** a translated libnx program can call newlib's maths functions and gets the bits a Switch gives, on x86-64, big-endian PowerPC and the PS3.

## What changed
- **Maths functions are translated from the program itself.** When a program calls `sqrtf`, `powf`, `atan2f` or any other function of `libm.a` without a wrapper, `recomp.py`
  translates newlib's own code out of the program's ELF. There is no list to keep. Before, the translation stopped with "is not replaced".
- **43 functions** give the same bits as devkitA64's newlib in QEMU: on x86-64, big-endian PowerPC and in RPCS3.
- **Direct calls:** a call to such a function skips the dispatcher. `sqrtf` costs 272 and `tanhf` 1,157 PowerPC instructions a call.
- **14 instruction forms** that Capture the Flag's music player and Fjordrally need, and their cheap neighbours.
- **`__assert_func`, `strcspn`, `srand`**, and `fopen` sets `errno` 2 when there is no such file.
- A maths function that a program only takes the address of is named at translation time, since a call through that pointer would stop.

## Decisions
- The host's libm is not used: it gives other last bits (910 of 5,000 `atan2` results), and our tests compare hashes.
- `sin`, `sinf` and `cosf` keep 040's code, so Starfall draws the same frames.
- Newlib's translated code is made in each build and never committed.

## Deferred (backlog, "From 051")
- newlib's notices for a package, the other small C calls, and the cost of maths in sound code.

## Lanes and results
- `tools/checks.sh 051-maths-calls`, complete, ended ALL CHECKS PASSED in 33 minutes: host 66 passed, big-endian 45, switch-host 15, switch-ps3-emulator 13, ps3-emulator 3
  (those that compile the runtime), 0 failed. The other 11 `ps3-emulator` tests were not run: they do not read a changed file.
- All programs of `switch-host` translate to byte for byte the same C as before.
- Not tested: a real PS3's bits and speed.

## Owner's checks and results
none

## Plan doc update
The online doc gets the same changes as `docs/plan.md`: this ticket's row and "Where we are".
