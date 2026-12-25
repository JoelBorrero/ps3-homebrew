---
status: approved
ticket: 051
base_sha: 25157edb8435df9b0175a3c6c8675346c099cd4d
lanes: host, big-endian, switch-host, ps3-emulator, switch-ps3-emulator
round: 1
---
# 051: Maths calls and instruction forms

## After the review
Every finding of [00-plan-review.md](00-plan-review.md) is accepted. What changed:
- **M1, m3:** new `tests/host/nx_libc_test.c` calls the four new wrappers directly, stops in a child process. `xlat_maths` calls `strcspn` and
  `srand` too. A failed `fopen` must leave 2 (`ENOENT`) in the word `__errno` gives. Today `fopen` sets no `errno` (041), so
  `translator/runtime/files.c` sets it, and is in scope.
- **M2, m7:** `simd4` and `fpgen` run each form also with the result in its first and in its second source. The upper half is planted in `.8B` too.
- **m1:** taking the address of a libm function that is not translated, or of a new name, gives a note on `stderr` that names it.
- **m2:** `__assert_func` flushes `stdout` first, and the exit code is 3.
- **m4:** newlib's row in `docs/third-party.md` names `COPYING.NEWLIB`, whose text must go with a package before one is shared.
- **m5:** one function, not inlined, for each maths function of the program. The report gives the build time.
- **m6:** the checks translate one ELF twice, with both translators, for all 14 programs. The common checks run `regenerate.sh` in a copy.
- **m8, nits:** sentences in `docs/translator.md`: direct calls in `--count`, `libc.a`'s own `frexp` and others. `-flto` is for the backlog.
- **No package** for the owner. If step 3 brings a fault without an explanation, stop: it is the first thing to drop.

## Goal
A translated libnx program can call newlib's maths functions and gets the bits a Switch gives, on x86-64, big-endian PowerPC and the
PS3. The instruction forms and the few C calls that the two likeliest next games need are there. Capture the Flag is the recommended
one, so its needs come first; Fjordrally's come second. The owner has not chosen yet, and the ticket serves both.

## What each game needs
| | Capture the Flag (its SDL2 draft and libxm) | Fjordrally |
|---|---|---|
| Maths | `exp2f` 3, `sqrtf` 2, `log2f` 1 | `powf` 19, `expf` 13, `hypotf` 11, `sqrtf` 8, `atan2f` 4, `fmodf` 2, `tanhf` 2, `atanf` 1, `sqrt` 1 |
| C calls in this ticket | `__assert_func` (75 in the objects, 48 in the linked program), `strcspn` 1 | none |
| Unknown words | 10 in 9 forms, all in libxm | 23 in 7 forms |

Its rules, computer players and scene code need nothing. With the prototype both games have no unknown word and no missing maths call.

**If only Capture the Flag is taken,** step 1b, step 3 and `srand` can go: the forms `FABD`, `FCMLT`, `ADD`/`SUB` `Dd` and `.2S`, `USHR`, `SHL Dd` and the
`.8B` logic; and direct calls (from reading libxm, its maths runs for notes and ticks, not for each sample). The other maths functions cost nothing, since
step 2 has no list; only their tests could go. That saves perhaps a quarter of the work (*estimate*). **Advice: keep all of it.** The forms are
one line each, and Halloween Shooter and KłełeAtoms need maths or forms from it too.

## The decision: translate newlib's own functions
When the program's code branches to a function of `libm.a` that has no wrapper, `recomp.py` translates that function too, and what it
calls in `libm.a`, from the program's own ELF. No list of maths names is needed. All numbers are **measured** on a prototype outside
the repo, unless marked *estimate*.

| Way | Same bits everywhere | A Switch's bits | Cost, licence, work |
|---|---|---|---|
| **newlib's, translated** (chosen) | yes | yes | 141 to 1,411 PowerPC instructions a call; nothing committed; about 100 lines (*estimate*) |
| Own code, as 040's `sinf` | yes, if careful | not in the last bit | about 200 a call; 11 functions to write and prove, more for each game |
| newlib's or another library's source, copied | only if each fused multiply-add is where devkitA64 put it | only then | cheap calls; new third-party files; not tried, the source is not here |
| The host's libm | **no** | **no** | 9 to 162 a call |

