# Pipeline: Plan, Plan review, Implement, Code review, Triage, Close

Adapted from the owner's Kupo pipeline. Claude only, one step at a time. The main session is the planner and
triager. The `implementer` and `adversary` agents (see `.claude/agents/`) talk only through files in
`.pipeline/<NNN-slug>/`. One ticket is one folder, one plan and, from 002 on, one branch and one pull request.

## Flow

1. **Plan** (main session): write `01-plan.md` from `templates/01-plan.md`. From 002 on, first create the ticket's
   branch from the latest `main` (or use the branch the session was given) and record that commit as `base_sha`.
   Push the new branch right away with `git push -u origin <branch>`.
2. **Plan review** (`adversary`, plan mode): attacks the plan before any code exists. Writes `00-plan-review.md`.
   The planner folds accepted findings into `01-plan.md`. One round of plan review only. Then the owner approves.
3. **Implement** (`implementer`): reads `AGENTS.md` and `01-plan.md`. Writes code and tests, runs the agent lanes and
   writes `02-impl-report.md`. Does not commit. The ticket's `checks.sh` comes from `templates/checks.sh`, and
   `tools/checks.sh` runs it with the lanes and the common checks (see `AGENTS.md`, Lanes).
4. **Code review** (`adversary`, code mode): reads the plan, the diff and untracked files, and runs the agent lanes
   itself. Writes `03-review.md` with a verdict, overwritten each round.
5. **Triage** (main session): accept, reject or defer each finding in `04-triage.md`.
   - `APPROVE`, or no accepted blocker or major: go to Close.
   - Otherwise: write a short fix plan in `04-triage.md`, add 1 to `round:` in `01-plan.md` and go back to step 3.
6. **Close** (main session):
   - Write `summaries/<NNN-slug>.md` from `templates/summary.md`, with the rounds used.
   - Delete the ticket folder and add deferred findings to `backlog.md`.
   - Update the plan doc: the ticket's status, "Where we are" and any new decisions.
   - Refresh `docs/plan.md` from the updated doc: export it as Markdown, apply the public-copy rule in the doc's
     "Start here" (it says what to leave out and what to check afterwards) and keep the 4-line note at the top.
     Read `git diff docs/plan.md` before committing: nothing personal may go into this public repo.
   - Make one Conventional Commit and push it. From 002 on, push the branch with `git push -u origin <branch>`;
     the main session opens the pull request, which the owner merges.
   - A session without the Claude Docs connector writes the doc update in the summary's "Plan doc update"
     section, makes the same change in `docs/plan.md` by hand, and tells the owner.

## Rules

- One round of plan review. No code before the owner approves the plan.
- At most 3 code rounds. Still blocked after round 3: stop and go back to the owner. The plan was probably wrong.
- Only blocker and major findings block. Minor findings and nits never start another round.
- Every finding needs `file:line` plus a failing scenario, or the finding becomes a nit.
- The adversary never edits code. The implementer never commits and never goes beyond the plan. Deviations go in
  `02-impl-report.md`.
- Agents talk only through files in the ticket folder.
- The checks are the lanes (see `AGENTS.md`). The implementer runs the agent lanes and the adversary runs them again.
- Checks only the owner can do are listed in the plan's "Checks for the owner". Their results go in the report,
  whose status is `awaiting-owner` until they are in. The ticket stays In review meanwhile.
- A Blocked ticket gets one reason line in "Where we are" in the plan doc.
- One branch and one pull request per ticket from 002 on. `base_sha` is the `main` commit the branch starts from, and
  the code review reads `git diff <base_sha>`, so the base must be committed before implementation starts.
- Push the ticket's files after each step, in `docs(pipeline): ...` commits that touch only the ticket folder. The
  adversary's diff excludes that folder, so these files never count as code changes.
- A ticket shows In review until the owner merges its pull request. The next session then marks it Done. Ticket 001
  has no pull request: it is Done once its summary is on `main`.

## Quota discipline

- Both agents run on Sonnet. Use a stronger model for risky work, such as the recompiler's core or RSX code.
- Trivial changes (typos, one-line fixes) skip the pipeline: just do them.
- Plans stay short: acceptance criteria and a file list, not essays.
- Copy the rounds used into the summary front matter when closing.
