---
status: approved
ticket: 001
base_sha: a6d5275
lanes: none
round: 3
---
# 001: Repo and pipeline

Approved by the main session: the owner said to go on with ticket 001 in this session, taken as approval once the
plan review below was folded in.

## Goal
Set up this repo so every later ticket can run the pipeline described in the plan doc: agent instructions,
a `.pipeline/` folder with its templates and backlog, the `adversary` and `implementer` agents, and a public copy
of the plan doc.

Plan doc (the original, a Claude Doc that needs the owner's account): https://claude.ai/artifact/ByDhQi7gtK4ugJXEtyXbg3.
Its status board row for 001 says: "The repo has AGENTS.md, `docs/plan.md` (a copy of this doc), a `.pipeline/`
folder (README, templates, backlog) and `adversary` and `implementer` agents adapted from Kupo. Nothing
Kupo-specific is left (ClickUp, Flutter, Django, wallet), the plan template lists lanes, and the start prompt names
the repo."

## Non-goals
- No engine, translator, toolchain or build code (002, 003 and 004 do those).
- No CI workflows, scripts or Docker files.
- No licence file: the owner chooses the licence. `README.md` says there is none yet.
- No lane commands invented ahead of 002, 003 and 004: they are written as "set by 002", "set by 003", "set by 004".

## Sources to adapt (read-only)
- Kupo at commit `f7a51e9`, read with `git -C /home/user/kupo show f7a51e9:<path>`: `.pipeline/README.md`,
  `.pipeline/templates/{01-plan,02-impl-report,03-review,04-triage,summary}.md`, `.pipeline/backlog.md`,
  `.claude/agents/adversary.md`, `.claude/agents/implementer.md`, and `AGENTS.md` (structure and generic rules only).
  Keep their structure and rules; replace everything specific to Kupo (Flutter, Django, PostGIS, ClickUp, the wallet,
  legal nomenclature, coordinates, `docs/tasks.json`, the "no branches" rule, two computers).
- The plan doc's "How we work", "Test strategy" and "Decisions" (D8 to D13) hold the rules to carry over. Read them
  in the public copy, `/tmp/claude-0/s/281676590120/scratchpad/t001/plan-doc-public.md`. Never read or copy the raw
  export in the same folder: it has personal details.

## Decisions (planner)
1. **`CLAUDE.md` is one line, `@AGENTS.md`.** Claude Code loads `CLAUDE.md` and follows the import, so every
   session in this repo gets the rules. The start prompt also says to read `AGENTS.md`.
2. **This ticket goes straight to `main` with no pull request,** because the owner asked for that while the repo is
   new (D12). One branch and one pull request per ticket (D11) applies from 002 on.
3. **`docs/plan.md` is a public copy (D13):** the doc without its byline, personal details or private links. The
   copy is made outside the repo because the list of what it removes names those details. The doc's "Start here"
   says how to make it at every close.
4. **Lanes not set up yet are named but have no commands** ("set by 002/003/004").
5. **All checks are in `checks.sh` in this folder,** which is deleted with the folder at close. Two of its sources
   stay outside the repo on purpose: the public copy and the word list for personal data, which names what it
   looks for. Both exist only in this session; a missing source fails the check.

## Plan review triage
The adversary's round-1 review is in `00-plan-review.md` (PLAN_CHANGES). All ten findings are accepted.

| Finding | Severity | Change to this plan |
|---|---|---|
| F-01 start prompt not covered | major | The doc's start prompt names the repo since rev 20, so the public copy has it. AC for `docs/plan.md`; check 11. At close the main session updates the doc and refreshes `docs/plan.md` from a new export. |
| F-02 no place for owner results | major | `02-impl-report.md` template gets "Owner's checklist and results" and the status `awaiting-owner`; `03-review.md` and `summary.md` say an empty result keeps the ticket In review; AGENTS and the pipeline README say where the checklist and its results live. Check 7. |
| F-03 checks 4, 5, 6 broken | major | Every check is a command in `checks.sh`. The personal-data check covers the whole repo with a word list kept outside it. `docs/plan.md` is compared in full, not just its headings, against the public copy (source path and reason in Decisions 3 and 5). |
| F-04 ACs without checks | major | Checks 1 and 3 to 9: `test -s`, exact `CLAUDE.md`, README length, AGENTS headings and key rules, pipeline README rules, template keys and sections, agent front matter by `awk`. |
| F-05 regex misses | minor | Extended regex; `docs/plan.md` must match it on exactly 2 lines (the 001 row and Plan review F4). Check 2. |
| F-06 diff rule imprecise | minor | The adversary file gives the exact pathspecs and says close-time changes are not reviewed. Check 9. |
| F-07 Kupo rules dropped | minor | AGENTS keeps the lifecycle, the `git status` review, `pull --ff-only` and `docs(pipeline)` commits that touch only the ticket folder; the summary keeps `rounds`; the pipeline README keeps short plans. New `.gitignore`; check 13. |
| F-08 public-repo hygiene | minor | Decision 3 (D13). Check 12: word list plus any email address. The doc link is marked as needing the owner's account. |
| F-09 licence records, lane values | minor | New `docs/third-party.md`; the `lanes:` value set; README says there is no licence yet. Checks 4, 7, 8. |
| F-10 nits | nit | Pipeline README adds: agents talk only through files, a Blocked ticket gets one reason line, owner checks keep a ticket In review, 001 reaches Done through its summary on `main`, and a Close fallback without the Docs connector. |

## Acceptance criteria (testable)
The numbers in brackets are the checks in `checks.sh` that test each criterion.
- [ ] **`README.md`**, at most 15 lines: what the repo is (an original PS3 homebrew engine and kart racer, plus a
      research translator for Switch homebrew we compile ourselves); links to `AGENTS.md`, `docs/plan.md` and
      `.pipeline/README.md`; one line saying no licence has been chosen yet, so others may not reuse the code yet.
      [1, 4, 10]
- [ ] **`CLAUDE.md`** is exactly `@AGENTS.md` plus a newline. [3]
- [ ] **`AGENTS.md`** has exactly these `## ` headings, in this order: [1, 5]
  - `## Project`: the two tracks and the first game, one short paragraph each at most.
  - `## Sources of truth`: the plan doc link (needs the owner's account); `docs/plan.md` is its public copy; if they
    differ, the doc wins on the plan and the repo wins on ticket state (a summary in `.pipeline/summaries/` on
    `main` means Done, an open pull request means In review).
  - `## Invariants`: (a) no commercial game code, dumps, keys, firmware files or copied assets, and no characters,
    tracks, art or music from existing games; (b) every third-party file or library added gets a row in
    `docs/third-party.md`; (c) byte order is explicit wherever data crosses between the PS3 (big-endian) and anything
    little-endian (Switch guest memory, file formats, assets); (d) tests are deterministic (no wall clock or unseeded
    randomness decides a result); (e) never skip, disable or weaken a failing check; (f) no personal data in the repo.
  - `## Lanes`: a table of the four lanes (Host, Big-endian, PS3 emulator, Real PS3) with who runs each and its
    command ("set by 002", "set by 003" or "set by 004" for now); the names a plan's `lanes:` line uses
    (`host, big-endian, ps3-emulator, real-ps3`, or `none`); checks only a person can do are written in the plan's
    "Checks for the owner" and their results go in the report.
  - `## Git`: a one-line lifecycle (plan, implement, test, review, fix at the root); `git pull --ff-only` before
    starting; Conventional Commits; one branch and one pull request per ticket from 002 on (D11); `base_sha` is the
    `main` commit the branch starts from; push the ticket's `.pipeline/` files after each step in `docs(pipeline): ...`
    commits that touch only the ticket folder; the implementer never commits; review `git status` for build outputs,
    logs and temp files before closing; never commit secrets, keys, firmware or dumps.
  - `## Pipeline`: one paragraph pointing to `.pipeline/README.md`.
- [ ] **`.pipeline/README.md`** describes the flow (Plan, Plan review, owner approves, Implement, Code review,
      Triage, Close) and these rules, using the quoted phrases word for word: one round of plan review;
      at most "3 code rounds", then back to the owner; only "blocker" and major findings block; "file:line" plus a
      failing scenario or the finding becomes a nit; the adversary never edits code; the implementer never commits
      or goes beyond the plan; agents talk only through files in the ticket folder; the checks are the lanes; checks
      only the owner can do are listed in the plan's "Checks for the owner", their results go in the report, whose
      status is "awaiting-owner" until they are in, and the ticket stays "In review" meanwhile; a Blocked ticket gets
      one reason line; one branch and one "pull request" per ticket from 002 on; "base_sha"; push the ticket's files
      after each step in "docs(pipeline)" commits that touch only the ticket folder; closing (summary with the
      "rounds" used, delete the ticket folder, deferred findings to `backlog.md`, refresh "docs/plan.md" as a public
      copy following the doc's "Start here", one Conventional Commit, update the plan doc; a session without the
      Claude Docs connector puts the doc update in the summary and tells the owner); a ticket shows In review until
      the owner merges its pull request and the next session marks it Done; 001 has no pull request and is Done once
      its summary is on `main`; both agents on "Sonnet", a stronger model for risky work; "trivial" changes skip the
      pipeline; plans stay short. [1, 6, 10]
- [ ] **`.pipeline/templates/`** [1, 7]:
  - `01-plan.md`: front matter `status` (draft or approved), `ticket`, `base_sha`, `lanes` (listing the lane names
    above), `round`, and no `clickup_id`; sections Goal, Non-goals, Acceptance criteria, Files in scope, Steps, Edge
    cases, `## Lanes and checks` (commands per lane) and `## Checks for the owner` (a numbered list, or "none").
  - `02-impl-report.md`: status `ready-for-review` or `awaiting-owner`; each lane run with its command and real
    result; deviations from the plan; `## Owner's checklist and results` (items copied from the plan, each with a
    blank `Result:` and a place for a pasted log or a screenshot link).
  - `03-review.md`: Kupo's finding format (severity, `file:line`, failing scenario, suggested fix); the lanes run
    again with results; the verdict `APPROVE` or `CHANGES_REQUESTED`; a line saying an empty owner result keeps
    the ticket In review.
  - `04-triage.md`: Kupo's table and fix-plan sections.
  - `summary.md`: front matter with `rounds: <n> of 3`; lanes and results; the owner's checks and results, with
    the same In review rule.
- [ ] **`.pipeline/backlog.md`**: a title, one line on what goes there, and empty sections `## Deferred findings`
      and `## Open questions`. **`.pipeline/summaries/.gitkeep`** exists. [1, 8]
- [ ] **`docs/third-party.md`**: one line on what goes there, a table with the header
      `| Name | Version | Licence | Source | Files | Ticket |`, and "No entries yet." under it. [1, 8]
- [ ] **`.claude/agents/adversary.md`** and **`.claude/agents/implementer.md`**: front matter of `---`,
      `name: adversary` or `name: implementer`, a one-line `description:`, `model: sonnet`, `---`. Adapted from
      Kupo's: [1, 9]
  - The adversary's plan mode reads `AGENTS.md`, the ticket's row in `docs/plan.md` (or the plan doc) and
    `01-plan.md`, checks the plan against the real repo and writes `00-plan-review.md`. Its code mode reads the plan
    and reviews exactly `git diff <base_sha> -- . ':(exclude).pipeline/<NNN-slug>'` plus
    `git ls-files --others --exclude-standard -- . ':(exclude).pipeline/<NNN-slug>'` (changes made at close to
    `summaries/` and `backlog.md` are not reviewed), runs the plan's agent lanes itself and writes `03-review.md`.
    It attacks for this project: byte order and type sizes, behaviour that differs between the host and big-endian
    lanes, tests that pass without asserting behaviour, nondeterminism, scope creep, missing rows in
    `docs/third-party.md`, commercial content, and claims about RPCS3 or a real PS3 without evidence. It never edits.
  - The implementer reads `AGENTS.md`, `01-plan.md` and the latest fix plan in `04-triage.md`, implements exactly
    the plan, runs its agent lanes, never commits or creates branches, and writes `02-impl-report.md` with every lane
    run and its real result, plus the owner's checklist copied from the plan with blank results (status
    `awaiting-owner` when there is any).
- [ ] **`.gitignore`** ignores `build/`, `*.o`, `*.a`, `*.elf`, `*.self`, `*.sprx`, `*.prx`, `*.pkg`, `*.pup`,
      `*.PUP`, `*.nro`, `*.nso`, `*.nca`, `*.nsp`, `*.xci`, `*.iso`, `*.keys`, `*.key`, `TTY.log`, `dev_flash/`,
      `dev_hdd0/` and `.DS_Store`. [13]
- [ ] **`docs/plan.md`** is the 4-line note below followed by the public copy, byte for byte. Its start prompt has
      the line `Project repo: https://github.com/JoelBorrero/ps3-homebrew` and nothing says "none yet". [2, 11, 12]
- [ ] **Nothing Kupo-specific** outside `docs/plan.md` and this folder (saying the pipeline is adapted from Kupo's is
      fine); **no personal data or email address** anywhere; **only the files in scope** changed. [2, 12, 14]

The note, lines 1 to 3, then a blank line 4:

```markdown
> **Public copy** of the project plan. The original is a Claude Doc that needs the owner's account: https://claude.ai/artifact/ByDhQi7gtK4ugJXEtyXbg3
> It is refreshed at every ticket close and leaves out personal details. If the two differ, the doc wins on the plan and the repo wins on ticket state.
> Diagrams show here only as their captions.
```

## Files in scope
- `README.md` (rewrite), `CLAUDE.md`, `AGENTS.md`, `.gitignore` (new)
- `.pipeline/README.md`, `.pipeline/backlog.md`, `.pipeline/summaries/.gitkeep` (new)
- `.pipeline/templates/01-plan.md`, `02-impl-report.md`, `03-review.md`, `04-triage.md`, `summary.md` (new)
- `.claude/agents/adversary.md`, `.claude/agents/implementer.md` (new)
- `docs/plan.md`, `docs/third-party.md` (new)
- `.pipeline/001-repo-and-pipeline/02-impl-report.md` (the implementer's report)

## Steps
1. `README.md`, `CLAUDE.md`, `AGENTS.md`, `.gitignore`.
2. `.pipeline/README.md`, the five templates, `backlog.md`, `summaries/.gitkeep`.
3. The two agent files.
4. `docs/plan.md`: write the note's four lines, then append the public copy unchanged
   (`cat /tmp/claude-0/s/281676590120/scratchpad/t001/plan-doc-public.md >> docs/plan.md`). Then `docs/third-party.md`.
5. Run `bash .pipeline/001-repo-and-pipeline/checks.sh` until it prints `ALL CHECKS PASSED`. Write
   `02-impl-report.md` from the new template, with the full output of the last run.

## Edge cases
- Kupo's "no branches or worktrees" and "two computers" rules contradict D11 and cloud sessions: replace, don't copy.
- Kupo's templates say "Flutter" and "pytest" in several places; none of that survives.
- No names of people anywhere: call the owner "the owner". No email addresses at all; check 12 fails on any.
- Edit nothing in `docs/plan.md` after the note: check 11 compares the rest with the public copy.
- The adversary must not count the ticket's own `.pipeline/<NNN-slug>/` files as code changes.
- Do not edit `checks.sh` or this plan. If a check looks wrong, say so in the report.

## Lanes and checks
No code lanes (`lanes: none`): this ticket adds documentation only. The implementer runs
`bash .pipeline/001-repo-and-pipeline/checks.sh` and the adversary runs it again; it must end with
`ALL CHECKS PASSED`. What it checks:
1. Every file in scope exists and is not empty (`.gitkeep` only exists).
2. The Kupo regex finds nothing outside `docs/plan.md` and this folder, and exactly 2 lines in `docs/plan.md`.
3. `CLAUDE.md` is exactly `@AGENTS.md`.
4. `README.md` has at most 15 lines and mentions the licence.
5. `AGENTS.md` has the six headings and names the key rules.
6. `.pipeline/README.md` has the quoted phrases.
7. The templates have their front matter keys, sections, lane names, owner sections and verdicts, and no ClickUp.
8. `backlog.md` has its two sections; `docs/third-party.md` has its table header.
9. Both agent files have valid front matter; the adversary has the exclude pathspec.
10. Relative links in `README.md`, `AGENTS.md` and `.pipeline/README.md` resolve.
11. `docs/plan.md` from line 5 equals the public copy, line 1 is the note, the start prompt names the repo, and
    nothing says "none yet".
12. No word from the private word list and no email address anywhere in the repo, this folder included.
13. `git check-ignore` ignores sample build outputs, firmware, keys, logs, dumps and Switch binaries.
14. Only files in scope changed since `base_sha` (this folder excluded).

If a source in the scratchpad is missing, the check fails: stop and report it rather than work around it.

## Checks for the owner
None required. Optional: read `AGENTS.md` and the two agent files.
