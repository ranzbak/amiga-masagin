# M06 Leave out shapes that change no pixel

## Goal
The demo is the same each time, so the bake can note when each shape is hidden. 26 % of the shapes change no pixel, with 22 % of the points and 8 % of the edge rows (measured on the PC, 235 pictures, one each 2 s, no blur). Estimate: 12 % less drawing, about 1 picture a second; aurevoir and alienvisit 30 %, mysticdub 20 %, evolution 15 %, turbulences 0.

## Acceptance
The same pictures to the last bit at any time t, with and without blur, at 640x360 and 320x180. At least 8 % fewer clocks over the demo by `budget.py`, else `wont-do/`.

## Notes
- Needs M01 and M02: measure again after the merge, the gains overlap.
- One picture each 2 s is not enough to bake from: look at every moment, and leave a margin.
- 2026-12-28: in work, one agent, worktree `../masagin-m06`, branch `hidden`.
