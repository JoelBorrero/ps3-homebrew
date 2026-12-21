---
verdict: PLAN_CHANGES
round: 1
---
# 033 plan review (adversary, plan mode)

Read: `AGENTS.md`, `.pipeline/README.md`, `01-plan.md`, `checks.sh`, `translator/runtime/{thread.h,thread.c,pthread.c,
libc.c,runtime.c,guest.h}`, `tests/translator/{regenerate.sh,libsrc/cthreads.c,generated/cthreads.c}`,
`tools/{ps3-emulator-lane.sh,rpcs3-run.sh,big-endian-lane.sh}`, `docs/rpcs3.md`, `apps/nxhello/{Makefile,source/*.c}`,
`apps/kart/Makefile`. I also read these PSL1GHT files in the lanes container, without changing anything:
`sys/{thread,mutex,cond}.h`, `lv2/thread.h`, `ppu-types.h`, `ppu-lv2.h`, `ppu_rules`, and the symbols of `liblv2.a`,
`librt.a` and newlib's `libc.a`. I built nothing and did not run RPCS3 or any lane.

## Findings

### B1 (blocker): a mutex with a bound condition variable cannot be destroyed, and `sem_destroy` always does that. Locations: plan "condition variables" (01-plan.md:35), pthread.c:160-161, cthreads.c:334-335
LV2 keeps count of the condition variables bound to each mutex. `sys_mutex_destroy` returns `CELL_EPERM` while that
count is above 0, both on real LV2 and in RPCS3 (`lv2_mutex::cond_count`). For a semaphore, `c_obj_free` destroys
`s->m` **before** `s->c` (pthread.c:160-161). With the plan's lazy binding, `s->c` is bound to `s->m` from the first
`sem_wait` that blocks.

Failing scenario: cthreads runs its semaphore section, and both `ping` and `pong` block at least once over 2000
rounds. It prints `semaphore: ...`, then `sem_destroy(&ping)` → `rt_th_mutex_destroy` → `sysMutexDestroy` returns
EPERM → `rt_th_fail` → exit 3. Every line after that is missing, so `xlat_cthreads` and `xlat_cthreads_lse` fail
on every run. The same thing happens when a guest calls `pthread_mutex_destroy` before `pthread_cond_destroy`, which
is legal POSIX when nobody waits, or `pthread_mutex_init` over a mutex it used before.

The plan puts `pthread.c` out of scope, so `thread_ps3.c` has to handle this itself. Suggested change (pick one and
write it into the plan):
- (a) `rt_th_mutex` keeps an atomic count of the condition variables bound to it. `rt_th_mutex_destroy` with
  count > 0 leaks the LV2 mutex (it skips `sysMutexDestroy`) and documents the leak. A later
  `rt_th_cond_destroy` or rebind still destroys the LV2 condition variable as normal.
- (b) Each mutex keeps a list of the condition variables bound to it. Destroying the mutex first unbinds them
  (`sysCondDestroy`, state back to unbound) and fails only if one of them has waiters.

Either way, a condition variable must record the **LV2 mutex id** it is bound to, not the `rt_th_mutex *`. A guest
mutex re-created at the same address (calloc can reuse the block) would otherwise look like "the same mutex". The
wait would then call `sysCondWait` on a condition variable bound to the old id while holding the new one, which
gives EPERM → exit 3.

Add a check to the plan: a destroy order of mutex first, then condition variable, must not stop the program.
cthreads' semaphore section covers it once B1 is fixed.

### M1 (major): `-std=c11` without `-fasm` cannot compile PSL1GHT's syscall headers. Location: 01-plan.md:50-52 (test flags)
`ppu-lv2.h`, which `sys/mutex.h`, `sys/cond.h` and `sys/thread.h` include, declares
`register u64 p1 asm("3")`. In ISO modes `asm` is not a keyword. The repo already knows this: apps/kart/Makefile:11-12
and apps/input say "-fasm keeps the asm keyword that PSL1GHT's headers use (ISO modes turn it off)". nxhello builds
without `-fasm` only because it never includes these headers.

Failing scenario: the test's `-std=c11 -O2 -Wall -Wextra -Werror -mcpu=cell` build of `thread_ps3.c` stops at the
first `LV2_SYSCALL` → `FAIL (build)`.

Fix: put `-fasm` in the plan's flags, as kart and input do. The flags were otherwise copied from nxhello.

### M2 (major): checks.sh:61 can never pass, because the generated C holds no strings
`grep -rqs 'store buffering' build/gen` looks for text, but `recomp.py` writes the guest's .rodata as byte data.
`grep -c "store buffering" tests/translator/generated/cthreads.c` gives **0**, even though the program prints that
line. Failing scenario: a correct implementation still gets "the store-buffering package was not translated from an
SB_REPORT build", and `ALL CHECKS PASSED` can never be printed.

