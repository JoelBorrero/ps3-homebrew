---
round: 1
---
# Triage

The review approved the code: no blocker or major. All four findings are accepted and fixed by the main session, without
another round.

| Finding | Decision | What changed |
|---|---|---|
| minor: written rules without a test | Accepted | `sdl_files_test.c` has cases for all eight; the hook's blocks are counted, so a file never freed fails the test |
| nit: `romfs.h` keeps up to twice the file's size; the message | Accepted | The block is cut to the file's size; the message adds "or does not fit in memory" |
| nit: argument order in the test program | Accepted | One result a `printf`; the output is the same |
| nit: two sentences of 036 | Accepted | They name 039's INDEX8 exceptions |

Each of the eight changes the review names, made again on a copy, now fails the unit test. The address and
undefined-behaviour checkers find nothing. Then `checks.sh` ran again in full on the final code: ALL CHECKS PASSED (host 48,
big-endian 34, switch-host 9, RPCS3 3 and 3, 0 failed).
