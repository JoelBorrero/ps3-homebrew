---
round: 1
decision: fix
---
# Triage

The review approves. The fixes are small, so the implementer makes them and no second review round follows; the coordinator reads the difference.

| Finding | Severity | Decision (accept/reject/defer) | Reason |
|---|---|---|---|
| m1. Unallocated `ADD` and `SUB` words are accepted | minor | accept | One line, tried by the review |
| m2. After the close, no test guards the note or the direct calls | minor | accept, both in a lane | The next port relies on them |
| m3. No test has a word beside the new masks | minor | accept | A silent wrong number is the worst fault a translator can have |
| The bad addresses of `strcspn` | nit | accept | Two lines in the test |
| `fopen` with `x` sets no `errno` | nit | defer | No game uses it; the docs say it |
| SDL's files set `errno` too | nit | accept | One sentence in the docs |
| "Read-only data" is not all that stays | nit | accept | One sentence in the docs |
| `checks.sh` compares one program twice | nit | accept | Saves 15 s |

## Fix plan (if decision = fix)
1. m1, with `0x0ee28420` and `0x2ee28420` in the list of step 3.
2. `xlat_maths/generate.sh` fails when the generated C has no direct call, or when the note is missing for a function whose address alone is taken.
3. A short list of words that `decode` must refuse, neighbours of every new mask, in a lane that runs in each complete run. Plant A, B, C, D, E and J again.
4. The accepted nits.

## Usage
- Rounds used: 1
- Notes on quota cost: one implementer and one reviewer session.
