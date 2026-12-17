---
round: 1
decision: close
---
# Triage

| Finding | Severity | Decision (accept/reject/defer) | Reason |
|---|---|---|---|
| `putc` is not on the list, and glibc's header turns `putchar(c)` into `putc(c, stdout)` at `-O2` | minor | defer | Adding it changes the planned list of 34 and its checks; 024 revisits the list for newlib, which has its own rewrites. In `backlog.md` |
| Generated tests hold about 24 KB of glibc data bytes each; `docs/third-party.md` said glibc is not in the repo | minor | accept | The main session updated the glibc row (023, LGPL 2.1 or later) and allowed `docs/third-party.md` in `checks.sh`'s scope check |
| `strcmp`/`strncmp` magnitude differs from glibc on ARM64 | nit | reject | C defines only the sign; documented |
| `qsort` always takes its buffer from the guest heap | nit | defer | In `backlog.md` |
| `printf("%*d", INT_MIN, 1)` writes 2 GiB of spaces instead of failing with `EOVERFLOW` | nit | defer | In `backlog.md` |

## Fix plan (if decision = fix)
None.

## Usage
- Rounds used: 1 of 3
- Notes on quota cost: one plan review round (one blocker, five majors), one implementation, one code review.
