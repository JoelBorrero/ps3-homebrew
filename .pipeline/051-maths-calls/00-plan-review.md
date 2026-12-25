---
verdict: PLAN_CHANGES
round: 1
---
# 051: plan review

The main decision is right, and I could not break it: translating newlib's own functions gives a Switch's bits, and no program of today changes. Two gaps in the tests must be
closed before the code: three of the new calls have no test, and no test uses a register as both source and result. 0 blockers, 2 majors, 8 minors, 4 nits.

"Measured" means on a copy of the planner's prototype, against devkitA64's code or my own words in QEMU, on x86-64 and on big-endian PowerPC, unless it says RPCS3. I made one RPCS3 run.

## Checked and found right
- **The same C.** Measured for all 14 programs of `switch-host`, not four: byte for byte the same. The 23 programs of `regenerate.sh` also give the committed files.
  The planner's `u.txt` shows 8 programs that differ. It comes from an older state of the prototype.
- **Masks.** I decoded every vector and scalar SIMD word with Rd 0 and Rn 1 (all other bits free) and compared the new ones with objdump: each has the right name and lanes. No neighbour and no unallocated word matches.
- **Forms.** 456 random words of all forms, with random registers, 96 inputs each (NaNs, subnormals, full-width and zero shifts): equal to QEMU on both byte orders. I had to list `MVNI .2S`, which the prototype lacks.
- **Maths.** My own inputs: subnormals, 1 step beside halves, near 1, near powers of two, 80 to 152 and 700 to 1,100 for over- and underflow, pairs a few steps apart. 31 functions, 200,000 inputs each for the `float` ones and 60,000 for the
  `double` ones: equal on both byte orders. In RPCS3, built with `ppu-gcc`, 12,000 each: equal. So subnormals and fused steps are right there too.
- **Other ways to link.** `-O0`, `-Os` with `--gc-sections`, `-fdata-sections`, sorted sections, no debug data, a program with its own `__ieee754_sqrtf`: the same results. Without symbols translation stops, as today.
- **What libm holds.** Its only words that touch FPCR or FPSR are in `fenv.o`. The 130 members I linked need nothing from outside but `__errno`. I found no build path in its data.
- **The two games.** Unknown words (10 and 23) and maths calls are as the plan says. After the prototype none is left. No probed game takes the address of a maths function.
- **`srand`, `__assert_func`, `strcspn`** in newlib's code: as the plan says. The arguments of `__assert_func` are file, line, function, text, in this order.

## Step 3, direct calls: it can stay
It is safe by its design: before the call all guest state is written to `cpu`, and after it all is read again. So the host's call stack holds nothing that a tail call, a chunk border, a nested loop (`qsort`, a callback) or
a bad address could spoil. All my maths runs used it. Without the check of PC, 16 of 43 functions fail, so the test guards it.
The gain is small today: nothing that Capture the Flag needs, and for Fjordrally's sound about 3,100 instructions a sample, or 4% of the PPU (from the plan's table), in a sound that must be rebuilt anyway. It is about 5 lines.
If the ticket must shrink, drop this step first.

## Majors

### M1. `__assert_func`, `strcspn` and `srand` have no test
"Files in scope" and step 5. Two criteria speak of them, but no file in the scope tests them. `xlat_maths` cannot hold the assertion: `tools/host-lane.sh` fails every program that does not exit with 0, and the stop exits with 3.
Failing scenario: file and text are swapped in the message, or `srand` extends the sign. Every lane passes. A new test file made later is outside `SCOPE`, so `checks.sh` fails.
**Change:** add `tests/host/nx_libc_test.c` with its expected file. It calls the wrappers directly and runs the stop in a child process, as `heap_test.c` and `libm_test.c` do. Cover: with and without a function name, a bad address, the four seeds, and
`strcspn` with either string empty. Let `xlat_maths` also call `strcspn` and `srand` with `rand`, so that the names are resolved in a real program. Its start file for QEMU then needs `__getreent`.

