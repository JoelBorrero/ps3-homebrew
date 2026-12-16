---
status: draft | approved
ticket: <NNN>
base_sha: <git rev-parse HEAD on main, tree clean>
lanes: <none | host, big-endian, ps3-emulator, real-ps3>
round: 1
---
# <NNN>: <Ticket title>

## Goal
<1-3 sentences>

## Non-goals
-

## Acceptance criteria (testable)
- [ ]

## Files in scope
- `path` - what changes
- tests - what tests

## Steps
1.

## Edge cases
- Byte order and type sizes, empty or null input, determinism, errors

## Lanes and checks
One command per lane in `lanes:`, with the result that counts as a pass (commands are in `AGENTS.md`).
- host:

## Checks for the owner
A numbered list of checks only a person can do (screen, sound, controllers, RPCS3, real PS3), each with what to
look for. Write "none" if there are none.
1.