Fix: check that the copy's generated file differs from the committed one
(`! cmp -s build/gen/cthreads.c tests/translator/generated/cthreads.c`). Alternatively, have the SB script print a
marker line such as `sb-build: CTHREADS_SB_REPORT`, and grep `sb.log` for it.

### M3 (major): the owner's package prints only to the TTY, which a real PS3 does not show. Locations: 01-plan.md:55-61 and "Checks for the owner" 1
The program has no video and no output hook, and it exits back to the XMB at once. On a retail or CFW console there is
no TTY to "read". Failing scenario: the owner installs `xlat_cthreads.pkg`, runs it, sees a black screen for a moment
and then the XMB, and cannot get the violation count. The package exists only for this check, so as planned it is
useless.

Fix: in the SB build only, also write the output to a file, for example through `rt_out_hook` to
`/dev_hdd0/tmp/xlat_cthreads_sb.txt`, which the owner can read over FTP. Or reuse nxhello's text console, `apps/nxhello/source/console.c`.
Then name in "Checks for the owner" where the result appears. The lane build must stay hook-free, so that its TTY
equals QEMU's output.

### m1 (minor): an unlocked signal during a rebind turns legal POSIX into exit 3. Location: 01-plan.md:35-40
`rt_c_pthread_cond_signal` and `_broadcast` do not need to hold the mutex. Scenario: thread B signals a condition
variable with no waiters, which is legal at any time. It reads the LV2 id. Thread C then starts the first wait with
a different mutex, which is legal because nobody waits, and destroys and re-creates the variable. B's `sysCondSignal`
on the old id gets `ESRCH` → `rt_th_fail` → exit 3.

The plan's waiter count is written under the old mutex but read under the new one, so the read is a data race. Fix:
- Make the count (and state/id) atomic, with acquire/release.
- Treat `ESRCH` from `sysCondSignal` and `sysCondBroadcast` as "no waiters", but only while the variable's
  generation changed.
- Or never destroy on rebind: leak the old LV2 condition variable, as in B1(a).

cthreads does not hit this, so it is minor.

### m2 (minor): thread priority is not specified, and "losers yield until ready" depends on it. Location: 01-plan.md:32-34, 41
`sysThreadCreate` takes a priority (0..3071). `sysThreadYield` yields only to threads of the same or higher priority.
RPCS3 emulates LV2's 2-thread PPU scheduler, and a real PS3 is strictly priority-based.

Scenario: the implementer picks priority 0 for the new threads, while main runs at 1001. A new thread spinning on
state 1 waits for a lower-priority creator. With 2 runnable spinners, the creator never runs again, and the program
livelocks until the lane's timeout.

Fix: the plan should say "the caller's priority, from `sysThreadGetPriority`". It should also say the state word uses
acquire on load and release on store 2, after the id is written. An alternative is a single init mutex made in an
`__attribute__((constructor))`, which avoids spinning altogether.

### m3 (minor): the 64-slot id table is not needed, because TLS works on this toolchain. Location: 01-plan.md:44-46
newlib's own `libc.a(lib_a-getreent.o)` keeps `t_reent` and `t_reentp` in `.tbss` (readelf shows them as TLS
symbols), and liblv2's `sysThreadCreate` sets up TLS for each thread (`__sysThreadInitialzeTLS`).
`static _Thread_local void *rt_th_cur;` therefore removes:
- the 64-thread limit (a new limit the hosts do not have; a guest that keeps 65 threads alive exits 3);
- the compare-and-swap;
- the freeing on exit;
- one `sysThreadGetId` plus a 64-slot scan in every `c_self()`, which runs on every guest mutex call and errno
  access. That cost adds up in the 80,000-lock `summer` section under RPCS3.

If the table stays, the plan's pthread_exit edge case is fine: `c_thread_main`'s own `setjmp` catches the longjmp,
so `fn` returns to the trampoline normally.

### m4 (minor): the attribute values are traps. Location: 01-plan.md:32
Start from `sysMutexAttrInitialize` and `sysCondAttrInitialize`, then set `attr_protocol = SYS_MUTEX_PROTOCOL_FIFO`.
PSL1GHT's "not shared" value is `0x200`, and the cond macro calls it `SYS_COND_ATTR_PSHARED` although it means *not*
shared. An implementer who writes `attr_pshared = 0` to mean "not shared" gets `CELL_EINVAL` from
`sysMutexCreate` and `sysCondCreate` in RPCS3 → exit 3 on the first lock. `sys_mutex_t` is `s32`, `sys_cond_t` is
`u32` and `sys_ppu_thread_t` is `u64`.

### m5 (minor): checks.sh:81's scope regex rejects the lane's own test layout
`tests/ps3-emulator/xlat_cthreads(_lse)?(/[A-Za-z0-9_.]+|\.expected)` allows only one level. docs/rpcs3.md:85 says
"A test is a PSL1GHT project (`Makefile`, `source/`)". Scenario: the implementer writes `xlat_cthreads/source/main.c`
→ "files outside scope". Fix: allow `(/source)?/[A-Za-z0-9_.]+`, or say "top-level .c" in the plan.

