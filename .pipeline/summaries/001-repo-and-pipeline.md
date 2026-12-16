---
status: done
base_sha: a6d5275
rounds: 3 of 3
---
# 001: Repo and pipeline

**Goal:** set up the repo so every later ticket can run the pipeline: plan, plan review, implement, code review,
triage and close.

## What changed
- **Agent rules.** `CLAUDE.md` imports `AGENTS.md`, which every session loads: the project, the sources of truth,
  the invariants, the four test lanes with the ticket that sets up each, and the git rules.
- **Pipeline.** `.pipeline/README.md` holds the flow and its rules. `.pipeline/templates/` has the plan, report,
  review, triage and summary templates. `backlog.md` and `summaries/` keep what outlives a ticket.
- **Agents.** `.claude/agents/adversary.md` reviews plans and code and never edits. `implementer.md` builds an
  approved plan and never commits. Both run on Sonnet.
- **Public copy of the plan.** `docs/plan.md` is the plan doc without personal details, under a 4-line note.
  `docs/third-party.md` will record the licence of anything third-party.
- **`.gitignore`** keeps build outputs, PS3 and Switch binaries, firmware, keys, licence files and logs out of git.

## Decisions
- `CLAUDE.md` is one line, `@AGENTS.md`, so every session in the repo gets the rules without being told.
- 001 went straight to `main` without a pull request, at the owner's request (D12). From 002 on, each ticket gets a
  branch and a pull request (D11).
- `docs/plan.md` leaves out personal details and private links (D13). The rule for making it lives in the plan doc,
  because a list of what to remove would itself name those details.
- No lane command is invented ahead of time. 003 sets the PS3 emulator lane, 004 the big-endian lane, the first
  ticket with code the host lane, and each plan's checklist the real-PS3 lane.

## Deferred
- `.pipeline/README.md` step 1 does not say to push a new branch with `-u` right away (`AGENTS.md` does).
- Where the owner's check results go once a ticket closes (decide before 010).
- A `.gitignore` exception for built test fixtures (from 020).

## Lanes and results
- No code lanes (`lanes: none`). The ticket's checks script (17 checks: files, Kupo leftovers, rules, templates,
  agent files, links, the public copy, personal data, ignore rules, scope) printed `ALL CHECKS PASSED`.

## Owner's checks and results
none

## Plan doc update
none
