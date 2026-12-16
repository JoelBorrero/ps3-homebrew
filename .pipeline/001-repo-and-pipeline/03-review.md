---
verdict: CHANGES_REQUESTED
round: 2
---
# Code review

Round 2. I did not rely on `checks.sh` or on the round 1 review. I compared every claim in the changed files with the
public copy of the plan doc (Roadmap, How we work, Test strategy, Decisions, Key facts) and with Kupo at f7a51e9.

## Lanes run again
- none: the plan has `lanes: none`, so there are no code lanes.
- `bash .pipeline/001-repo-and-pipeline/checks.sh`: `ALL CHECKS PASSED`. This only shows the checks agree with the files. I read the files
  against the doc myself; the results are below.
- The commands the files tell agents to run, tried by hand:
  - The two adversary diff commands work and list exactly the files in scope.
  - `git pull --ff-only` works on `main` in a fresh clone. On a new local ticket branch with no upstream it fails ("no tracking
    information"); see finding 4.
  - The relative links in `README.md`, `AGENTS.md` and `.pipeline/README.md` resolve.

## Plan conformance
- Fix-plan items from `04-triage.md`, checked against the files:
  1. Lane table (`AGENTS.md:31-34`): the four rows are exactly as written, and each now agrees with the doc. The doc
     says 003 is the emulator lane spike, 004 brings the 64-bit PowerPC compiler and QEMU, and the real-PS3 lane is
     the owner's checklist used first by 010. Done.
  2. `AGENTS.md:45`: the main session creates the branch from the latest `main` before planning (or uses the branch
     it was given) and "opens the pull request at close". Done.
  3. `.pipeline/README.md:8` (step 1) and `:23` (step 6): both say it, with the words "opens the pull request". Done.
  4. `.claude/agents/adversary.md:12`: plan mode names `verdict: PLAN_OK` or `PLAN_CHANGES` and `round: 1`. Done.
  5. `.claude/agents/implementer.md:12`: "Run every lane in the plan's `lanes:` line that agents run (see the table in
     `AGENTS.md`)". Done.
  6. `02-impl-report.md` has `round: 2` and a "Round 2" section that matches the five changes. Done.
- Nothing else changed in round 2. File times show only `AGENTS.md`, `.pipeline/README.md`, `adversary.md` and
  `implementer.md` were touched after the round 1 review. `docs/plan.md` still differs from the public copy only by
  its 4-line note.
- Out-of-scope changes: none. Every changed or new file is on the plan's file list.
- Owner's checks: none in the plan.
- Facts checked against the doc and found correct: the ticket numbers and what each does (001 to 004, 010, 020 to
  025); the lane names, who runs each lane and the "agents if 003 finds a way" clause (D9); D8 to D13 as the files
  use them (one branch and pull request per ticket from 002, 001 straight to `main`, the repo wins on ticket state,
  `docs/plan.md` as a public copy); both agents on Sonnet; 3 code rounds; one plan-review round; only blocker and
  major block; `file:line` plus a failing scenario or a nit; the implementer never commits; trivial changes skip the
  pipeline; the plan doc URL; track A and B descriptions; the 4 controllers; the owner's refresh of the doc at close.
- No personal data found in the changed files: no names of people, no email addresses. The only identity string is
  the owner's repo address inside `docs/plan.md`, which the doc itself carries.

## Findings