### m6 (minor): checks.sh:23 fails on a comment
`grep -qE 'pthread|PTHREAD' thread_ps3.c` matches any comment that mentions `pthread_exit`. The plan's own edge case
(01-plan.md:95) invites such a comment. Fix: `grep -qE '#include *<pthread\.h>|\bpthread_[a-z_]+ *\('`, or tell the
implementer that comments must not say "pthread".

### m7 (minor): the SB package can disappear without notice, and its Makefile needs more. Locations: checks.sh:62-64, 87; 01-plan.md:55-61
If `/scratch` is not mounted and `SB_PKG_OUT` is unset, nothing is copied. The checks then pass, and `rm -rf "$L"`
deletes the only `.pkg`, so the report cannot name its path. Fix: fail, or at least `bad`, when no output folder
exists.

The plan should also list what `make pkg` needs from the test Makefile:
- `TITLE`, `APPID` and `CONTENTID` (the defaults in `ppu_rules` are empty);
- `LIBS := -lrt -llv2`, because `sysThreadCreate`, `sysThreadExit` and `sysThreadGetId` are liblv2 stubs.

### m8 (minor): the 60 s RPCS3 timeout is untested for this workload. Location: 01-plan.md:62, checks.sh:49
In `summer`, 4 threads make 80,000 guest locks. Each one also takes the global `c_thr_lock` in `c_obj_get`, so there
are about 3 LV2 mutex operations per guest lock or unlock. A FIFO LV2 mutex hands ownership to the next waiter
directly (a lock convoy), so each contended unlock is a host thread switch in RPCS3. It runs under linux/amd64
emulation on the Mac, and RPCS3 compiles the program with LLVM on every fresh run.

Scenario: run 2 of 3 takes 65 s → `FAIL (timeout)`. Fix: the implementer records each run's time in the report.
checks.sh sets `PS3_TIMEOUT` (for example 180) explicitly, so a slow run fails as "slow", not as flaky.

### Nits
- n1 (01-plan.md:27): ppu-gcc 13.2 defines `__PPU__` and `__lv2ppu__`, and not `__PSL1GHT__`. Name `__PPU__` in the
  plan and drop "whichever".
- n2 (01-plan.md:91): the 8- and 16-bit atomics are less of a risk than the plan says. The big-endian lane already
  builds `xlat_cthreads_lse` with `-mcpu=cell` (big-endian-lane.sh:62) on GCC's masked `lwarx`/`stwcx.` expansion, and
  passes under qemu-ppc64. No libatomic is needed or present: none ships in ps3dev. The RPCS3 run adds only RPCS3's
  reservation emulation.
- n3 (01-plan.md:81, step 3): `exit()` from the generated main already ends an RPCS3 run cleanly. nxhello_frames
  ends that way (`rt_start` → `exit` → atexit `done`, with no `sysProcessExit`), and librt's `__librt_exit` handles
  it. No main wrapper is needed, which keeps the "one source file" criterion.
- n4 (01-plan.md:41): the trampoline needs `fn` and `arg` in a heap block that it frees. It cannot sit on
  `rt_th_start`'s stack. On a failed `sysThreadCreate` the caller frees it.
- n5: `rt_th_fail` writes to stderr. Check once that RPCS3's TTY.log shows fd 2, or the lane's failure diff shows
  only missing lines with no reason.
- n6 (checks.sh:65): the breakout `include %s/...` line breaks if the container's repo path has a space. It is fine
  at the usual mount point, but worth a quoted path or a comment.

## What holds up
- The LV2 calls the plan names exist with the expected shapes. `sysCondCreate(&c, mutex, &attr)` binds at creation.
  `sysCondWait(c, 0)` releases the mutex and takes it back before it returns. `sysThreadCreate(&id, void(*)(void*),
  arg, prio, stack, THREAD_JOINABLE, name)`, `sysThreadJoin(id, &u64)`, `sysThreadYield()`, `sysThreadExit(u64)` and
  `sysThreadGetId(&id)` all match.
- newlib's malloc and stdio locks are lwmutexes (`lib_a-lock.o` calls `sys_lwmutex_*`), and newlib's reent is per
  thread, so the host `calloc` in `c_host_alloc` and the host `snprintf` in `c_float` are thread-safe on the PS3.
- The pthread_exit path keeps the trampoline intact, because the longjmp lands inside `c_thread_main`. Byte order is
  not affected: LV2 ids never enter guest memory.

## Verdict
PLAN_CHANGES: B1, M1, M2 and M3 must go into the plan first. B1 needs a design decision in `thread_ps3.c`, because
pthread.c is out of scope. M1 is a one-flag fix. M2 is a one-line fix in checks.sh. M3 needs an SB-only output path
the owner can read.
