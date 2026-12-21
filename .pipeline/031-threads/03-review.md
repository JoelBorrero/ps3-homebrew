---
verdict: CHANGES_REQUESTED
round: 1
---
# Code review

Reviewed: `git diff 9d4b9c7 -- . ':(exclude).pipeline' ':(exclude)tests/translator/generated'` (recomp.py, guest.h,
libc.c, runtime.c, regenerate.sh, docs), the untracked `thread.h`, `thread.c`, `pthread.c`, `libsrc/cthreads.c`, lane
`main.c`/`.expected` files and expected outputs, and samples of `tests/translator/generated/cthreads*.c`.

## Lanes run again
The owner's Mac is slow (D19), so the coordinator asked for no full lanes, no checks.sh rerun and no RPCS3. The
implementer's checks.sh result (`ALL CHECKS PASSED`: host 37, big-endian 27, switch-host 3, 5 repeats, ppu-gcc
Breakout build, regenerate equality) is taken from `02-impl-report.md`, not re-verified. Targeted runs, all in the lanes
container, built in `/var/tmp`:
- host: `gcc -std=c11 -O2 -Wall -Wextra -Werror tests/host/xlat_cthreads{,_lse}/main.c -lm`, each run 3 times: 6/6
  exit 0 and byte-identical to `tests/host/xlat_cthreads{,_lse}.expected`.
- ThreadSanitizer build of `xlat_cthreads`: compiles, but TSan cannot run in this container (`FATAL: ThreadSanitizer:
  unexpected memory mapping 0x800000000000-...`, amd64 emulation on Apple silicon). No race data from it.
- Decode sweep: 1,300 words over the exclusive/ordered class (every size, o2/L/o1/o0, assorted Rs/Rt2/Rn/Rt), the LSE
  class (every size, A/R, o3, opc, op4), every `DMB`/`DSB`/`ISB` CRm and the `MRS`/`MSR` neighbours of `TPIDR_EL0`, using
  `recomp.decode` against `aarch64-linux-gnu-objdump`. Every exclusive, `LDAR`/`STLR`, `CAS*`, `LDADD/LDCLR/LDEOR/
  LDSET/SWP*`, `DMB`, `MRS/MSR tpidr_el0` it accepts matches objdump. The only text differences are `st<op>` aliases
  (`ldclr wzr, ...` vs `stclr`), which are cosmetic. It refuses `LDXP/STXP/CASP/LDLAR/STLLR`, MAX/MIN, `LDAPR`, the
  RCW forms, `DSB`/`ISB`, `DMB #0`, `TPIDRRO_EL0`, Rt2/Rs ≠ 31 and the CONSTRAINED UNPREDICTABLE `STXR` Rs = Rt/Rn
  cases, all correctly. Nothing outside the atomics is captured.
