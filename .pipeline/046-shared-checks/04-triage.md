---
round: 2
decision: close
---
# Triage

| Finding | Severity | Decision | Reason |
|---|---|---|---|
| An early exit deletes the folder that `WORK` names | blocker | accept | It deletes a caller's folder and breaks every whole run |
| A new test that never ran ends in `ALL CHECKS PASSED` | major | accept | Against the ticket's goal |
| A deleted test of the tools passes | major | accept | The same, for the tests that guard this script |
| `base_sha` equal to the ticket's own commit | minor | accept | Must be an ancestor of `origin/main`; if that ref is missing, exit 2 |
| A lane named twice | minor | accept | Exit 2 |
| Private words in link targets, file names, a list with CR | minor | accept | The repo is public |
| Files in a lane's folder that are neither test nor `.expected` | minor | accept | Files that tests really use are named, not allowed by a pattern |
| A killed docker client leaves its container | minor | accept | Remove by the known id only |
| 12 faults that `checks_test.sh` misses; its cost | minor | accept | A case for each; the cost comes down by merging and running side by side, never by leaving cases out |
| Ignored files and `--assume-unchanged`; a comma in a path | nit | reject | Same as 042; the second stops safely |
| Old log folders are never removed | nit | accept | Only a line in the docs that says where they are |
| 60 s for each host test | nit | reject | In the plan |

## Fix plan
1. The blocker with its two cases (a caller's `WORK` survives; a nested run), then the majors, then the minors.
2. Each fix gets a planted fault that fails without it.
3. The whole of `tests/tools/run.sh` in a real container, through the real `tools/checks.sh` job and not a stand-in, before the whole run.

# Round 2

The review approved the code: no blocker or major. The accepted fix is small and needs no new round. What is left is one complete run, after 043 is merged.

| Finding | Severity | Decision | Reason |
|---|---|---|---|
| A new test with a quote or backslash in its name is not seen as new | minor | accept | A false `ALL CHECKS PASSED`, however unlikely; one case proves the fix |
| The two nits | nit | accept if a line or two each, else defer | The report says which |