- **Exactness:** 43 functions (the 11 asked for; `logf`, `pow`, `exp`, `tanh`, rounding, `asin`, `acos` and others), each with every
  special value (all pairs for two arguments) and 200,000 random inputs, half of any bits, half of a game's size; the hash takes the
  result and `errno`. devkitA64's `libm.a` in `qemu-aarch64`, translated on x86-64, and translated on big-endian PowerPC: no difference.
  In RPCS3, built with `ppu-gcc`: the same for 36 of them (without `asin`, `acos`, `log10f`, `sinhf`, `coshf`), with 40,000 inputs each, in 21 s.
- **The host's libm,** 5,000 inputs of a game's size, glibc on x86-64 against newlib: other bits for 677 `hypotf`, 910 `atan2`, 2,279
  `cbrtf`, 6 `atan2f`. glibc on PowerPC also differs from glibc on x86-64 (`hypot` 667, `exp` 7). Hashes would not hold.
- **Counts** in the others: Halloween Shooter `lroundf` 8, `atan2f` 3, `atan2` 1, `sqrtf` 1; KłełeAtoms `sqrt` 6; Biniax-2 none. The reach adds 169
  instruction words to Capture the Flag, 1,158 to Fjordrally, 557 to Halloween Shooter and 22 to KłełeAtoms.
- **Cost,** PowerPC instructions a call, 64 inputs of a game's size. *Plain* goes through the dispatcher; *direct* is step 3:

  | | `sqrtf` | `lroundf` | `fmodf` | `expf` | `atanf` | `hypotf` | `powf` | `tanhf` | `atan2f` | `atan2` | 040's `sinf` |
  |---|---|---|---|---|---|---|---|---|---|---|---|
  | plain | 795 | 588 | 993 | 808 | 1,102 | 1,648 | 1,147 | 1,855 | 2,059 | 2,184 | 199 |
  | direct | 288 | 278 | 493 | 529 | 630 | 741 | 863 | 1,131 | 1,266 | 1,411 | 196 |

  Capture the Flag's two others, direct: `exp2f` 351, `log2f` 470. Its music's cost (measured in the report) is not in the maths.

  *Estimate:* Fjordrally's sound calls `tanhf` twice and `expf` about 6 times a sample, at 44,100 a second: 240 million instructions a
  second, 7.5% of the PPU at one instruction a cycle, and more on a real one. The report's estimate for that
  sound as a whole is far higher, so its port must rebuild the sound anyway.

## Non-goals
- `sin`, `sinf` and `cosf` keep 040's code, so Starfall draws the same frames. Their last bit can differ from a Switch's, as today.
- `cos`, `tan`, `tanf`, `sincos`, `ldexp`, `scalbn`: they need 5 more vector forms (`FNEG` and `UZP1`, `.2S` and `.2D`, and `FCVTZS .2S`).
  No probed game calls them. `--stats` reports them as unsupported.
- A fast native `tanhf` or `expf`. If the port's measurement asks for one, the translated function is its reference.
- Maths for the glibc programs of `--map`: glibc is LGPL and its translated code would be committed. They stop as today.
- Function pointers to maths functions that the program never calls directly, and to the four new names: they stop with `no code at`, as today.
- libxm's `stdbit.h`, which devkitA64 lacks: a few lines in the port.
- The small C calls, but three:

  | Call | Who needs it | When, and why |
  |---|---|---|
  | `__assert_func` | Capture the Flag, KłełeAtoms (38) | **Here:** two games, a few lines: newlib's message on `stderr`, then the runtime's stop |
  | `strcspn` | Capture the Flag | **Here:** a few lines beside `strchr` |
  | `srand` | KłełeAtoms, Biniax-2 | **Here:** it sets the state of `rand`, which we have (its low 32 bits, zero-extended, read in newlib) |
  | `sscanf`, `fscanf` | Fjordrally, Biniax-2 | A ticket of its own or the port: one scanner for both, and Fjordrally's `sscanf` goes with a patch |
  | `vsnprintf` | KłełeAtoms | With its port: `va_list` is new, and one game uses it, once |
  | `time`, `localtime`, `strftime` | KłełeAtoms | With the port: the clock must come from a host hook, or tests are not deterministic |
  | `atexit`, `setvbuf`, `getenv`, `atof`, `access` | one game each | With that port: a few lines, or a patch drops them |