- Store-buffering litmus (`x = 1; r0 = y` ∥ `y = 1; r1 = x`, all `__ATOMIC_SEQ_CST`, 200,000 rounds): built as a
  threaded C library program, translated with `recomp.py --map`, and run on the host 3 times: 0 forbidden outcomes.
  The same harness compiled natively on x86-64 with release stores and acquire loads (the translation's mapping) gave
  4 of 200,000 once. The emulated container rarely shows the reordering, so the translated 0 proves nothing either way.
  The finding below rests on the memory models, not on this run.

## Plan conformance
- Acceptance criteria:
  - Survey list in the docs, all supported: met. `--stats` is clean and the sweep agrees.
  - New tests pass with QEMU expected outputs: met. I re-ran the host binaries; the big-endian result is from the
    report.
  - Existing outputs unchanged and generated C equal to regenerate: met. `git status` shows only additions under
    `tests/`; regenerate equality is from the report.
  - Lanes: from the report.
  - Docs cover threads, atomics, TLS and limits: met. One row is wrong (the memory-order table; see the major).
  - Privacy and libnx: nothing found.
- Deviations: all four are reasonable and documented.
  - `#error` plus a `RT_THREADS` define in the includer. The generated C is included after `runtime.c`, so it cannot
    define the macro first.
  - "Threaded" means any thread wrapper.
  - Whole instruction families.
  - TLS freed before join (C makes access after thread end undefined).
  - The two extra choices (error-checking mutex stops; `pthread_exit` from main stops) are documented limits.
- Out of scope: nothing. `docs/plan.md` changes in the diff come from the already-committed pipeline commits.
- Owner's checks: none in the plan.

Concurrency audit of the runtime under `RT_THREADS`. Unless a finding below says otherwise, each item is correct.
- **Heap:** `c_alloc`, `c_block` and `c_release` each run under `c_heap_lock`. No other reader of `c_heap_*` or
  `c_free_head`.
- **printf/fprintf:** format under `c_io_lock`. `c_fbuf` is per call. snprintf/sprintf have per-call state.
- **Immutable after start:** the dispatch loop (`c_prog`), `c_tls` and `rt_mem*`.
- **Nested runs:** qsort's `c_sort` and `c_nested` live on the host stack per CPU.
- **Not present:** no `rand`/`strtok` state exists.
- **errno:** every setter goes through `C_ERRNO_ADDR`. The only other use of `c_errno_addr` is the main thread's
  record.
- **Object map, keys, thread list:** under `c_thr_lock`. `c_obj_new` reads `__kind` under it, and the mutex owner is
  read atomically.
- **Thread start and end:**
  - `pthread_create` writes the id before the thread starts.
  - The stack and TLS go back to the heap at thread end, and the record is freed at join.
  - Double join gives `ESRCH`.
  - `pthread_exit` `longjmp`s to `setjmp` points whose locals are not modified, including from a destructor's
    nested run.
  - `exit`/`main` returning while threads run ends the process, as on Linux.
- **TLS variant 1:**
  - TP aligned to max(16, p_align).
  - The block at TP + align_up(16, p_align), which matches the linker's local-exec offsets.
  - The allocation size covers the alignment slack.
  - `.tdata` is copied and `.tbss` zeroed per block only.
- **Atomic helpers:**
  - Sub-word results are zero-extended, matching `LDXRB/H`, `CASB/H`, `LD<op>B/H` and `SWPB/H`.
  - CAS on raw bytes is byte-order safe.
  - AND/OR/XOR on raw bytes are byte-order independent, so only `LDADD` needs the big-endian CAS loop (correct as
    written).
  - `STXR` status is 0 on success and 1 on failure, and the monitor is cleared by any `STXR`.
  - Alignment is checked before every atomic.
- **Loop barrier:** only when `THREADS[0]`, at every in-chunk backward target (labels included). Non-threaded output
  is unchanged.
- **Tests:**
  - Errno isolation is caught deterministically: main's errno must still be 0 after the workers set theirs.
  - The recursive mutex is checked through `rec_count` = 28, and the condition-variable queue through its total
    and order.
  - Every printed value is schedule-independent.
  - The loop barrier is unproven by the test, as the report says.

## Findings

### [major] LDAR/STLR and the `AL`/`A`+`L` atomics are mapped to C acquire/release, which loses AArch64's RCsc ordering: guest `seq_cst` code breaks (store→load reordering)
- Where: `translator/recomp.py:758` (`g_ldar… __ATOMIC_ACQUIRE`), `:761` (`g_stlr… __ATOMIC_RELEASE`), `:700` (`MO`, with
  `(1, 1)` → `__ATOMIC_ACQ_REL`, used for `CASAL`/`LDADDAL`/`SWPAL`… at `:728`/`:784`), the `LDAXR`/`STLXR` orders at
  `:773`/`:780`. Also `docs/translator.md:1039-1042`, the table rows that document the mapping.
- Failing scenario: AArch64 acquire and release are RCsc. A store-release (`STLR`, or the release half of `STLXR`/
  `*AL`) followed by a load-acquire (`LDAR`/`LDAXR`/`*A*`) in program order cannot be reordered (Arm ARM B2.3,
  "Barrier-ordered-before": that is what `LDAPR` exists to relax). GCC relies on this: `__atomic_store_n(…, SEQ_CST)`
  is a bare `STLR`, `__atomic_load_n(…, SEQ_CST)` a bare `LDAR`, and a `seq_cst` RMW a bare `LDAXR…STLXR` loop or a
  bare `*AL` op, with no `DMB` (see the generated `cthreads.c`, `ldaxrh/stlxrh` for the `SEQ_CST` `c16` add). C's
  acquire and release are RCpc, so the translation allows what the guest forbids:
  - **x86-64 (host lane):** `__atomic_store_n(RELEASE)` and `__atomic_load_n(ACQUIRE)` are plain `mov`s. TSO's store
    buffer lets the load pass the store, so the store-buffering litmus (`x=1; r0=y` ∥ `y=1; r1=x`, all `seq_cst` in
    the guest) can end with r0 = r1 = 0. That outcome is impossible under `qemu-aarch64` or on hardware. The
    native-x86 harness above showed it with exactly this release/acquire mapping. Dekker/Peterson locks, hazard
    pointers, seqlock writers, "set my flag, then check the other's" handshakes, and C11/C++ `std::atomic` defaults
    are all affected.
  - **PowerPC (big-endian lane, and the PS3 target):** it is worse. Release = `lwsync; st`, acquire = `ld; …;
    isync`, and an acq_rel CAS = `lwsync; larx/stcx.; isync`. `lwsync` never orders store→load, so even the `seq_cst`
    RMWs lose their total order against a later acquire load. That is the PPU this pipeline is heading for.

  Neither lane can catch it (both are x86-64 TSO, as the report says), and no test exercises store→load ordering. So
  the bug would ship silently and only show on the PS3 or in a program that relies on `seq_cst`.
- Suggested fix: in threaded programs, map `LDAR`/`LDAXR` and `STLR`/`STLXR` to `__ATOMIC_SEQ_CST`, and the LSE
  `L` / `AL` variants (any release) to `__ATOMIC_SEQ_CST`. Keep `A`-only as acquire and no-bit as relaxed. A CAS's
  failure order can stay acquire or relaxed. On x86 this costs an `xchg` per `STLR`; on PPC it gives `hwsync`, which
  is what RCsc needs. Fix the docs table to match and explain why (RCsc vs RCpc). Optionally add a store-buffering
  check to `cthreads.c` that counts r0 = r1 = 0 over N rounds and prints whether it was ever seen. It cannot fail on
  QEMU, so it is only meaningful on hardware; at least note it for the PS3 backend ticket's check.

### [minor] `puts`/`putchar`/`fputs`/`fputc`/`fwrite` write outside `c_io_lock`, so the output hook is called concurrently and lines split
- Where: `translator/runtime/libc.c:772-810` (`rt_c_puts`, `c_write`, `c_putc` and their callers). Only
  `c_printf_to` (`:1168`) takes the lock.
- Failing scenario:
  - Two threads call `puts("abc")` and `puts("def")`. `puts` writes the string and then the `'\n'` in two separate
    host calls, so stdout can read `abcdef\n\n` (glibc's `puts` is atomic per call).
  - With `rt_out_hook` set, the hook (025: PS3 console or framebuffer, test capture) is entered from two host
    threads at once with no lock, which races on whatever state the hook keeps. printf output goes through the same
    hook under the lock, so the two paths can also interleave inside the hook.
  - The docs claim per-call output integrity only for printf/fprintf, so this is consistent with the docs but a
    trap for the PS3 backend.
- Suggested fix: take `c_io_lock` around the bodies of `rt_c_puts`, `rt_c_putchar`, `rt_c_fputs`, `rt_c_fputc`,
  `rt_c_fwrite` and `rt_c_fflush`, or inside `c_write`/`c_putc` plus around `puts`'s two calls.

### [minor] Thread wrappers and `MRS TPIDR_EL0` are now accepted in libnx (`--nx-map`) programs, with glibc layouts
- Where: `translator/recomp.py:1376` (`LIB_LIST` now includes `LIB_THREADS`) and `:1497` (`lib_set = LIB_SET |
  NX_SET` for nx), and `:606` (`MRS tpidr_el0` decoded for every program).
- Failing scenario:
  - A Switch homebrew that calls newlib/libnx `pthread_mutex_lock` or `sem_wait` used to stop as an unknown library
    function. Now it translates, and the `#error` asks for `RT_THREADS`. Once the user defines it, the wrappers treat
    a newlib `pthread_mutex_t` as glibc's: they read `__kind` at offset 16 and check 48 bytes, which may run past a
    smaller object or pick up the wrong type.
  - A libnx `MRS TPIDR_EL0` used to be an unsupported instruction. Now it silently reads 0, because nx programs get no
    TLS (`tls=None if nx`).
  - The plan puts libnx threads out of scope.
- Suggested fix: exclude `LIB_THREADS_SET` from the nx `lib_set`. Either refuse `MRS/MSR TPIDR_EL0` in nx programs,
  or document that it reads 0 there.

### [minor] `pthread_exit` (or a fatal unwind) inside a `pthread_once` routine leaves the control at 1: every later caller waits forever
- Where: `translator/runtime/pthread.c:376-381` (`rt_c_pthread_once`), with `rt_c_pthread_exit` at `:341`.
- Failing scenario: the init routine calls `pthread_exit`. `longjmp` skips the store of 2 and the broadcast, so
  every other thread blocks in `rt_th_wait(&c_once_cond, …)` and their joins hang. glibc resets the control to 0 via
  its cleanup handler in that case, so another thread runs the routine. Rare, but a hang is worse than a stop.
- Suggested fix: keep a per-thread "in once" control address. In `rt_c_pthread_exit`, reset it to 0 and broadcast
  under `c_thr_lock` before `longjmp`. Or simply stop the program ("pthread_exit inside pthread_once is not
  supported").

### [nit] `pthread_exit` from a `qsort` comparator leaks qsort's temporary heap block
- Where: `translator/runtime/libc.c:676-` (`c_compare` / `rt_c_qsort`) with `pthread_exit`'s `longjmp`.
- Failing scenario: the block is never released; with repeated use the 32 MiB heap shrinks. Document it, or ignore
  it as an edge case.

### [nit] The doc says the errno word is "the 8 bytes at SP"; it is a 4-byte `int` written with `g_st64`
- Where: `translator/runtime/pthread.c:299` (`g_st64(t->errno_addr, 0, at)`), `docs/translator.md` "Guest threads".
- Harmless: the 16 bytes from SP to the stack top are reserved. Wording only.

## Verdict
`CHANGES_REQUESTED`, for the single major: the memory-order mapping of `LDAR`/`STLR`/`LDAXR`/`STLXR` and the
release LSE variants must be `seq_cst` to keep AArch64's RCsc semantics. Everything else in the threading runtime held
up under review. The minors are cheap and worth doing in the same round, especially the output lock (the PS3 console
hook) and the nx exclusion.

## Round 2
verdict: APPROVE

This round reviews only the round-2 fixes (`04-triage.md`, the "Round 2" section of `02-impl-report.md`), uncommitted
in the working tree. Light review (D19): no checks.sh, no full lanes, no RPCS3. The implementer's checks.sh result
(`ALL CHECKS PASSED`) is taken from the report.

### Commands run
- **Host tests:** `gcc -std=c11 -O2 -Wall -Wextra -Werror tests/host/xlat_cthreads{,_lse}/main.c -lm` in the lanes
  container, each run twice. 4/4 exited 0 and were byte-identical to the regenerated `.expected` files.
- **Memory orders in the generated C:** I tallied the atomic helper calls in `tests/translator/generated/cthreads_lse.c`
  and checked `cthreads.c` for weaker orders:
  - `ldar`/`stlr` are `SEQ_CST`. `casal`/`casalb` are `SEQ_CST` on success and acquire on failure.
  - `ldaddal`/`ldaddalh`, `ldeoral`, `ldsetl` and `swpal` are `SEQ_CST`.
  - `ldclra` (A only) stays `ACQUIRE`, and the plain `ldadd` stays `RELAXED`.
  - No `__ATOMIC_ACQ_REL` or `__ATOMIC_RELEASE` is left in either generated file.
- **Unchanged files:** `git status` shows no change to any tracked file under `tests/` (switch-host, host, big-endian,
  `translator/generated`, `translator/expected`). Only the untracked `cthreads*` files are new.

### Checks
- **The seq_cst mapping is exactly what triage asked for.**
  - The table: `MO` is `(0,0)` relaxed, `(1,0)` acquire, `(0,1)` and `(1,1)` seq_cst (`recomp.py:706`). `LDAR`/`STLR`
    are seq_cst (`:766`/`:769`), and `LDAXR`/`STLXR` are seq_cst when o0 is set, relaxed otherwise (`:779`/`:786`).
  - The failure orders stay acquire or relaxed. Both are allowed with a seq_cst success.
  - "Everywhere" for the exclusives and LSE forms cannot change a non-threaded program: before 031 those forms were
    unsupported, so no existing generated file contains them. In non-threaded programs `LDAR`/`STLR` keep 021's plain
    path. The unchanged tracked generated files confirm it.
- **The store-buffering test is scheduling-independent.** It prints only the constant `store buffering: 2000 rounds`;
  the forbidden-outcome count is behind `-DCTHREADS_SB_REPORT`.
  - Rounds are fenced by `sb_start`/`sb_done`, so the test always terminates, and round i stores i + 1, so the
    old-value test is well defined.
  - It cannot fail on the lanes. It documents the intent and is there for a hardware run.
  - Because qemu-aarch64 8.2 itself showed one forbidden outcome, printing only the round count is the right call.
  - The PS3 backend ticket should run the `-DCTHREADS_SB_REPORT` build on the PPU (already noted in the source and
    the docs).
- **Output lock.** `puts` (string and newline together), `putchar`, `fputs`, `fputc`, `fwrite` and `fflush` take
  `c_io_lock`.
  - Each `c_ptr`/`c_strlen` check runs before the lock, so a bad address cannot exit while the lock is held. Even if
    it did, the exit path does not take the lock.
  - It is the same lock as printf, so the output hook is entered from one thread at a time.
- **libnx programs.**
  - `lib_set = (LIB_SET - LIB_THREADS_SET) | NX_SET` for `--nx-map` (`recomp.py:1506`).
  - `MRS`/`MSR TPIDR_EL0` return None when `NX_MODE[0]` is set (`:606`). It is set in `lib_program` on every path that
    builds a `LibProgram`, so it covers `--stats`, `--lib-calls` and generation alike.
  - No 024–030 output changed.
- **`pthread_once` reset is race-free.** The control goes back to 0 and the waiters are woken under `c_thr_lock`. A
  waiter loops while the control is 1 and then claims a 0 itself, as glibc does.
  - The saved and restored `exit_to` nests correctly. A routine that calls `pthread_once` on another control saves
    and restores its own copy.
  - Locals used after `setjmp` are not modified between the `setjmp` and the `longjmp`, so they need no `volatile`.
  - Copying a `jmp_buf` with `memcpy` and using it on the same thread is fine on glibc and on newlib/PSL1GHT. The
    main thread cannot reach that path (`pthread_exit` from main stops).
- **Errno doc nit:** fixed. The `qsort` leak nit went to the backlog, as triaged.

### Findings
None at blocker or major. No new minors.

### Verdict
`APPROVE`: the round-1 major and all three minors are fixed as triaged.
