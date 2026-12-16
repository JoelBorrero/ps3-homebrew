#!/usr/bin/env bash
# Checks for ticket 001 (documentation only). Run from anywhere in the repo:
#   bash .pipeline/001-repo-and-pipeline/checks.sh
# Prints one FAIL line per problem, then ALL CHECKS PASSED or CHECKS FAILED.
# Two sources live outside the repo on purpose (see 01-plan.md, F-03 and F-08): the public copy of the plan doc,
# and the word list for personal data, which names what it looks for. They exist only in the session that runs
# this ticket; a missing source is a failure, never a pass.
set -u
cd "$(git rev-parse --show-toplevel)" || exit 2
T=.pipeline/001-repo-and-pipeline
S=/tmp/claude-0/s/281676590120/scratchpad/t001
fail=0
bad() { echo "FAIL: $*"; fail=1; }

# 1. Files in scope exist and are not empty
for f in README.md CLAUDE.md AGENTS.md .gitignore docs/plan.md docs/third-party.md \
  .pipeline/README.md .pipeline/backlog.md \
  .pipeline/templates/01-plan.md .pipeline/templates/02-impl-report.md .pipeline/templates/03-review.md \
  .pipeline/templates/04-triage.md .pipeline/templates/summary.md \
  .claude/agents/adversary.md .claude/agents/implementer.md; do
  test -s "$f" || bad "missing or empty: $f"
done
test -f .pipeline/summaries/.gitkeep || bad "missing: .pipeline/summaries/.gitkeep"

# 2. No Kupo-specific words outside docs/plan.md and this ticket's folder.
#    docs/plan.md has exactly 2 such lines: the 001 row and Plan review F4, which name them on purpose.
R='clickup|flutter|django|riverpod|postgis|geodjango|celery|wallet|escrow|pytest|tasks\.json|nomenclature|lng|lat, ?lng|two computers|both computers|bogot|anfitri|mobile/|backend/|docker compose|sentry|phase1-v4|gemini|\bPRD\b|\bTST-'
hits=$(grep -rniE "$R" --exclude-dir=.git --exclude-dir=001-repo-and-pipeline . | grep -v '^\./docs/plan\.md:')
test -z "$hits" || bad "Kupo-specific words: $hits"
n=$(grep -ciE "$R" docs/plan.md 2>/dev/null)
test "$n" = 2 || bad "docs/plan.md has $n lines with Kupo-specific words, expected 2"

# 3. CLAUDE.md imports AGENTS.md and nothing else
test "$(cat CLAUDE.md 2>/dev/null)" = '@AGENTS.md' || bad "CLAUDE.md is not exactly '@AGENTS.md'"

# 4. README: short, says there is no licence yet
test "$(wc -l < README.md)" -le 15 || bad "README.md is longer than 15 lines"
grep -qi 'licen' README.md || bad "README.md says nothing about the licence"

# 5. AGENTS.md: sections and key rules
for s in 'Project' 'Sources of truth' 'Invariants' 'Lanes' 'Git' 'Pipeline'; do
  grep -qx "## $s" AGENTS.md || bad "AGENTS.md has no '## $s' heading"
done
for k in 'pull --ff-only' 'git status' 'docs/third-party.md' 'big-endian' 'Conventional Commits' 'base_sha' 'Checks for the owner'; do
  grep -qiF "$k" AGENTS.md || bad "AGENTS.md does not mention '$k'"
done

# 6. Pipeline README: key rules
for k in '3 code rounds' 'blocker' 'file:line' 'base_sha' 'docs/plan.md' 'Sonnet' 'trivial' 'Checks for the owner' \
  'awaiting-owner' 'pull request' 'docs(pipeline)' 'rounds' 'In review'; do
  grep -qiF "$k" .pipeline/README.md || bad ".pipeline/README.md does not mention '$k'"
done

# 7. Templates
for k in status ticket base_sha lanes round; do
  grep -q "^$k:" .pipeline/templates/01-plan.md || bad "01-plan template has no '$k:' line"
