Waits for the Maggie unit on the board (repository of the core, `plan/maggie/`, M07 and M08), and for Paul's word on an invert mode.

# M28 Shapes that keep their form go through Maggie 3D

## Goal
A shape that is only moved, turned, scaled or tilted is drawn once, by the bake, as a texture. Maggie puts it on the picture: no points, no edges, no cells.
Soft edges need no alpha: first multiply by the texture's inverse (white outside, so nothing changes there), then add the texture times the colour. Added shapes (stars, glows) take one pass.

## Acceptance
On the board, against the same program without Maggie: evolution at least 17 pictures a second, alienvisit at least 23, no scene slower. The program without it stays, for machines that have none.

## Notes
- 2026-12-29, counted on the PC over the whole demo, 946 pictures without blur, branch `gems` c4ed0c1, clocks by `budget.py`, times 1.34 for the board, copy as measured on p9s1. **All pictures a second are estimates.**
  Assumed for Maggie: 1,500 clocks to set up a shape, 100 a span, 70 more for each 16 pixels where it is tilted, 4 a pixel in the unit; slow: 2,500, 170, 70, 5.5. Shapes up to 2,048 pixels, a texture of 1,024.
  A shape goes to Maggie only if that is cheaper and no shape of the CPU lies over it, for Maggie draws on the card, after the copy.

| scene | gems, no Maggie | Maggie (slow) | and an invert mode, large shapes in tiles (slow) |
|---|---|---|---|
| flutepart | 27.7 | 31.4 (30.4) | |
| bellydub | 24.9 | 31.7 (30.1) | |
| mysticdub | 12.5 | 14.7 (14.5) | 14.8 (14.5) |
| stallingangle | 25.6 | 25.9 (25.8) | 28.1 (27.4) |
| sidrevival | 15.8 | 16.1 (15.9) | |
| betterland | 23.1 | 25.2 (24.7) | |
| sugarfairy | 18.3 | 21.0 (20.5) | |
| itsallright | 39.3 | 41.7 (41.0) | |
| eternalhappiness | 14.1 | 14.9 (14.5) | |
| turbulences | 8.3 | 8.3 (8.3) | 24.0 (16.0) |
| aurevoir | 16.6 | 16.9 (16.8) | |
| readysteadygo | 16.7 | 16.8 (16.8) | |
| evolution | 13.3 | 20.4 (18.6) | |
| alienvisit | 19.8 | 26.2 (25.3) | |
| showdown | 9.4 | 11.8 (11.0) | |
| mean of these | 19.0 | 21.5 (20.9) | 22.7 (21.6) |

- What stays with the CPU: masks (half of sidrevival and readysteadygo), shapes that grow, shapes under one of those, subtract and invert. A soft shape over all of the picture costs the unit 1.8 M clocks
  for its two passes, as much as the CPU takes for it: that is why mysticdub gains little.
- turbulences: one mesh, the rays, takes 90 % of the clocks, once added and once inverted. Maggie has copy, add and multiply only. The value 11 of TEXMODE bits 7-6 is free (the library never writes it).
  The rays all meet in one point, so one texture could do for every size; the moire in the middle would look different. Neither was tried.
- Soft edges in two passes, checked with the core's model of the unit (its blend and filter rules are guesses until a real V4 is measured): outside the shape 0 of 23,828 pixels change, inside at most 6 of 255 off,
  at the edge 9 of 255 on average. A shape that fades needs a texture for each step of its alpha.
- Not counted: bandwidth that the CPU and the unit take from each other, the size of the textures, blur, M26. Programs of the count: `~/.cache/masagin/maggie/`.