### M2. No test has the same register as source and result
Step 5 and "Faults to plant". The prototype's `simd4.S` and `fpgen.py` use only v0 as result and v1, v2 as sources. The games do it all the time: 3 of Capture the Flag's 10 words (`6ebea7de` is `UMAXP` with v30 three times) and 14 of Fjordrally's 23.
Failing scenario: `UMAXP` is written lane by lane into the result, as a helper with pointers easily does. The first half overwrites a source before the second half reads it. `simd4`, `fpgen` and the hashes pass, and libxm is wrong without a stop.
**Change:** in `simd4`, each form also with result = first source, and = second source where there is one; `UMAXP` with all three the same. Do the same for the new forms in `fpgen`. Plant that fault.

## Minors
- **m1. A maths function reached only through a pointer stops while the game runs.** The plan says so, but `--stats` says `unsupported: 0`. Measured: a table with `sqrtf`, built with `-fno-math-errno` or `-ffast-math`, where GCC makes the direct calls an instruction.
  It ends with `no code at 0x1000b8a0`. Change: when the code or its data takes the address of a libm function that is not translated, say its name at translation time, or put this line in the port's checklist.
- **m2. The order of the assertion's message.** `rt_fatal` flushes `stdout` after the message on `stderr`, so in a log the message comes before the text printed earlier. Change: flush `stdout` first, and name the exit code (3) in the criterion.
- **m3. A wrong address from `__errno` is not seen.** I let it return the address plus 4: 0 of 43 lines changed, since the program reads what it wrote. The planted 0 only shows as a bad address. Failing scenario: `fopen` fails and the program reads `errno` as 0.
  Change: one line in the new test: a failed `fopen`, then `errno` through the wrapper is 2.
- **m4. The notices are not on this machine.** Neither devkitPro's volume nor the image has newlib's `COPYING.NEWLIB`, and the agents have no network. So "with its notices" cannot be done as written. Nothing generated is committed, so this ticket is fine.
  Change: the row says that translated libm code is in the package, names the file, and says that its text must go with a package before one is shared. Put that in the backlog.
- **m5. The build is slow, not the run.** Measured: `ppu-gcc -O2` needs 116 s for the prototype's program on a busy Mac, and GCC on x86-64 21 s. The run is under 1 s. All loops are inlined into one `main`. Change: one function for each maths function, not inlined, and
  give the build time in the report.
- **m6. The comparison of generated C.** `ticket_after` must translate the same ELF twice: two builds of a program differ in their build id. It must name all 14 programs, and also run `regenerate.sh` in a copy, since the new forms change `--map` programs too. All of `switch-host` took me a bit more than 2 minutes.
- **m7. The `.8B` logic has a trap.** The vector list alone is not enough: today's code for `AND`, `EOR`, `ORN`, `BIT` and `BSL` writes both halves, and `ORR`, `BIC` and `BIF` go to a helper that does not exist. "Upper half not cleared" is planted only for a `.2S` form. Change: plant it for `.8B` as well.
- **m8. `--count`.** Its documentation says `rt_count_dispatches` counts what `rt_run` calls. With step 3 it also counts direct calls, so an estimate from it is too high for maths. Change: a sentence in `docs/translator.md`, "Counting (027)".

## Nits
- libc.a has its own copies of `frexp`, `ldexp`, `modf`, `scalbn` and others. With `-lc` before `-lm` they come from there, and translation stops with `frexpf ... is not replaced`. It is loud, and no probed game does it. One line in the docs is enough.
- A program built with `-flto` translates and prints empty lines. The base does the same with `printf`, so it is not this ticket's. It is silent, so it deserves a line in the backlog.
- The existing decoder writes `movi` in the comment of an `MVNI`.
- `rand`'s state is inside `rt_c_rand` and must move out for `srand`. The generated C does not change by that.

## Size of the plan
167 lines are long for what is mostly a table of forms and one idea. The part about Capture the Flag only, and half of the list of small calls, could go to the backlog. I would build all of it: the forms are cheap, and all are proven.

## Still open
- A real PS3's bits, above all with subnormals. `docs/translator.md` only assumes them. `maths_frames` as a package would answer it in one start; that is the owner's choice.
- Speed in a game: I checked the plan's instruction counts only for sense, not by counting again.
- The assertion's message on a PS3 goes to the TTY. On a console nobody sees it, as with every stop today.