done
grep -q 'ps3-emulator' .pipeline/templates/01-plan.md || bad "01-plan template does not list the lane names"
grep -qli 'clickup' .pipeline/templates/*.md && bad "a template still mentions ClickUp"
grep -qx '## Lanes and checks' .pipeline/templates/01-plan.md || bad "01-plan template has no '## Lanes and checks'"
grep -qx '## Checks for the owner' .pipeline/templates/01-plan.md || bad "01-plan template has no '## Checks for the owner'"
grep -qx "## Owner's checklist and results" .pipeline/templates/02-impl-report.md || bad "02-impl-report template has no owner section"
grep -q 'awaiting-owner' .pipeline/templates/02-impl-report.md || bad "02-impl-report template has no awaiting-owner status"
grep -q '^rounds:' .pipeline/templates/summary.md || bad "summary template has no 'rounds:' line"
for f in .pipeline/templates/03-review.md .pipeline/templates/summary.md; do
  grep -qi 'owner' "$f" || bad "$f says nothing about the owner's checks"
done
grep -q 'APPROVE' .pipeline/templates/03-review.md && grep -q 'CHANGES_REQUESTED' .pipeline/templates/03-review.md \
  || bad "03-review template lacks the two verdicts"

# 8. Backlog and third-party record
grep -qx '## Deferred findings' .pipeline/backlog.md || bad "backlog has no '## Deferred findings'"
grep -qx '## Open questions' .pipeline/backlog.md || bad "backlog has no '## Open questions'"
grep -qF '| Licence |' docs/third-party.md || bad "docs/third-party.md has no Licence column"

# 9. Agent files: front matter (--- first, closing ---, name, a one-line description, model: sonnet) and the diff rule
for f in .claude/agents/adversary.md .claude/agents/implementer.md; do
  awk 'NR==1 && $0!="---" {bad=1}
       NR>1 && $0=="---" && !end {end=NR}
       NR>1 && !end && /^name: [a-z-]+$/ {n=1}
       NR>1 && !end && /^description: [^>| ]/ {d=1}
       NR>1 && !end && /^model: sonnet$/ {m=1}
       END {exit (bad || !end || !n || !d || !m)}' "$f" || bad "bad front matter in $f"
done
grep -q '^name: adversary$' .claude/agents/adversary.md || bad "adversary.md: name is not 'adversary'"
grep -q '^name: implementer$' .claude/agents/implementer.md || bad "implementer.md: name is not 'implementer'"
grep -qF ':(exclude).pipeline/' .claude/agents/adversary.md || bad "adversary.md lacks the pathspec that excludes the ticket folder"

# 10. Relative links in README.md, AGENTS.md and .pipeline/README.md resolve
for f in README.md AGENTS.md .pipeline/README.md; do
  grep -oE '\]\([^)#]+' "$f" | sed 's/^](//' | grep -vE '^(https?|mailto):' | while read -r p; do
    test -e "$(dirname "$f")/$p" || echo "FAIL: broken link in $f -> $p"
  done
done | grep . && fail=1

# 11. docs/plan.md = 4-line note + the public copy, and its start prompt names the repo
if test -f "$S/plan-doc-public.md"; then
  diff <(tail -n +5 docs/plan.md) "$S/plan-doc-public.md" > /dev/null || bad "docs/plan.md from line 5 differs from the public copy"
else
  bad "source $S/plan-doc-public.md is not in this session"
fi
head -1 docs/plan.md | grep -qi 'public copy' || bad "docs/plan.md does not start with the public-copy note"
test "$(grep -c '^Project repo: https://github.com/JoelBorrero/ps3-homebrew$' docs/plan.md)" = 1 \
  || bad "docs/plan.md start prompt does not name the repo"
grep -qi 'none yet' docs/plan.md && bad "docs/plan.md still says 'none yet'"

# 12. No personal data anywhere in the repo
if test -f "$S/private-words.txt"; then
  hits=$(grep -rniEf "$S/private-words.txt" --exclude-dir=.git .)
  test -z "$hits" || bad "personal data: $hits"
else
  bad "word list $S/private-words.txt is not in this session"
fi
hits=$(grep -rnE '[A-Za-z0-9._%+-]+@[A-Za-z0-9.-]+\.[a-z]{2,}' --exclude-dir=.git .)
test -z "$hits" || bad "email address: $hits"

# 13. .gitignore keeps build outputs, logs, firmware, keys and dumps out
for p in build/x.o a.o a.elf a.self a.pkg a.sprx PS3UPDAT.PUP prod.keys title.keys TTY.log game.iso app.nro app.nso; do
  git check-ignore -q "$p" || bad ".gitignore does not ignore $p"
done

# 14. Only files in scope changed (this ticket's folder excluded)
allowed='^(README\.md|CLAUDE\.md|AGENTS\.md|\.gitignore|docs/plan\.md|docs/third-party\.md|\.pipeline/README\.md|\.pipeline/backlog\.md|\.pipeline/summaries/\.gitkeep|\.pipeline/templates/(01-plan|02-impl-report|03-review|04-triage|summary)\.md|\.claude/agents/(adversary|implementer)\.md)$'
changed=$( { git diff --name-only a6d5275 -- . ":(exclude)$T"; git ls-files --others --exclude-standard -- . ":(exclude)$T"; } | sort -u)
out=$(printf '%s\n' "$changed" | grep -vE "$allowed" | grep .)
test -z "$out" || bad "files outside scope: $out"

# 15. The lane table names the ticket that sets up each lane (added in triage round 1, finding M-1).
#     Source: the plan doc's roadmap (003 is the emulator lane spike; 004 brings 64-bit PowerPC GCC and QEMU)
#     and its Test strategy (the owner runs the real-PS3 lane from a checklist; it first applies to 010).
grep -qxF '| Host | `host` | Agents, Linux x86-64 | set by the first ticket that adds code (010 or 020) |' AGENTS.md \
  || bad "AGENTS.md: Host lane row"
grep -qxF '| Big-endian | `big-endian` | Agents: 64-bit PowerPC GCC and QEMU user mode | set by 004 |' AGENTS.md \
  || bad "AGENTS.md: Big-endian lane row"
grep -qxF '| PS3 emulator | `ps3-emulator` | The owner, in RPCS3 (agents if 003 finds a way) | set by 003 |' AGENTS.md \
  || bad "AGENTS.md: PS3 emulator lane row"
grep -qxF '| Real PS3 | `real-ps3` | The owner, on a PS3 running HEN | a checklist in each plan, first in 010 |' AGENTS.md \
  || bad "AGENTS.md: Real PS3 lane row"

# 16. Who creates the branch and opens the pull request, the plan-review verdict line, the implementer's lanes
#     (added in triage round 1, findings A-1, A-2 and A-3)
grep -qF 'opens the pull request' AGENTS.md || bad "AGENTS.md does not say who opens the pull request"
grep -qF 'opens the pull request' .pipeline/README.md || bad ".pipeline/README.md does not say who opens the pull request"
grep -qF 'verdict: PLAN_OK' .claude/agents/adversary.md && grep -qF 'verdict: PLAN_CHANGES' .claude/agents/adversary.md \
  || bad "adversary.md: plan mode has no verdict front matter"
grep -qF 'that agents run' .claude/agents/implementer.md || bad "implementer.md: lanes wording not fixed"

# 17. Round-3 fixes (triage round 2): close order and recipe, push -u, Blocked reason, who wins, round:, templates,
#     PS3 licence files, line lengths
awk '/^6\. \*\*Close\*\*/ {c=1}
     c && /Update the plan doc/ && !u {u=NR}
     c && /Refresh `docs\/plan\.md`/ && !r {r=NR}
     END {exit !(u && r && u < r)}' .pipeline/README.md \
  || bad ".pipeline/README.md: Close does not update the plan doc before refreshing docs/plan.md"
