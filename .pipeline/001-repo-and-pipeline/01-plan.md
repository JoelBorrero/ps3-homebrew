---
status: draft
ticket: 001
base_sha: a6d5275
lanes: none (documentation only; see "Checks")
round: 1
---
# 001: Repo and pipeline

## Goal
Set up this repo so every later ticket can run the pipeline described in the plan doc: agent instructions,
a `.pipeline/` folder with its templates and backlog, the `adversary` and `implementer` agents, and a copy of the
plan doc.

Plan doc (the original, a Claude Doc): https://claude.ai/artifact/ByDhQi7gtK4ugJXEtyXbg3. Its status board row
for 001 says: "The repo has AGENTS.md, `docs/plan.md` (a copy of this doc), a `.pipeline/` folder (README,
templates, backlog) and `adversary` and `implementer` agents adapted from Kupo. Nothing Kupo-specific is left
(ClickUp, Flutter, Django, wallet), the plan template lists lanes, and the start prompt names the repo."

## Non-goals
- No engine, translator, toolchain or build code (002, 003 and 004 do those).
- No CI workflows, scripts or Docker files.
- No licence file: the owner chooses the licence (added to the doc's "Needed from you" at close).
- No lane commands invented ahead of 002, 003 and 004: they are written as "set by 002/003/004".

## Sources to adapt (read-only)
Kupo at commit `f7a51e9`, read with `git -C /home/user/kupo show f7a51e9:<path>`:
`.pipeline/README.md`, `.pipeline/templates/{01-plan,02-impl-report,03-review,04-triage,summary}.md`,
`.claude/agents/adversary.md`, `.claude/agents/implementer.md`, and `AGENTS.md` (structure only).
Keep their structure and rules; replace everything specific to Kupo (Flutter, Django, PostGIS, ClickUp, the wallet,
legal nomenclature, `[lng, lat]`, `docs/tasks.json`, the "no branches" rule, two computers).

The project rules to carry over are in the plan doc's "How we work", "Test strategy" and "Decisions" (D8 to D11).
A Markdown export of the doc is at `/tmp/claude-0/s/281676590120/scratchpad/t001/plan-doc-export.md`.

## Decisions (planner)
1. **`CLAUDE.md` is one line, `@AGENTS.md`.** Claude Code loads `CLAUDE.md` automatically and follows the import,
   so every session in this repo gets the rules without being told. Kupo has no `CLAUDE.md`; its start prompt says
   "read AGENTS.md" instead, and ours keeps saying it too.
2. **This ticket goes straight to `main` with no pull request,** because the owner asked for that while the repo is
   new. D11 (one branch and one pull request per ticket) applies from 002 on.
3. **`docs/plan.md` has no byline.** The repo is public, so it carries no personal names. It starts with a short
   note saying it is a copy, linking the original, and saying it is refreshed at every ticket close.
4. **Lanes not set up yet are named but have no commands** ("set by 002", "set by 003", "set by 004").

## Acceptance criteria (testable)
- [ ] **`README.md`** says in at most 15 lines what the repo is (an original PS3 homebrew engine and kart racer, plus
      a research translator for Switch homebrew we compile ourselves) and links `AGENTS.md`, `docs/plan.md` and
      `.pipeline/README.md`.
- [ ] **`CLAUDE.md`** contains exactly `@AGENTS.md` (plus a trailing newline).
- [ ] **`AGENTS.md`** has these sections:
  - *Project*: the two tracks and the first game, one paragraph each at most.
  - *Sources of truth*: the plan doc link; `docs/plan.md` as the copy; "the repo wins on ticket state" (a summary
    in `.pipeline/summaries/` on `main` means Done, an open pull request means In review).
  - *Invariants*: (a) no commercial game code, dumps, keys, firmware files or copied assets, and no characters,
    tracks, art or music from existing games; (b) every third-party file or library added records its licence;
    (c) byte order is explicit wherever data crosses between the PS3 (big-endian) and anything little-endian
    (Switch guest memory, file formats, assets); (d) tests are deterministic (no wall clock or unseeded randomness
    deciding a result); (e) never skip, disable or weaken a failing check; (f) no personal data in the repo.
  - *Lanes*: a table with Host, Big-endian, PS3 emulator and Real PS3: who runs each and its command, where the
    commands are "set by 002/003/004" for now, plus the rule that checks only a person can do go to the owner
    as a checklist in the ticket's plan.
  - *Git*: Conventional Commits; one branch and one pull request per ticket from 002 on (D11); `base_sha` is the
    `main` commit the branch starts from; push the ticket's `.pipeline/` files after each step; the implementer
    never commits; never commit secrets.
  - *Pipeline*: one paragraph pointing to `.pipeline/README.md`.
- [ ] **`.pipeline/README.md`** describes the flow (Plan, Plan review, owner approves, Implement, Code review,
      Triage, Close) and every rule in the doc's "How we work", including: one round of plan review; at most 3
      code rounds, then back to the owner; only blocker and major findings block; `file:line` plus a failing
      scenario or it becomes a nit; the adversary never edits code; the implementer never commits or goes beyond
      the plan; the checks are the lanes; checks only a person can do go to the owner as a checklist and the
      ticket stays In review until the result is in its report; one branch and one pull request per ticket;
      `base_sha`; push `.pipeline/` files after each step; closing (summary, delete the ticket folder, deferred
      findings to `backlog.md`, refresh `docs/plan.md`, one Conventional Commit, update the plan doc); Sonnet for
      both agents and a stronger model for risky work; trivial changes skip the pipeline.
- [ ] **`.pipeline/templates/`** has `01-plan.md`, `02-impl-report.md`, `03-review.md`, `04-triage.md` and
      `summary.md`:
  - `01-plan.md` front matter: `status`, `ticket`, `base_sha`, `lanes`, `round` (no `clickup_id`); sections Goal,
    Non-goals, Acceptance criteria, Files in scope, Steps, Edge cases, **Lanes and checks** (commands per lane),
    **Checks for the owner** (a numbered checklist, or "none").
  - `02-impl-report.md`, `03-review.md` and `summary.md` list each lane run and its result instead of Flutter or
    pytest commands; `03-review.md` keeps the finding format (severity, `file:line`, failing scenario,
    suggested fix) and the verdict `APPROVE` or `CHANGES_REQUESTED`.
  - `04-triage.md` keeps Kupo's table and fix-plan sections.
- [ ] **`.pipeline/backlog.md`** exists with a title, one line on what goes there, and empty sections "Deferred
      findings" and "Open questions". **`.pipeline/summaries/.gitkeep`** exists.
- [ ] **`.claude/agents/adversary.md`** and **`.claude/agents/implementer.md`** exist, each with YAML front matter
      (`name`, `description`, `model: sonnet`). Adapted to this project:
  - The adversary's plan mode reads `AGENTS.md`, the ticket's row in `docs/plan.md` (or the plan doc), and
    `01-plan.md`, and checks the plan against the real repo; its code mode reads the plan, reviews
    `git diff <base_sha>` plus untracked files (excluding the ticket's own `.pipeline/` folder), runs the
    plan's agent lanes itself, and attacks for this project: byte order and type sizes, behaviour that differs
    between the host and big-endian lanes, tests that pass without asserting behaviour, nondeterminism, scope
    creep, missing licence records, commercial content, and claims about RPCS3 or a real PS3 without evidence.
  - The implementer reads `AGENTS.md` and `01-plan.md` (plus the latest fix plan in `04-triage.md`), implements
    exactly the plan, runs its agent lanes, does not commit or create branches, and writes `02-impl-report.md`
    listing every lane run with real results and the owner's checklist untouched for the owner to fill in.
- [ ] **`docs/plan.md`** is the export above with a two-line note at the top (copy of the linked doc, refreshed at
      every ticket close; if they differ, the doc wins on the plan and the repo wins on ticket state). It has no
      byline and no personal names.
- [ ] **Nothing Kupo-specific is left**: the check in "Lanes and checks" finds nothing. Mentioning that the pipeline
      is adapted from Kupo's is allowed.

## Files in scope
- `README.md` (rewrite), `CLAUDE.md` (new), `AGENTS.md` (new)
- `.pipeline/README.md`, `.pipeline/backlog.md`, `.pipeline/summaries/.gitkeep` (new)
- `.pipeline/templates/01-plan.md`, `02-impl-report.md`, `03-review.md`, `04-triage.md`, `summary.md` (new)
- `.claude/agents/adversary.md`, `.claude/agents/implementer.md` (new)
- `docs/plan.md` (new)
- `.pipeline/001-repo-and-pipeline/02-impl-report.md` (the implementer's report)

## Steps
1. `README.md`, `CLAUDE.md`, `AGENTS.md`.
2. `.pipeline/README.md`, the five templates, `backlog.md`, `summaries/.gitkeep`.
3. The two agent files.
4. `docs/plan.md` from the export.
5. Run the checks below and write `02-impl-report.md`.

## Edge cases
- Kupo's "no branches or worktrees" and "two computers" rules contradict D11 and cloud sessions: replace, don't copy.
- Kupo's templates say "Flutter" and "pytest" in several places; none of that survives.
- The adversary must not count the ticket's own `.pipeline/<NNN-slug>/` files as code changes.
- `docs/plan.md` must keep the doc's section order and tables intact (it is a fallback for sessions without the
  Claude Docs connector).

## Lanes and checks
No code lanes: this ticket adds documentation only. The implementer runs these, and the adversary runs them again:
1. Every file in "Files in scope" exists: `for f in README.md CLAUDE.md AGENTS.md .pipeline/README.md .pipeline/backlog.md .pipeline/summaries/.gitkeep .pipeline/templates/01-plan.md .pipeline/templates/02-impl-report.md .pipeline/templates/03-review.md .pipeline/templates/04-triage.md .pipeline/templates/summary.md .claude/agents/adversary.md .claude/agents/implementer.md docs/plan.md; do test -f "$f" || echo "MISSING $f"; done` prints nothing.
2. Kupo-specific words: `grep -rniE 'clickup|flutter|django|riverpod|postgis|geodjango|celery|wallet|escrow|pytest|tasks\.json|nomenclature|lng, ?lat|two computers' --exclude-dir=.git --exclude-dir=001-repo-and-pipeline --exclude=plan.md .` prints nothing.
3. Agent front matter: `head -5 .claude/agents/adversary.md .claude/agents/implementer.md` shows `---`, `name:`, `description:` and `model: sonnet` in each.
4. Relative links resolve: every `](path)` link in `README.md`, `AGENTS.md` and `.pipeline/README.md` that is not a URL points to an existing file.
5. `docs/plan.md` keeps the doc's sections: `diff <(grep '^## ' /tmp/claude-0/s/281676590120/scratchpad/t001/plan-doc-export.md) <(grep '^## ' docs/plan.md)` prints nothing.
6. No personal data: `grep -rniE '@gmail|@[a-z0-9-]+\.(com|org)' --exclude-dir=.git . ` finds nothing except `noreply` addresses, if any.

## Checks for the owner
None required. Optional: read `AGENTS.md` and the two agent files.
