---
round: 2
decision: fix
---
# Triage

Round 2 review (`03-review.md`): CHANGES_REQUESTED, with one major, seven minor findings and four nits (R2-1 to
R2-12 below, in its order; its summary line says six minors but it lists seven). The round-1 triage is in git history (commit aaa89ce). Round 3 is the last round the rules
allow, so its fix plan gives the exact text for every change.

| Finding | Severity | Decision (accept/reject/defer) | Reason |
|---|---|---|---|
| R2-1 Close refreshes `docs/plan.md` before the plan doc is updated (`.pipeline/README.md:21-24`) | major | accept | The copy would always be one close behind. Fix items 1 and 2. At this close the main session also fixes the doc's own "Closing" rule. |
| R2-2 The refresh has no recipe; the word list dies with the ticket folder (`.pipeline/README.md:21`) | minor | accept | Fix item 1: export, apply the doc's public-copy rule (the private doc says what to check afterwards), keep the note, read the diff. The word list cannot go into a public repo. |
| R2-3 "The doc wins on the plan" is not the doc's rule (`AGENTS.md:13`, `docs/plan.md:2`) | minor | accept | Fix items 4 and 6 use the doc's own words. At this close the main session makes the doc's start prompt say "about a ticket" too. |
| R2-4 `git pull --ff-only` fails on a branch with no upstream (`AGENTS.md:42`) | minor | accept | Fix item 5: push the branch with `-u`. |
| R2-5 A Blocked reason goes on the status board, not in "Where we are" (`.pipeline/README.md:39`) | minor | accept | The doc says "Where we are". Fix item 3. |
| R2-6 Owner results and Close do not fit together (`.pipeline/README.md:19-25`) | minor | defer | It matters from 010, the first ticket with owner checks, and the answer involves the owner. Goes to `backlog.md` as an open question. |
| R2-7 Close has no push step for 001; `commit:` cannot hold its own sha (`.pipeline/README.md:23`, `templates/summary.md:3`) | minor | accept | Fix items 1 and 7: every close pushes; the summary keeps `base_sha` and drops `commit:`. |
| R2-8 Neither agent file says to set `round:` (`implementer.md:14`, `adversary.md:31`) | minor | accept | Fix item 10, plus the triage step in fix item 1. |
| R2-9 No place in the summary for a doc update made without the connector (`.pipeline/README.md:25`) | nit | accept | Fix item 7. |
| R2-10 Triage template says `commit`, the README says Close (`templates/04-triage.md:3`) | nit | accept | Fix item 8. |
| R2-11a `.gitignore` lacks `*.rap`, `*.rif`, `*.edat` (`.gitignore`) | nit | accept | PS3 licence and key files; fix item 9. |
| R2-11b `*.elf` and `*.nro` would also hide test fixtures (`.gitignore`) | nit | defer | Matters from 020; goes to `backlog.md`. |
| R2-12 Long lines and quotes that exist only for a check (`AGENTS.md:45`, `.pipeline/README.md:9,30`) | nit | accept | Fix items 1, 2 and 5; check 17 keeps lines within 120 characters. |

## Fix plan (if decision = fix)
Round 3. Change only what is listed here, using the exact text given. The planner added check 17 to `checks.sh` for
these changes. In every replacement, keep lines within 120 characters.

1. **`.pipeline/README.md`, Flow:** replace step 1 (line 9) with:

   ```text
   1. **Plan** (main session): write `01-plan.md` from `templates/01-plan.md`. From 002 on, first create the ticket's
      branch from the latest `main` (or use the branch the session was given) and record that commit as `base_sha`.
   ```

   Replace the second bullet of step 5 (line 18) with:

   ```text
      - Otherwise: write a short fix plan in `04-triage.md`, add 1 to `round:` in `01-plan.md` and go back to step 3.
   ```

   Replace step 6 (lines 19 to 25) with:

   ```text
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
   ```

2. **`.pipeline/README.md:30`:** remove the quotation marks, so the line starts `- At most 3 code rounds.`
3. **`.pipeline/README.md:39`:** replace the line with `- A Blocked ticket gets one reason line in "Where we are" in the plan doc.`
4. **`AGENTS.md`, `## Sources of truth`:** replace the third bullet (lines 13 and 14) with:

   ```text
   - If `docs/plan.md` differs from the doc, trust the doc.
   - If the doc and the repo disagree about a ticket, the repo wins: a summary in `.pipeline/summaries/` on `main`
     means Done, and an open pull request means In review.
   ```

5. **`AGENTS.md`, `## Git`:** replace the bullet on lines 44 and 45 with:

   ```text
   - From ticket 002 on, each ticket gets one branch and one pull request. Ticket 001 went straight to `main`. The
     main session creates the ticket's branch from the latest `main` before planning (or uses the branch the session
     was given), records that commit as `base_sha` in the plan, pushes the branch with `git push -u origin <branch>`
     so later sessions can `git pull --ff-only`, and opens the pull request at close.
   ```

6. **`docs/plan.md`, line 2 only** (the note): replace it with
   `> It is refreshed at every ticket close and leaves out personal details. If it differs from the doc, trust the doc; if the doc and the repo disagree about a ticket, the repo wins.`
   Change nothing else in `docs/plan.md`.
7. **`.pipeline/templates/summary.md`:** delete the line `commit: <short sha>` (keep `base_sha`). At the end of the
   file, add:

   ```text

   ## Plan doc update
   Only if this session could not update the plan doc: the changes to make in it. Otherwise "none".
   ```

8. **`.pipeline/templates/04-triage.md:3`:** `decision: close | fix | escalate`.
9. **`.gitignore`:** add `*.rap`, `*.rif` and `*.edat` next to the key patterns, with a short comment if that part of
   the file has one (PS3 licence and key files).
10. **`.claude/agents/implementer.md`, step 6:** add the sentence "Set `round:` in the report to the plan's `round:`."
    **`.claude/agents/adversary.md`, code mode step 5:** add the sub-bullet "- Set `round:` to the plan's `round:`."
11. Run `bash .pipeline/001-repo-and-pipeline/checks.sh` until it prints `ALL CHECKS PASSED`. In `02-impl-report.md`,
    set `round: 3` and add a "Round 3" section listing the changes (`file:line`) and the final checks output.

## Usage
- Rounds used: 2 of 3 (round 3 starts with this fix plan, and it is the last).
- Notes on quota cost: round 3 is ten small edits with exact text, then one implementer run and one review run.