grep -qF 'git diff docs/plan.md' .pipeline/README.md || bad ".pipeline/README.md: the refresh does not say to read the diff"
grep -qF 'Make one Conventional Commit and push it.' .pipeline/README.md || bad ".pipeline/README.md: Close has no push"
grep -qF 'git push -u origin <branch>' AGENTS.md || bad "AGENTS.md does not say to push the branch with -u"
grep -qF 'one reason line in "Where we are"' .pipeline/README.md || bad ".pipeline/README.md: Blocked reason not in Where we are"
grep -qiF 'doc wins on the plan' AGENTS.md docs/plan.md && bad "'the doc wins on the plan' is still there"
grep -qF 'If the doc and the repo disagree about a ticket, the repo wins' AGENTS.md \
  || bad "AGENTS.md: the who-wins rule is not the doc's"
sed -n 2p docs/plan.md | grep -qF 'if the doc and the repo disagree about a ticket, the repo wins' \
  || bad "docs/plan.md note: the who-wins rule is not the doc's"
for f in .claude/agents/implementer.md .claude/agents/adversary.md; do
  grep -qF 'Set `round:`' "$f" || bad "$f does not say to set round:"
done
grep -q '^commit:' .pipeline/templates/summary.md && bad "summary template still has commit:"
grep -qx '## Plan doc update' .pipeline/templates/summary.md || bad "summary template has no '## Plan doc update'"
grep -qxF 'decision: close | fix | escalate' .pipeline/templates/04-triage.md || bad "triage template decision values"
for p in a.rap a.rif a.edat; do git check-ignore -q "$p" || bad ".gitignore does not ignore $p"; done
grep -qF '"3 code rounds"' .pipeline/README.md && bad ".pipeline/README.md still quotes 3 code rounds"
long=$(awk 'length > 120 {print FILENAME ":" FNR}' AGENTS.md README.md .pipeline/README.md .pipeline/templates/*.md)
test -z "$long" || bad "lines over 120 characters: $long"

if test "$fail" = 0; then echo "ALL CHECKS PASSED"; else echo "CHECKS FAILED"; exit 1; fi
