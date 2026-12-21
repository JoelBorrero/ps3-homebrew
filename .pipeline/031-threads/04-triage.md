---
round: 1
decision: fix
---
# Triage, round 1

The adversary requested changes (`03-review.md`): one major, three minors, two nits. All are accepted; round 2 fixes
the major, the three minors and the errno doc nit.

| Finding | Severity | Decision |
|---|---|---|
| `LDAR`/`STLR`, `LDAXR`/`STLXR` and LSE `L`/`AL` forms mapped to C acquire/release, which allows a release store to pass a later acquire load (Arm forbids it; GCC's seq_cst relies on it) | major | Fix: in threaded programs map `LDAR`, `STLR`, `LDAXR`, `STLXR` and the `L`/`AL` LSE forms to `__ATOMIC_SEQ_CST`; `A`-only LSE forms stay acquire; update `docs/translator.md`'s table. Add a store-buffering case to `cthreads.c` that prints only a scheduling-independent summary (it cannot fail reliably on the lanes, so it documents intent) |
| `puts`/`putchar`/`fputs`/`fputc`/`fwrite` write outside `c_io_lock` | minor | Fix: take the lock in every output wrapper under `RT_THREADS` |
| libnx programs now accept the glibc-layout thread wrappers; `MRS TPIDR_EL0` silently reads 0 there | minor | Fix: exclude thread wrappers from the nx symbol set and keep `MRS`/`MSR TPIDR_EL0` refused (unsupported) for `--nx-map` programs |
| `pthread_exit` inside a `pthread_once` routine leaves the control at 1 (later callers hang) | minor | Fix: reset the control to 0 and wake waiters when the routine exits through `pthread_exit` |
| `pthread_exit` from a `qsort` comparator leaks qsort's temporary block | nit | Backlog |
| Docs: the errno word is 4 bytes, not 8 | nit | Fix |

Round 2: rerun checks.sh once at the end (D19).

---
round: 2
decision: close
---
# Triage, round 2

The adversary approved round 2 (`03-review.md`, "Round 2"): the major and the three minors are fixed as triaged, no
new findings. checks.sh ALL CHECKS PASSED (implementer's run after the fixes).

## Usage
- Rounds used: 2 of 3. Two checks.sh runs; lanes one at a time (D19).
