---
round: 1
decision: close
---
# Triage

The review approved the code: no blocker or major. The main session made these fixes itself after it.

| Finding | Severity | Decision | Reason |
|---|---|---|---|
| `fprintf` hides an earlier error that newlib reports | minor | accept | It gives -1 while the error flag is set; one case in `files_test` |
| No test sees a save whose `fflush`, `fsync` or `fclose` result is ignored | minor | accept | `saves_test` expects -1 and the old file when a call that writes the new file fails; the three mistakes, planted again, now fail |
| No test sees a failed save that is not tried again | minor | accept | Two cases in `files_test`; the mistake, planted again, now fails |
| A folder can hide a file that is only there as `x.ps3old` | nit | defer | Needs one name used as a file and as a folder, and a stop inside a save; backlog |
| The test program relies on the order in which arguments are evaluated | nit | accept | One call per `printf` where the order matters |

Also: `.gitignore` names the `save` folder of a program run from inside `apps/`, as the implementation report suggests.
