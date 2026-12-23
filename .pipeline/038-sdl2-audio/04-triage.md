---
round: 1
decision: close
---
# Triage

The review approved in round 1: no blocker or major. All three findings were fixed by the main session, with no new round.

1. [minor] A close never returned if the host stopped wanting frames: accepted. It gives up after 100 asks in a row for 0
   frames (1 s). In the rules and the unit test.
2. [minor] `SDL_Delay` with a device open runs long by its services' time: accepted. In the documented deviations, and in the
   backlog until it can be measured on a PS3.
3. [nit] Two rules the unit test did not pin: accepted. A paused `AUDIO_U8` device and a mix product that wraps.
