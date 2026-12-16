---
status: ready-for-review
round: 2
---
# Implementation report

The plan has no owner checks, so the status is `ready-for-review`.

## Done (map to acceptance criteria)
- [x] `README.md` (11 lines): what the repo is, three links, no licence yet.
- [x] `CLAUDE.md` is `@AGENTS.md` plus a newline.
- [x] `AGENTS.md` has the six headings in order, with the invariants (a) to (f), the lane table and the git rules.
- [x] `.pipeline/README.md` has the flow and every quoted rule.
- [x] Five templates, `backlog.md`, `summaries/.gitkeep`, `docs/third-party.md`.
- [x] `.claude/agents/adversary.md` and `implementer.md`, with the two exact adversary commands.
- [x] `.gitignore` with every pattern the plan lists.
- [x] `docs/plan.md`: the 4-line note, then the public copy appended with `cat >>`, unchanged.
- [x] Nothing Kupo-specific outside `docs/plan.md` and this folder; no email address; only files in scope.

## Deviations from plan (and why)
- none

## Lanes run
No code lanes (`lanes: none`).
- `bash .pipeline/001-repo-and-pipeline/checks.sh`: final output below.

```text
ALL CHECKS PASSED
```

## Known gaps / doubts
- `docs/third-party.md` has a blank line between the table header and "No entries yet.", which the plan words as
  "under it". Checks do not mind.
- `.gitignore` also lists lowercase `*.pup` next to `*.PUP`, so both cases are covered.
- `.pipeline/README.md` says it is adapted from the owner's Kupo pipeline, as the plan allows. The check 2 regex does not match the word Kupo.

## Owner's checklist and results
none

## Round 2
Changes from the fix plan in `04-triage.md`:
1. `AGENTS.md:31-34`: lane table Command column set to the four exact rows.
2. `AGENTS.md:45`: Git bullet says that from 002 on the main session creates the branch and opens the pull request.
3. `.pipeline/README.md:8` (Flow step 1): branch created from the latest `main`, that commit recorded as `base_sha`.
   `.pipeline/README.md:23` (step 6): push the branch; the main session opens the pull request.
4. `.claude/agents/adversary.md:12`: plan mode step 3 names the `verdict:` and `round:` front matter.
5. `.claude/agents/implementer.md:12`: step 4 uses the "lanes: ... that agents run" wording.

Final checks output:

```text
ALL CHECKS PASSED
```
