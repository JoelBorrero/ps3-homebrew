# Backlog

Findings deferred at ticket close, and questions for later tickets. Add the ticket id to each entry.

## Deferred findings
- 001: `.pipeline/README.md` step 1 should say to push the new branch with `git push -u origin <branch>` right
  away, so a plain `git push` of the plan files works. `AGENTS.md` already says it. Fix when 002 starts.
- 001: `.gitignore` ignores `*.elf` and `*.nro`, which would also hide built test fixtures. Add an exception for
  the fixtures folder when 020 adds the first one.

## Open questions
- 001: where do the owner's check results go once a ticket closes? Close deletes the report that holds them, and a
  summary on `main` means Done. Decide with the owner before 010, the first ticket with checks for the owner.
