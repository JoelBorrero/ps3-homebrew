---
verdict: APPROVE
round: 1
---
# Code review

## Lanes run again
No code lanes (`lanes: none`).
- `bash .pipeline/001-repo-and-pipeline/checks.sh`: `ALL CHECKS PASSED`.
- The two review commands from `.claude/agents/adversary.md` run as written: the diff shows only `README.md`; the
  untracked list shows 15 files, all in scope.

## Plan conformance
- Acceptance criteria met / missed: all met. I read each file, not only the checks. `AGENTS.md` has the six headings
  in order, invariants (a) to (f), the lane table with "set by 002/003/004", and the git rules. `.pipeline/README.md`
  carries every quoted rule. The five templates carry the owner checklist and results, `awaiting-owner`, rounds,
  lanes, `base_sha` and the verdicts. `docs/plan.md` is the 4-line note plus the public copy. `.gitignore`, `backlog.md`,
  `docs/third-party.md` and both agent files match the plan.
- Out-of-scope changes: none.
- Kupo leftovers: only "Adapted from the owner's Kupo pipeline" in `.pipeline/README.md:3`, which the plan allows. No
  Flutter, Django, ClickUp, wallet, coordinates, `tasks.json`, "no branches" or two-computers text outside `docs/plan.md`.
- Personal data: no names of people or email addresses outside the ticket folder and `docs/plan.md`. The only
  account name is the owner's GitHub repo URL in the public copy, which is the repo's own address.
- Owner's checks: none required.

## Findings
### [minor] Nobody is told to create the ticket branch or open the pull request
- Where: `AGENTS.md:46` and `.pipeline/README.md:50` (one branch and one pull request per ticket), against
  `.claude/agents/implementer.md:13` ("do NOT create branches") and Close in `.pipeline/README.md:28-32`.
- Failing scenario: from 002 on, a session reads that each ticket has a branch and a pull request, but no file says
  the main session creates the branch before recording `base_sha`, or opens the pull request at Close. A session may
  commit the plan on `main`, or leave the work uncommitted at close.
- Suggested fix: add "the main session creates the branch before planning and opens the pull request at Close".

### [minor] No template for `00-plan-review.md`
- Where: `.claude/agents/adversary.md:15` (plan mode) and `.pipeline/templates/` (no `00-plan-review.md`).
- Failing scenario: the plan-mode adversary writes the findings in its own layout. The verdict values `PLAN_OK` and
  `PLAN_CHANGES` appear only in the agent file, so a triager scanning the file may not find them. Kupo had no
  template either, so this is inherited, not a regression.
- Suggested fix: add a small template, or put a front matter `verdict:` line in the agent instruction.

### [nit] Implementer is told to run "every agent lane the plan lists"
- Where: `.claude/agents/implementer.md:12`.
- Failing scenario: a plan with `lanes: host, ps3-emulator` makes the implementer look for a command for the owner
  lane. `AGENTS.md` says the owner runs those, so the intent is clear, but the wording could be read either way.
- Suggested fix: "every lane the plan lists that agents run (see the table in `AGENTS.md`)".

### [nit] Kupo's "Analyze" step and "test names carry rule IDs" were dropped
- Where: `AGENTS.md:36` (lifecycle is "plan, implement, test, review, fix at the root").
- Failing scenario: none that breaks a ticket; the plan doc's lifecycle asks only for those five steps.
- Suggested fix: none needed.

### [nit] The implementation report keeps only the last line of the check output
- Where: `.pipeline/001-repo-and-pipeline/02-impl-report.md:25-27`.
- Failing scenario: none; the check prints only that line on success. This folder is deleted at close.
