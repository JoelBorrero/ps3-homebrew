---
round: 1
decision: fix
---
# Triage

| Finding | Severity | Decision | Reason |
|---|---|---|---|
| M1. An old `build/` of `xlat_cthreads` goes into the package | major | accept | An old program under a new version is what this ticket must prevent |
| m1. A row not committed in another worktree is not seen | minor | accept | Several worktrees are in use every day. The stash stays with the rule in `AGENTS.md` |
| m2. `GIT_DIR` makes it read another repo | minor | accept | Small, and it gives a wrong number |
| m3. The commit and the changes are read only before the build | minor | accept | Builds take minutes in folders where others work |
| m4. A setting that does nothing is called a variant | minor | accept | The owner would test the normal program under the variant's name |
| m5. Faults that the test does not notice | minor | accept | All seven, but only with cheap cases: a stand-in for `docker` and `mv`, compared SHA-256 and packages |
| m6. `TEST_JOBS` of 046 is not read | minor | accept | The emulator tests beside it would lose processors |
| Nit: four docs do not name `tools/package.sh` | nit | accept | One line each |
| Nit: "about a minute" | nit | accept | Say what it takes |
| Nit: an empty `deep/er` stays | nit | reject | Empty, and harmless |
| Nit: container and part names set before they are made | nit | accept | It must never remove what is not its own |
| Nit: the SDK volume is writable | nit | accept | Read-only, as in 046, if the build works so |

## Fix plan
1. M1: copy only `Makefile` and `source`; a case with an old `build/`, for the normal program and for the variant.
2. m1: read the table of each folder in `git worktree list --porcelain` too. A folder that is gone is skipped only when git calls it prunable; any other failure stops.
3. m2: unset git's own variables, and stop unless git's top folder is the repo.
4. m3: read commit and changes again after the build; stop when they differ.
5. m4: stop when the setting's name is not in the program's Makefile, or when its value is not one the Makefile acts on.
6. m5 and m6, then the nits. The script and the test must not grow more than these need.
7. Write this ticket's `checks.sh` in 046's form. It is run after the merge of `main`.

# Round 2

The review approved the code: no blocker or major. The rest is small and needs no new round, then one complete run with `main` merged in, 044 included.

| Finding | Severity | Decision | Reason |
|---|---|---|---|
| m7. In a container the other worktrees are skipped without a word | minor | accept | One line, and it stops a double number |
| m8. `xlat_breakout/generate.sh` copies an old `build/` | minor | defer | Older than this ticket and unlikely. Backlog |
| m9. No check hands over a program of `apps/sdlrender` by its own name | minor | accept | `sdlfiles` in place of `starfall`, in the same time |
| The four nits | nit | reject | On the safe side, or in no program |
| `ticket_after`: six chains, no signing in the plain builds | - | accept | The same checks in less time; the hand-overs still sign |