## Acceptance criteria (testable)
- [ ] `xlat_maths` prints one hash for each function, for at least the 11 asked for and `logf`, `log2f`, `exp2f`, `floorf`, `ceilf`,
      `roundf`, `truncf`, `cbrtf`, `pow`, `exp`, `log`, `hypot`, `fmod`, `tanh`, `atan`, `asinf`, `acosf`. They equal QEMU's running
      devkitA64's `libm.a`, in `switch-host` and in RPCS3. The ticket's checks run it once more with 100,000 inputs of each kind, on
      x86-64 and under `qemu-ppc64`.
- [ ] `simd4` equals QEMU in `host` and `big-endian`; `fpgen` seeds 1 to 3 cover each new form.
- [ ] `recomp.py --stats` reports `unsupported: 0` for `xlat_maths`.
- [ ] Every program that `switch-host` translates today gives byte for byte the same C as with `base_sha`. The prototype did, for nxhello,
      Breakout, sdlsave and Starfall. So speed and hashes cannot change. No expected file of the base changes.
- [ ] A direct call costs less than a plain one: `sqrtf` at most 350 and `tanhf` at most 1,300 PowerPC instructions, counted as above.
- [ ] `__assert_func` writes `assertion "<text>" failed: file "<file>", line <n>, function: <name>` and stops; without a function name the last
      part is missing. `stdout` comes first, and the exit code is 3. `strcspn` equals QEMU's on empty strings, no match, and a match at the first and the last character.
- [ ] `srand(n)` then `rand()` gives newlib's numbers, for 0, 1, 0x80000000 and 0xffffffff.

