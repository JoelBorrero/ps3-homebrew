# Triage

The review requests changes: 0 blockers, 1 major, 2 minors, 5 nits. The reviewer looks at the fixes before the complete run.

| Finding | Decision |
|---|---|
| Wrong output that differs by the last newline gets a second try | Accepted, as suggested, with the three guests as cases |
| TERM just before `wait` is seen only when the emulator ends | First accepted, then dropped: measured again with a clock, the late signals came after the emulator had ended, and the fault does not show. The one hang in 423 runs goes to the backlog, cause unknown |
| A stand-in in the new tests can wait for ever | Accepted |
| Two faults in `checks.sh` that no test sees | No change. The run is red or right either way |
| The mark depends on the language | Accepted: `LC_ALL=C` for `timeout` alone, if `generate.sh` keeps its own; otherwise no change |
| A TERM waits for the second try | No change. The queue does the same |
| No test fails for certain without the repair | The summary says it |
| `docs/rpcs3.md` after the major | Accepted |
| `tools/lanes-container.sh`: the copy of bash can run `clean` | Backlog |

## Fix plan
1. `tools/rpcs3-run.sh` says after `--- end TTY ---` whether it added the newline; the lane drops the last byte only then. Criterion 3 and the edge case of the plan say so too.
2. Dropped, see the table.
3. The stand-in's loop ends with `timeout`.
4. The language, the docs.
