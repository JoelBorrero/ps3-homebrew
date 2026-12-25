---
verdict: APPROVE
round: 1
---
# Code review

No blocker, no major, 3 minors, 5 nits. I found no way to a wrong number, a wrong jump or a silent run past a stop. The one wrong acceptance (m1) stops the build of the
C, loudly.

## Lanes run again
Single tests on a copy, 3 processors, no whole lane.
- host: `bash tools/host-lane.sh tests/host/xlat_simd4 tests/host/nx_libc_test.c` - 2 passed, 0 failed
- big-endian: `bash tools/big-endian-lane.sh tests/big-endian/xlat_simd4 tests/big-endian/nx_libc_test.c` - 2 passed, 0 failed
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh tests/switch-host/xlat_maths` - 1 passed, 0 failed
- switch-ps3-emulator: `PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh tests/switch-ps3-emulator/maths_frames` - 1 passed, 0 failed (3 min 19 s beside a UBSan build, nearly all of it the build)

## Plan conformance
- Acceptance criteria met: maths, forms, `--stats`, the same C, `__assert_func`, `strcspn`, `srand`. I did not measure the cost of a call again, nor repeat the 100,000-input run.
- Out-of-scope changes: none.
- Owner's checks: none.

## What I checked
- **Masks.** 3.75 million words (any bits, SIMD classes, and words 1 or 2 bits beside a valid one), decoded by the base's translator and by this one. No word that the base accepted changed. Of the newly
  accepted ones I compared about 257,900 with objdump: the names agree, and the operands too (not compared for `MOVI`, `MVNI` and `FCMLT`). The other 8,249 are m1.
- **Forms.** 1,241 of these words with registers of their own, results in a source, and one register for all, 40 inputs each. All 32 V registers and x0 to x15 go into a hash. Equal to QEMU on x86-64 (built with UBSan) and
  on big-endian PowerPC.
- **Maths.** `xlat_maths`' C under UBSan on x86-64: no report, and the expected output.
- **The reach.** In this `libm.a` each function has its own section, so a wrapper's name never shares one with a function that is taken. Its only `BR` or `BLR` is one instruction, in no function tested here. My own programs, at `-O0`
  and `-O2`: `sqrtf` in a `qsort` callback, recursion around `powf` with `sinf`'s wrapper, `tanhf` by name and through a pointer. All right.
- **Direct calls.** All guest state is in `cpu` before the call and is read again after it. A tail call or a chunk border leaves PC different from the return address, and `rt_run` goes on.
- **The note.** Silent for all 14 programs, and for a pointer that works (`sinf`, or a function that is also called by name). It names `expf`, `logf`, `tanhf`, `sqrtf` and `strcspn` when only their address is taken. It speaks without need
  when an address is only compared.
- **The same C.** All 14 programs, from the same ELF: byte for byte. Also `--count` for Breakout and Starfall. `job_same` compares what it says; `breakout` and `breakout_count` are the same program built twice, so that is 13 programs.
- **`errno`.** The word is there in every program already, so `fopen`'s write moves nothing. No base program reads it, as `__errno` stopped the translation. `sdlsave` and Starfall keep their C; `files_test` passes.
- **`checks.sh`.** `ticket_after` starts when the lanes are over, so it cannot push a test over its limit. Its largest compilers take 313 to 357 MB each, so 6 at once fit in Docker's 4 GB if no other large container runs.
  `maths_frames`' long part is its build, which has no limit; RPCS3's limit counts the run only. It is worth its place: it is the only test of `ppu-gcc`'s bits.
- **What is committed.** `generated/simd4.c` is what `recomp.py` makes from our `simd4.S`. No path, login name or listed word in the changed and new files. The row in `docs/third-party.md` is right.

## Findings
### [minor] m1. Unallocated `ADD` and `SUB` words are accepted, and the C does not link
- Where: `translator/recomp.py:1229` (with `:1232`), through the new entries `ADD 1D vec` and `SUB 1D vec`
- Failing scenario: `0x0ee28420` or `0x2ee28420` (size 3, Q = 0: no instruction) as data inside a program's code. The base gives `rt_unsupported`, which stops only if it is reached. Now the C calls `rt_v_add_1d` or `rt_v_sub_1d`,
  which do not exist: a compile error with `-Werror`, else `undefined reference`. `--stats` counts the word as supported, against `docs/translator.md:359`.
- Suggested fix: after line 1229, `if opcode != 3 and arr == '1D': return None`. Tried: the word is refused again, and 85,418 good words give the same code.

### [minor] m2. After the close, no test guards the note or the direct calls
- Where: `.pipeline/051-maths-calls/checks.sh:60` and `:80` (`job_cost`, `job_note`). The folder is deleted at close.
- Failing scenario: a later ticket makes `pointer_notes` return nothing, or `direct` empty. I planted both: no lane fails (faults C and D below). A port then meets `no code at` with no warning, or pays twice as much for each call.
- Suggested fix: in `xlat_maths/generate.sh`, check that the generated C has a direct call; for the note, a small program or a line for the backlog.

### [minor] m3. No test has a word beside the new masks
- Where: `translator/recomp.py:1121`, `:1127`; `tests/translator/src/simd4.S`
- Failing scenario: a later edit loosens a mask, so that `SQSUB` runs as `UQSUB`, or `FCMLT Dd` as `Sd`: a wrong number, silently. Four such faults changed the C of none of 5 test programs. The masks are right today.
- Suggested fix: a short list of neighbours that `decode` must refuse, `0x0ee28420` among them.

### [nit] The bad addresses of `strcspn` are not tested
- Where: `tests/host/nx_libc_test.c`, `check_strcspn`. Without either check (`translator/runtime/libc.c:842`, `:843`) every test passes.

### [nit] `fopen` with `x` on a file that exists sets no `errno`
- Where: `translator/runtime/files.c:280`. newlib gives `EEXIST` (17). The docs say that only `ENOENT` is set. A fault that sets 2 there is not caught.

### [nit] SDL's files set `errno` too
- Where: `translator/runtime/files.c:282`, reached from `sdl.c:4241`. Harmless; the docs name only `fopen`.

### [nit] "Read-only data" is not all that stays
- Where: `translator/recomp.py:1696`, `docs/translator.md:759`. The code of `libm.a` functions that are linked but not translated stays in the C as data too, for example newlib's `sinf` beside its wrapper. Up to 11.5 kB that nothing reads.

### [nit] `checks.sh` compares one program twice
- `breakout` and `breakout_count`. Dropping one saves about 15 s of processor time.

## Faults of my own
Those in `recomp.py`: judged by the generated C of `simd3`, `simd4` and `fpgen` seeds 1 to 3; C also by a run.

| Fault | Caught by |
|---|---|
| A. `UQSUB`'s mask takes `SQSUB` | nothing |
| B. `FCMLT`'s mask takes the `Dd` form | nothing |
| C. direct calls off | no lane (`xlat_maths` passes); only `job_cost` can |
| D. no notes | no lane; only `job_note` |
| E. `NEG`'s mask takes `.8B` and `.4H` | nothing |
| J. `FABD`'s mask takes its neighbours | nothing |
| K. the reach follows `BL` only, not tail calls | `xlat_maths`: the translation stops |
| G. `strcspn` without the check of `reject` | nothing |
| I. `strcspn` without the check of `s` | nothing |
| H. a failed `fopen` with `x` sets 2 | nothing |

## Still open
- The one complete run of `checks.sh`, with the rest of the four lanes, `tests/tools/run.sh`, `regenerate.sh` in a copy and `ticket_after`. It does not block the verdict.
- A real PS3's bits and speed.