## Files in scope
- `translator/recomp.py` - the reach into `libm.a`, direct calls, the four new names, the forms
- `translator/runtime/libc.c`, `guest.h` - `rt_c_errno`, `rt_c_assert_func`, `rt_c_strcspn`, `rt_c_srand`; `runtime.c` only if a form needs a helper
- `translator/runtime/files.c` - `fopen` sets `errno` when it finds no file
- `tests/host/nx_libc_test.c` and its expected file
- `tests/translator/src/simd4.S`, `fpgen.py`, `regenerate.sh`, and what it writes for `simd4` (`generated`, `expected`, `xlat_simd4`)
- `tests/switch/maths/` - the program, its Makefile, and a small start file for QEMU; written for this project
- `tests/switch-host/xlat_maths`, `tests/switch-ps3-emulator/maths_frames`, with the same expected file
- `docs/translator.md`; `docs/third-party.md` (newlib's row: its `libm`, translated into local builds and packages, with its notices)
- `.pipeline/051-maths-calls/`

## Steps
1. **Forms,** in this order. Each clears the bits above its result. CtF is Capture the Flag, Fj Fjordrally, Kł KłełeAtoms; the numbers are words.

   | Form | Word & mask = value | CtF | Fj | Kł |
   |---|---|---|---|---|
   | **1a** `UMOV Wd, .H[i]` (and `.B`, `.S`) | `ffe3fc00` = `0e023c00` (`ffe1fc00` = `0e013c00`, `ffe7fc00` = `0e043c00`) | 2 | | |
   | `UMAXP .4S` | `ffe0fc00` = `6ea0a400` | 1 | | |
   | `CNT .8B` | `fffffc00` = `0e205800` | 1 | | |
   | `ADDV Bd, .8B` | `fffffc00` = `0e31b800` | 1 | | |
   | `UQSUB Hd` | `ffe0fc00` = `7e602c00` | 1 | | |
   | `MVNI .4S` (and `.2S`), each shift | the existing immediate decoder | 1 | | |
   | `MOVI .2D`, any mask | the same | 1 | 4 | 5 |
   | `SHL .2S` | `ffe0fc00` = `0f205400` | 1 | 3 | 1 |
   | `NEG .2S` | `fffffc00` = `2ea0b800` | 1 | | 3 |
   | **1b** `FABD Sd` (and `Dd`: bit 22) | `ffa0fc00` = `7ea0d400` | | 9 | |
   | `ADD .2S` (and `SUB .2S`) | `ffe0fc00` = `0ea08400` (`2ea08400`) | | 4 | 2 |
   | `ORR .8B` (and `AND BIC ORN EOR BSL BIT BIF`) | `9f20fc00` = `0e201c00`, Q = 0 | | 1 | 1 |
   | `SUB Dd` (and `ADD Dd`) | `ffe0fc00` = `7ee08400` (`5ee08400`) | | 1 | |
   | `FCMLT Sd, #0.0` | `fffffc00` = `5ea0e800` | | 1 | |
   | `USHR .2S`, `USHR Dd`, `SHL Dd` | `ffe0fc00` = `2f200400`; `ffc0fc00` = `7f400400`, `5f405400` | | | |

   Together the two games need 14 forms: 7 only Capture the Flag, 5 only Fjordrally, 2 both (`MOVI .2D`, `SHL .2S`). The rest are neighbours.
   The report calls KłełeAtoms' three words `SUB .2S`: they are `NEG .2S`. `USHR .2S` is in because GCC made it from `(float)(x >> 16)`
   in our own measuring program. `asin` and `acos` need the `.8B` and `MVNI` neighbours. The prototype equals QEMU on 60 inputs for each
   form, on both byte orders.
2. **Reach.** From the program's branches, take each target in an executable section of `libm.a(` that has no wrapper, add that section,
   and go on from its branches. If any was added, keep the read-only data of all `libm.a` members (at most 12 kB). `__errno` becomes a
   wrapper. The four new names get no stub in the dispatch table: newlib links them into programs that never call them, and their C would change.
3. **Direct calls.** A `BL` to a reached libm function calls its chunk at once, instead of going back to the dispatcher. If PC is
   then not the return address, the caller returns to the dispatcher, which goes on from there. Only for these targets.
4. **`__assert_func`, `strcspn`, `srand`**, for libnx programs.
5. **Tests**, then docs. `generate.sh` builds the maths program twice from one object: with libnx for the translator, and with the start
   file for QEMU, whose output must equal the committed expected file. Only text with hashes is committed, never an ELF or generated C.

## Edge cases
- Special values: both zeros, subnormals, infinities, quiet and signalling NaNs with payloads, halves, each side of overflow.
- `USHR` by the full width (`.2S #32`, `Dd #64`) is valid and gives 0; in C it is an undefined shift. The prototype first missed it.
- `CNT` and `ADDV .8B` ignore the upper half; `UQSUB` compares unsigned and stops at 0; `UMAXP` with one register as both sources.
- `FABD` of NaNs: the subtraction's NaN rules, then the sign is cleared. `FCMLT` of -0 and of a NaN is false.
- Tail calls: `sqrtf` ends in a `B` to another member. Step 3's check of PC covers it.
- A libm function that calls one with a wrapper gets the wrapper. None of the functions above does.
- The host's x86-64 has no fused instruction, so the runtime's integer version runs there: slower, same bits.
- Generated C from newlib stays out of the repo, as today: it holds build paths.

## Faults to plant
Fused multiply-add done in two steps (the prototype's test caught it in `hypotf`, `atan2f`, `atanf`); libm's tables left out (caught
in 7 of 11); the PC check of step 3 removed; `__errno` returning 0; `USHR #32` as a shift by 0; `FABD` without clearing the sign; upper half not
cleared in a `.2S` and in a `.8B` form; `UMAXP` written lane by lane; `BIT` and `BIF` swapped; `UQSUB` that wraps; `UMOV` with the index halved; `UMAXP` signed; the wrapper's priority removed (Starfall's C must change); `srand` sign-extending.

## Risks
- **Cost in sound code**, above. A real PS3 was never measured. The port ticket must measure it with the game's own sound.
- **A real PS3's bits** were not checked: only QEMU's PowerPC and RPCS3 were.
- Other compiler flags or a new game can bring forms that no probed game has. `--stats` shows them before the port starts.

## Lanes and checks
- host: `bash tools/host-lane.sh`, 0 failed; new: `xlat_simd4`, `nx_libc_test`.
- big-endian: `bash tools/big-endian-lane.sh`, 0 failed; new: `xlat_simd4`.
- switch-host: `HOST_TESTS_DIR=tests/switch-host bash tools/host-lane.sh`, 0 failed; new: `xlat_maths`, about 1 s to run (2,000 inputs a kind).
- switch-ps3-emulator: `PS3_TESTS_DIR=tests/switch-ps3-emulator bash tools/ps3-emulator-lane.sh`, 0 failed; new: `maths_frames`.
- ps3-emulator, added by the coordinator before the complete run: `heap_budget`, `xlat_cthreads` and `xlat_cthreads_lse`, which compile
  `translator/runtime`; 0 failed.
- `checks.sh`, `ticket_after`: the 100,000-input run on both byte orders, the comparison of generated C with `base_sha`, the cost count, `fpgen`.

## Checks for the owner
none
