---
round: 1
decision: close
---
# Triage

The review's verdict is `APPROVE`: no blocker or major. Minor findings never start another round, so 002 closes.

| Finding | Severity | Decision (accept/reject/defer) | Reason |
|---|---|---|---|
| Soname map misses `libcrypto.so.3`, `libelf.so.1`, `libncursesw.so.6`, `libpython3.12`; an unmapped soname aborts setup | minor | defer | Real, but only on an image without those libraries; this container has them. Backlog, with a fake `ldd`/`apt-get` test. |
| `find` under `pipefail` aborts silently if an SDK folder is missing | minor | defer | Only a future nightly with another layout triggers it. Backlog, with the soname fix. |
| SDK third-party row leaves out `portlibs` licences | minor | defer | Nothing from `portlibs` is used or stored yet. Backlog: fix before a ticket links one. |
| `build-sample.sh` skips the env script when any `ppu-gcc` is on `PATH` | minor | defer | Only a hand-made partial environment triggers it. Backlog. |
| Nits: `tar` owner ids, dangling symlink, stage folder after `kill -9`, modified clone reuse, spaces in paths, TTY list from sources | nit | defer | Nits never block; the backlog entry lists them for the hardening pass. |

## Fix plan (if decision = fix)
none

## Usage
- Rounds used: 1 of 3.
- Notes on quota cost: one plan review, one implementation, one code review, all on Sonnet. `checks.sh` downloads about
  325 MB per run and ran three times (implementer twice, adversary once).
