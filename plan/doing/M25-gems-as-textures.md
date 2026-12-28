# M25 A gem is one outline with a texture, not 42 to 55 facets

## Goal
Evolution (7.6 pictures a second on the board, drawing 111 ms): six gems, each the same 42 to 55 facets with a colour ramp, turned by 60 degrees: 253 shapes and 3.1 M of 9.3 M clocks a picture (cost model, mean of the scene). They cover 38,000 pixels with their boxes.
Draw the gem once into a small texture when it first comes, then each of the six as one outline filled from it, turned: outline as smooth as now, inside a step in x and y a pixel. At 12 clocks a pixel about 0.6 M: 2.4 M less (estimate).

## Acceptance
At least 1.8 M clocks a picture less in evolution by simulation. Paul looks at the picture: the edges between the facets become a little softer or rougher.

## Notes
- The six gold stars around them (92 shapes, additive ramps) take 2.6 M more. The same way, or the half of the picture turned by 180 degrees (gem 4 is gem 1 read backwards), only after this one works.
- The texture must stay small: the data cache is 16 KB, a miss 139 clocks for 32 pixels, and a turned texture is read across its rows.
- 2026-12-28: in work, one agent, worktree `../masagin-m25`, branch `gems`. Trial on a branch; merged only after Paul has compared the pictures.
