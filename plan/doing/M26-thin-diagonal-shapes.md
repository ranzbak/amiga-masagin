# M26 Thin long shapes cost what they cover, not what their box covers

## Goal
A diagonal line has a box as large as the picture, and `resolve()` looks along each of its rows from side to side. The grid of evolution: 18 lines, 2.4 M clocks at 370.75 s, 0.9 M as a mean of the scene (cost model). All of one colour, so one pass could do them all;
or each band looks only from the first to the last cell that its edges touch, which would help the rays of turbulences, too.

## Acceptance
Simulated: at least 0.6 M less at 370.75 s, and no picture slower.

## Notes
- 2026-12-28: in work, one agent, worktree `../masagin-m26`, branch `thin`. Turbulences (8.2 pictures a second on the board, 64 % of its cost in edge rows by the cost model) belongs to it: first find out where its clocks go.
