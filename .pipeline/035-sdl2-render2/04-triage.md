---
round: 1
decision: fix
---
# 035 triage, round 1
The main session makes the fixes: they are small and each is covered by a test.
1. Major, `DrawRect(NULL)` loses a side: accepted. The rule in the plan is amended as the review suggests, with
   `sdl_units` in `sdl.c`. The unit test checks 1920x1200 and 800x600.
2. Nit, the docs on `float` division: accepted, reworded with fix 1.
3. Nit, a closing point given twice: accepted, one sentence in the docs.
4. Nit, `SetLogicalSize(-1, 0)`: accepted. A side of 0 is checked first, as in SDL. Tested.
5. Nit, an exported `SDLRENDER_PROGRAM`: accepted. `sdlrender_frames` names its program; the scope list is extended.
6. Nit, `UpdateTexture` on a target: accepted, a test is added.
