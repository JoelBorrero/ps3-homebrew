---
round: 1
decision: fix
---
# Triage

The review approves. The fixes are small, and the review tried the largest one, so the implementer makes them and no second review round follows; the coordinator reads the difference.

| Finding | Severity | Decision (accept/reject/defer) | Reason |
|---|---|---|---|
| A lane's test that is lost from the queue still passes the run; `green` is blind for `ps3-emulator` | minor | accept | This script is the last guard. M1 closed the same gap for all other jobs, and the fix is small |
| The case for `-j` also accepts `-j1` | minor | accept | One pattern |
| No case has a tools' test that says `1 passed, 1 failed` and exits 0; none looks for `PS3_TIMEOUT=300` | nit | accept | One more file and one more line in cases that are there |
| The comment of `case_tools_tests` is old | nit | accept | One line |
| The template does not name all programs that can be a package | nit | accept | A few words |
| A build that fails only without `-j` is not seen | nit | reject | The owner's packages are built with `-j3`, so that is the build to test |

## Fix plan (if decision = fix)
1. `tools/checks.sh`: a lane's job that passed goes to `passed_jobs`, and the check at the end also asks the disk for each lane of the plan, without what `PS3_TESTS` leaves out. What is left out stays named at the end, as today.
2. `checks_test.sh`: `case_not_in_the_queue` also loses one test of each kind of lane, `ps3-emulator` among them. `green` looks for whole lines of the lanes' counts.
3. `package_test.sh`: `only_under_j` fails with `-j1` and passes with `-j3`.
4. The accepted nits.
5. Plant again: a `ps3-emulator` test lost from the queue, one of `switch-ps3-emulator`, `-j1`, `PS3_TIMEOUT=300` lost, `1 passed, 1 failed` accepted.

## Usage
- Rounds used: 1
- Notes on quota cost: one implementer and one reviewer session.
