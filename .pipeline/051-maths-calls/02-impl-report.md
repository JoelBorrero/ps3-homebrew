---
status: ready-for-review
round: 1
---
# Implementation report

All five steps are built, step 3 (direct calls) too. Its only fault was the one the plan expected, and the PC check covers it.
The complete run passed; see "Lanes run".

## Done (map to acceptance criteria)
- [x] **Maths.** `xlat_maths` prints a hash for each of 43 functions, every one that the plan names among them, and for `strcspn` and
      `srand`. All 45 lines equal QEMU running devkitA64's `libm.a`: on x86-64, under `qemu-ppc64` and in RPCS3 (2,000 numbers of each
      kind). With 100,000 of each kind: the same on x86-64 and `qemu-ppc64`.
- [x] **Forms.** `simd4` (2,092 lines) equals QEMU in `host` and `big-endian`. `fpgen` seeds 1 to 3 (9,612 lines each) cover each new form,
      also with the result in each source, and equal QEMU on both byte orders.
- [x] **`--stats`** gives `unsupported: 0` for `xlat_maths`; `generate.sh` checks it.
- [x] **Same C.** All 14 programs of `switch-host` give byte for byte the same C as with `base_sha`, from the same ELF. `regenerate.sh` in a copy
      changes no committed file. No expected file of the base changed.
- [x] **Cost.** `sqrtf` 272 (at most 350), `tanhf` 1,157 (at most 1,300) PowerPC instructions a call.
- [x] **`__assert_func`, `strcspn`.** Exact message with and without a function, after `stdout`, exit code 3, bad addresses. `strcspn` on empty
      strings, no match, first and last character. Checked by `nx_libc_test`; `strcspn` also against QEMU's newlib in `xlat_maths`.
- [x] **`srand`** then `rand` for 0, 1, 0x80000000 and 0xffffffff: `nx_libc_test`, and against QEMU's newlib in `xlat_maths`.

The review's findings: M1 `nx_libc_test`; M2, m7 `simd4` and `fpgen`; m1 a note on `stderr` (checked in `ticket_after`); m2, m3 `nx_libc_test`; m4 the row
in `docs/third-party.md`; m5 one function each, not inlined; m6 `ticket_after`; m8 and the `libc.a` nit in `docs/translator.md`.

The two games' ELFs, with this code (they are outside the repo): both have no unknown word. Capture the Flag's `host.elf` translates.
Of Fjordrally's two ELFs one translates; the other stops at `setvbuf`, a non-goal.

## Deviations from plan (and why)
- `translator/runtime/files.c` is in scope: `fopen` set no `errno`, so m3's test could not pass. It now sets 2 (`ENOENT`) when it finds no
  file to read. The other failures of `fopen` still set nothing.
- `tests/big-endian/nx_libc_test.c` is new too: `errno`'s word has a byte order.
- The decoder wrote `movi` in the comment of an `MVNI`. It now writes `mvni`, with the immediate before it is inverted. No program had one.
- The checks count only `sqrtf` and `tanhf`. The other costs in the plan are the prototype's and were not measured again.

## Faults planted
25 faults, each in a copy; the tests ran on x86-64. Without a fault, all pass. Each was caught by at least one test.

| Fault | Caught by |
|---|---|
| fused multiply-add in two steps | `xlat_maths`: 14 of 45 lines |
| libm's tables left out | `xlat_maths`: 20 lines |
| PC check of step 3 removed | `xlat_maths`: 16 lines |
| `__errno` gives 0 | `nx_libc_test`, `xlat_maths`: both stop |
| `__errno` gives the address + 4 | `nx_libc_test` only |
| `fopen` sets no `errno` | `nx_libc_test` |
| `USHR .2S #32` as 0; `USHR Dd #64` as 0 | `simd4`: 2 lines each |
| `FABD` keeps the sign | `simd4`: 46 lines |
| upper half kept in `.2S`; kept in `.8B`; written in `.8B` | `simd4`: 254, 128, 120 lines |
| `BIT` and `BIF` swapped | `simd4`: 16 lines |
| `UQSUB` wraps | `simd4`: 18 lines |
| `UMOV` index halved | `simd4`: 50 lines |
| `UMAXP` signed | `simd4`: 50 lines |
| `UMAXP` written lane by lane | `simd4`: 22 lines, only where the result is a source |
| `FCMLT` of -0 true | `simd4`: 2 lines |
| `CNT` not masked; `MVNI` not inverted | `simd4`: 26, 52 lines |
| `srand` sign-extends | `nx_libc_test`, `xlat_maths` |
| `strcspn` as `strspn` | `nx_libc_test`, `xlat_maths` |
| assertion's message before `stdout` | `nx_libc_test` |
| the wrapper's priority removed | Starfall's C differs from the base's |
| the four new names get stubs | Starfall's C differs from the base's |

## Lanes run
**The complete run**, on `c43ca41` with the two edits below in this folder:
`PRIVATE_WORDS=<word list> bash tools/lanes-container.sh --whole 'bash tools/checks.sh 051-maths-calls'`. 32 min 55 s, 6 jobs at once, exit code 0. No job failed or met
its limit. Its last lines:

```
sqrtf 272, tanhf 1157 PowerPC instructions a call
slowest: tests-tools 1463 s, switch-ps3-emulator/starfall_frames 639 s, switch-ps3-emulator/maths_frames 471 s
host: 66 passed (63 + 3), 18 by exit code only
big-endian: 45 passed (43 + 2), 7 by exit code only
switch-host: 15 passed (14 + 1)
ps3-emulator: 3 passed (14 + 0); left out by PS3_TESTS: basics3d_frames hello_frames input_frames kart_frames kart_packs_frames kart_rivals_frames lane_selftest saves_disk split_frames sprites_frames triangle_frames
switch-ps3-emulator: 13 passed (12 + 1)
ALL CHECKS PASSED
```

The coordinator added the `ps3-emulator` lane before this run: `heap_budget`, `xlat_cthreads` and `xlat_cthreads_lse` compile `translator/runtime`. The plan's `lanes:` line
names the lane now, and `PS3_TESTS` in `checks.sh` those three tests. A first run, without the lane, was stopped after about a minute for this; it
had no result.

Before it, single tests in the lanes image with 3 processors:
- host: `bash tools/host-lane.sh` with `xlat_simd`, `xlat_simd2`, `xlat_simd3`, `xlat_simd4`, `xlat_cfbench`, `xlat_cstr`, `nx_libc_test.c`, `files_test.c`,
  `libm_test.c`, `heap_test.c` - 10 passed, 0 failed
- big-endian: `bash tools/big-endian-lane.sh` with `xlat_simd3`, `xlat_simd4`, `nx_libc_test.c`, `files_test.c`, `libm_test.c` - 5 passed, 0 failed
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh` with `xlat_maths`, `xlat_sdlsave` - 2 passed, 0 failed
- switch-ps3-emulator: `PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh` with `maths_frames` - 1 passed, 0 failed
- `ticket_before` and `ticket_after` of `checks.sh`, called as `tools/checks.sh` does: all 21 jobs passed
- `recomp.py --count` and `--count=words` of `xlat_maths`: built, and the same output
- The private word list: no hit in the changed and new files

## Times, on a Mac that other containers shared
- `xlat_maths`: `generate.sh` 8 s, GCC 29 s, the run 0.2 s. For big-endian: GCC 32 s, the run 1.1 s.
- `maths_frames`: 2 min 24 s for the lane script, nearly all of it the build.
- `ticket_after`: 5 min 26 s with 3 processors. A complete run starts 6 jobs at once.

## Instruction counts
`job_cost` in `checks.sh`: `env -i qemu-ppc64 -one-insn-per-tb -d exec` on a program built with `powerpc64-linux-gnu-gcc -std=c11 -O2 -mcpu=cell -static`. It takes the
trace lines between two calls of `rand` around 64 calls, less those of the same loop without the call.

## Known gaps / doubts
- 11 tests of `ps3-emulator` did not run: they do not compile the translator's runtime.
- A real PS3 was not tried, for its bits or its speed.
- `cos`, `tan`, `tanf`, `sincos`, `ldexp`, `scalbn` stay unsupported, as planned.
- The note of m1 sees addresses in relocated data and in `ADRP` + `ADD` pairs. One loaded in another way is not named.
- `shellcheck` is not on the Mac; `checks.sh` and `generate.sh` only had `bash -n` and their runs.

## For the backlog
- The text of `COPYING.NEWLIB` must go with a package that has translated maths code, before one is shared (m4).
- A program built with `-flto` translates and prints empty lines, without a message; the base does the same (the review's nit).
- `sscanf`, `vsnprintf`, `time`, `setvbuf` and the other small calls in the plan's table, each with its port.
- The first port must measure its sound code: `tanhf` and `expf` for each sample may be too slow.

## Owner's checklist and results
none

## Round 1 fixes
The "Fix plan" of [04-triage.md](04-triage.md), and nothing else. The generated C of all programs is as it was.
- **m1.** `recomp.py` refuses size 3 with Q = 0 among the instructions with three registers of the same type (the bitwise ones have no size). objdump calls
  `0x0ee28420` and `0x2ee28420` undefined too.
- **m2.** `xlat_maths/generate.sh` fails when the C has no direct call. It also translates `tests/switch/maths/note/note.c`, which takes the address of `expf`,
  `tanhf` and `sinf`: the note must name `expf` and no other. `maths_frames` runs the same script.
- **m3.** New host test `tests/host/xlat_refused`, without cross tools. It takes one word of each of 32 new forms, changes each fixed bit, one at a time,
  and prints which neighbours the decoder takes; all others must be refused. The two words of m1 are in it. This is more than the short list
  that was asked for, but shorter to write, and no fixed bit is left out. Every word it takes has the same name in objdump.
- **Nits.** `strcspn` with either address bad; the two sentences in `docs/translator.md`; `breakout_count` is out of `job_same`.

| Fault, planted again | Caught by |
|---|---|
| A `UQSUB` takes `SQSUB`; B `FCMLT` takes `Dd`; E `NEG` takes `.8B` and `.4H`; J `FABD` takes its neighbours with U = 0 | `xlat_refused`, each |
| m1's line removed | `xlat_refused` |
| C direct calls off; D no notes | `xlat_maths`, in `generate.sh`, each |
| G, I `strcspn` without either check | `nx_libc_test`, each |

**Run again**, single tests, 3 processors:
- host: `xlat_refused`, `nx_libc_test.c`, `xlat_simd4` - 3 passed, 0 failed; big-endian: `nx_libc_test.c` - 1 passed, 0 failed
- switch-host: `xlat_maths` - 1 passed, 0 failed; switch-ps3-emulator: `maths_frames` - 1 passed, 0 failed
- `ticket_before`: no failure. `job_same`: the same C for all 13 programs. `regenerate.sh` in a copy: no file differs.