### [major] Close refreshes `docs/plan.md` before the plan doc is updated, so the public copy is always one close behind
- Where: `.pipeline/README.md:21-24` (Close steps in order: "Refresh `docs/plan.md` as a public copy", then "Make one
  Conventional Commit", then "Update the plan doc").
- Source: the doc's "Closing" rule says close "refreshes `docs/plan.md` from this doc and makes one Conventional
  Commit". Its "Start here" says the session updates "Where we are", the status board and the decision log before it
  ends. Its start prompt step 1 and D11 make `docs/plan.md` the fallback when the doc can't be opened, and
  `docs/plan.md`'s own note says it "is refreshed at every ticket close".
- Failing scenario: the 002 session closes by following the list in order. It copies the doc into `docs/plan.md`
  while the doc still says 002 is "Next", has no new decisions, and says "Where we are" is about 001. It commits that.
  Only then does it update the doc to "002 In review". The committed copy now shows the old board. The next session
  that cannot open the doc takes its status board from `docs/plan.md` and plans 002 again, or misses a decision made
  during 002. This repeats at every close, so the copy never matches the doc.
- Suggested fix: put "Update the plan doc" before "Refresh `docs/plan.md`" and say the refresh copies the doc as updated.
  Move the connector fallback (line 25) next to it. In the fallback case, say what to do with `docs/plan.md`
  (for example, edit it by hand from the same update).

### [minor] The refresh of `docs/plan.md` has no recipe, and the check that guarded personal data does not carry forward
- Where: `.pipeline/README.md:21` ("Refresh `docs/plan.md` as a public copy, following the doc's 'Start here'").
- Source: the doc's "Start here" says only that the copy "leaves out personal details (D13)". The 4-line note, the
  diagram captions and the escaped text in the existing `docs/plan.md` are not described anywhere. The word list that
  check 12 uses lives in the ticket 001 scratch folder, and the ticket folder is deleted at close.
- Failing scenario: the 003 session copies the doc as it sees it. It drops the 4-line note, or copies a private link or
  a personal detail the owner added to the doc since 001. Nothing flags it, because `checks.sh` is gone and the only
  rule left is "no names of people, no email addresses" in `AGENTS.md`. The leak lands in a public repo.
- Suggested fix: in the README or in `AGENTS.md`, say to start from the existing `docs/plan.md`, keep its 4-line note,
  and diff the old copy against the new one so the owner can see what was added before the commit.

### [minor] The doc and `docs/plan.md` disagree about who wins when they differ
- Where: `AGENTS.md:13` and `docs/plan.md:2`: "the doc wins on the plan and the repo wins on ticket state".
- Source: the doc's start prompt step 2 says "If the doc and the repo disagree, the repo wins", and its rules list says
  "about a ticket, the repo wins". The doc has no "doc wins on the plan" rule.
- Failing scenario: `docs/plan.md` (the copy) carries both the new note ("doc wins on the plan") and the old prompt
  ("repo wins") in one file. A session that sees the doc's roadmap differ from the repo's `AGENTS.md` follows
  whichever it read first. This did not exist before the note.
- Suggested fix: the note and `AGENTS.md:13` should repeat the doc's rule, or the owner should confirm the extra clause
  and put it in the doc.

### [minor] `git pull --ff-only` is the first rule, but it fails on a ticket branch that has no upstream
- Where: `AGENTS.md:42` ("Run `git pull --ff-only` before starting."), with `AGENTS.md:45` and `.pipeline/README.md:23`
  (create the branch, "push the branch"; neither says to set the upstream).
- Source: none. This is a command the files tell agents to run, which I ran.
- Failing scenario: a new session starts on a ticket branch that was created locally and pushed without `-u`, runs
  the first rule, and gets "There is no tracking information for the current branch". An agent may then run
  `git pull` with a merge or rebase to get past it.
- Suggested fix: say "push the branch with `-u`", or say that on a ticket branch the first rule is
  `git pull --ff-only origin <branch>`.

### [minor] "A Blocked ticket" reason goes in a different place from the doc's
- Where: `.pipeline/README.md:39` ("one reason line on the status board").
- Source: the doc's Roadmap section: "A Blocked ticket gets a one-line reason in 'Where we are'."
- Failing scenario: a session that blocks 012 writes the reason on the status board. The board is a table with no
  place for a free line, so the reason lands in the "Done when" cell or nowhere. The next session reads "Where
  we are", as the start prompt tells it, and does not see the reason.
- Suggested fix: change "on the status board" to "in 'Where we are'".

### [minor] Owner results and close do not fit together
- Where: `.pipeline/README.md:19-25` (Close deletes the ticket folder) with `AGENTS.md:38-39` and
  `.pipeline/templates/summary.md` ("An empty result keeps the ticket In review until it is in").
- Source: the doc says a ticket that needs the owner's check "stays In review until your result is in its report" and
  that Close "deletes the ticket folder". `AGENTS.md:13` says a summary on `main` means Done.
- Failing scenario: from 010 on, a ticket closes with the owner's checklist empty. The report is deleted with the
  folder, so the owner has no file to paste a screenshot into, and merging the pull request puts the summary on
  `main`, which `AGENTS.md` reads as Done. Nothing in the files says whether close waits for the owner, or which file
  holds the result.
- Suggested fix: say where owner results go after close (for example, the summary on the branch) or that Close waits
  for them. This matters from ticket 010, not for 001.

### [minor] Close for 001 has no push step, and the summary's `commit:` field cannot hold its own commit
- Where: `.pipeline/README.md:23` (push only "from 002 on") and `.pipeline/templates/summary.md:3` (`commit: <short sha>`).
- Source: D12 (001 goes straight to `main`); `AGENTS.md:13` ("a summary on `main` means Done").
- Failing scenario: (a) the 001 close session commits to `main` as the list says and, with no push step, ends; a cloud
  session's files are lost, so 001 never reaches Done. (b) The summary is part of the one close commit, so its
  `commit:` can only name the previous commit or a placeholder.
- Suggested fix: add "for 001, push to `main`", and say `commit:` is the commit before close (or the base of the
  close commit).

### [minor] Neither agent file says to bump `round:` in the report or review
- Where: `.claude/agents/implementer.md:14`, `.claude/agents/adversary.md:31`; the templates start at `round: 1`.
- Source: `04-triage.md` fix-plan item 6 had to say "set `round: 2`" by hand.
- Failing scenario: in round 2, a fresh implementer or adversary follows its own file, copies the template and leaves
  `round: 1`. Triage and the summary's `rounds: n of 3` then count wrongly, and the 3-round stop can be missed.
- Suggested fix: add "set `round:` to the current round" to both files.

### [nit] A session without the Claude Docs connector has nowhere to put the doc update
- Where: `.pipeline/README.md:25` against `.pipeline/templates/summary.md` (no section for it).
- Failing scenario: none that breaks anything; the session invents a heading.

### [nit] Triage decision words differ from the README
- Where: `.pipeline/templates/04-triage.md:3` (`decision: commit | fix | escalate`) against `.pipeline/README.md:13-16`
  ("go to Close").
- No failing scenario beyond a moment of doubt; Kupo has the same wording.

### [nit] `.gitignore` is missing PS3 licence and key files, and its `*.elf`/`*.nro` rules also hide test fixtures
- Where: `.gitignore:3-5, 13-14`.
- The invariant in `AGENTS.md` bans keys and dumps, but `*.rap`, `*.rif` and `*.edat` are not ignored. From 020 on,
  a small built ARM64 test program or libnx ELF used as a fixture would be skipped by `git add` without a message.
  Not a failing scenario for this ticket: the plan set this list.

### [nit] Long lines and odd quoting
- Where: `AGENTS.md:45` (238 characters on one line), `.pipeline/README.md:9` and `:30` (`At most "3 code rounds"`; the
  quotes only exist to satisfy a check).
- No failing scenario.

## Verdict
CHANGES_REQUESTED, for the first finding only. The round 2 fix plan itself is complete and correct, the lane table now
matches the doc, and no other claim disagrees with the doc. The one major is a step order in the Close list that every
future ticket would follow literally. The minor findings and nits do not block and may go to `backlog.md`.
