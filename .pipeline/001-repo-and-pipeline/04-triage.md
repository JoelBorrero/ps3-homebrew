---
round: 1
decision: fix
---
# Triage

The adversary's round-1 review (`03-review.md`) approved with two minor findings and three nits (A-1 to A-5 below,
in its order). While triaging, the main session found a major defect the review missed (M-1), so this round goes back
to the implementer. A-1 to A-3 are cheap and go into the same round.

| Finding | Severity | Decision (accept/reject/defer) | Reason |
|---|---|---|---|
| M-1 The lane table names the wrong ticket for every lane (`AGENTS.md:31-34`) | major | accept | See below. |
| A-1 Nobody is told to create the ticket branch or open the pull request (`AGENTS.md:46`, `.pipeline/README.md:50`) | minor | accept | Needed from 002 on; fixed in this round because a round runs anyway. |
| A-2 No template for `00-plan-review.md` (`.claude/agents/adversary.md:15`) | minor | accept, variant | The review's own alternative: a `verdict:` front matter line in plan mode. A new template would widen the scope. |
| A-3 "Every agent lane the plan lists" reads as including the owner's lanes (`.claude/agents/implementer.md:12`) | nit | accept | One-line wording fix. |
| A-4 Kupo's "Analyze" step and rule-ID test names were dropped (`AGENTS.md:36`) | nit | reject | The plan doc asks for these five steps; nothing breaks. |
| A-5 The report keeps only the last line of the checks output (`02-impl-report.md:25-27`) | nit | reject | That is all the script prints on success, and the folder is deleted at close. |

**M-1 [major] The lane table names the wrong ticket for every lane.**
- Where: `AGENTS.md:31-34`, the Command column.
- Evidence: in the plan doc's roadmap, 003 is the "Emulator lane spike" (RPCS3) and 004 brings the 64-bit PowerPC
  cross compiler and QEMU user mode. `AGENTS.md` says Big-endian is "set by 003" and PS3 emulator "set by 004".
  Host says "set by 002", but 002 builds a PSL1GHT sample for the PS3, not a host build. Real PS3 says
  "set by 004", but 004 has nothing to do with the PS3. In the Test strategy, the real-PS3 lane is the owner's
  checklist, first used by 010.
- Failing scenario: the 003 session reads that it sets up the big-endian lane and installs PowerPC GCC and QEMU,
  which is 004's job. Or the 004 session leaves the big-endian command unset because `AGENTS.md` says 003 sets it.
  Either way, later plans cite the wrong ticket for a lane.
- Root cause: the plan said "set by 002/003/004" without saying which ticket sets which lane. It assumed those three
  tickets set up all four lanes, which is wrong for Host and Real PS3. No check tested the mapping, and the review
  did not compare the table with the roadmap.
- Fix: fix-plan item 1. The planner added check 15 to `checks.sh`, which tests the four rows.

## Fix plan (if decision = fix)
Round 2. Change only what is listed here; everything else stays as it is.
1. **`AGENTS.md`, lane table:** keep the first three columns and set the Command column so the four rows read exactly:

   ```text
   | Host | `host` | Agents, Linux x86-64 | set by the first ticket that adds code (010 or 020) |
   | Big-endian | `big-endian` | Agents: 64-bit PowerPC GCC and QEMU user mode | set by 004 |
   | PS3 emulator | `ps3-emulator` | The owner, in RPCS3 (agents if 003 finds a way) | set by 003 |
   | Real PS3 | `real-ps3` | The owner, on a PS3 running HEN | a checklist in each plan, first in 010 |
   ```
2. **`AGENTS.md`, `## Git`:** in the bullet about branches, add that from 002 on the main session creates the
   ticket's branch from the latest `main` before planning (or uses the branch the session was given) and opens the
   pull request at close. Use the words "opens the pull request".
3. **`.pipeline/README.md`:** in Flow step 1, say that from 002 on the main session first creates the ticket's
   branch from the latest `main` (or uses the branch the session was given) and records that commit as `base_sha`.
   In step 6, after the Conventional Commit, say that from 002 on it pushes the branch and opens the pull request,
   which the owner merges. Use the words "opens the pull request".
4. **`.claude/agents/adversary.md`, plan mode step 3:** say that `00-plan-review.md` starts with front matter
   holding `verdict: PLAN_OK` or `verdict: PLAN_CHANGES` and `round: 1`, the same way `03-review.md` starts with
   its verdict.
5. **`.claude/agents/implementer.md`, step 4:** say "Run every lane in the plan's `lanes:` line that agents run (see
   the table in `AGENTS.md`) and fix failures", keeping the rest of the step.
6. Run `bash .pipeline/001-repo-and-pipeline/checks.sh` until it prints `ALL CHECKS PASSED` (checks 15 and 16 are
   new). In `02-impl-report.md`, set `round: 2` and add a "Round 2" section listing the changes and the final checks
   output.

## Usage
- Rounds used: 1 of 3 (round 2 starts with this fix plan).
- Notes on quota cost: round 2 is five small edits, then one implementer run and one review run.
