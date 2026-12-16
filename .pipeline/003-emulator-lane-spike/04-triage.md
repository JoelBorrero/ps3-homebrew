---
round: 1
decision: close
---
# Triage

| Finding | Severity | Decision (accept/reject/defer) | Reason |
|---|---|---|---|
| TTY end marker glued to the last line | major | accept | A correct test without a final newline fails; the fix is small |
| A failed `mktemp` writes into `/config` and `/cache` | minor | accept | It wrote outside any run folder during the review; one line to fix |
| `seconds` of `0` disables the timeout | minor | accept | One line |
| Exit codes collide with RPCS3's | minor | accept | The lane should read the result line, not the code |
| Default test folder relative to the current directory | minor | accept | One line |
| SIGTERM leaves RPCS3 running; concurrent setups nest | minor | defer | Needs care with process groups; no lane run hits it. Backlog |
| Folder names with a space fail in `make` | nit | defer | A PSL1GHT `make` limit; the lane should say so. Backlog |
| Two claims in `docs/rpcs3.md` without evidence | nit | accept | Back them with observed output or remove them |
| Lenient final-newline comparison | nit | accept | Covered by the marker fix: compare exactly what the guest wrote, with the newline rule written down |

## Fix plan (if decision = fix)
1. `tools/rpcs3-run.sh`: after printing `TTY.log`, print a newline first when the log is not empty and does not end in
   one, so the end marker is always on its own line. Document that a guest line equal to a marker is not supported,
   and have the lane take the TTY as the lines between the first `--- TTY ---` and the last `--- end TTY ---`.
2. `tools/rpcs3-run.sh`: stop with exit 2 when `mktemp` fails; refuse `seconds` below 1.
3. `tools/ps3-emulator-lane.sh`: decide `timeout`, `firmware` and `exit <n>` from `rpcs3-run.sh`'s last line, not
   its exit code; default `PS3_TESTS_DIR` to `tests/ps3-emulator` under the repo (from the script's own folder).
4. `docs/rpcs3.md`: back the `.fake.self` and LLVM claims with what was observed (for example the
   `PPU: LLVM: Compiled module` line in `RPCS3.log`), or remove them. Note the final-newline rule.
5. Rerun `checks.sh` and the reviewer's probes (no final newline, a guest line equal to a marker, `seconds` 0).

## Usage
- Rounds used: 1
- Notes on quota cost: one implementer round of small fixes.
- Not acted on: the reviewer asked the main session to delete `/config/rpcs3/config.yml`, which a safety check had
  stopped it from deleting; that is left for the owner to decide.

## Round 2
- The implementer applied the fix plan; `checks.sh` ends `ALL CHECKS PASSED` (rerun by the main session too).
- The main session read the round 2 diff instead of a second review round (small, targeted fixes), and made one
  cosmetic change: the lane's default test folder is now resolved with `pwd -P`, so `PASS` lines show a clean path.
- Decision: close.
