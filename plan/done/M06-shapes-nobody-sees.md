# M06 Leave out shapes that change no pixel

## Goal
The demo is the same each time, so the bake can note when each shape is hidden. 26 % of the shapes change no pixel, with 22 % of the points and 8 % of the edge rows (measured on the PC, 235 pictures, one each 2 s, no blur). Estimate: 12 % less drawing, about 1 picture a second; aurevoir and alienvisit 30 %, mysticdub 20 %, evolution 15 %, turbulences 0.

## Acceptance
The same pictures to the last bit at any time t, with and without blur, at 640x360 and 320x180. At least 8 % fewer clocks over the demo by `budget.py`, else `wont-do/`.

## Notes
- Needs M01 and M02: measure again after the merge, the gains overlap.
- One picture each 2 s is not enough to bake from: look at every moment, and leave a margin.
- 2026-12-28: in work, one agent, worktree `../masagin-m06`, branch `hidden`.
- 2026-12-28: at 63.75 to 65.75 s five gradients as large as the picture (MULTIPLY, entities 154 to 161) take 14.7 M clocks and change no pixel at 64.75 and 65.75 s (compared on the PC).
- 2026-12-28, main c0962ef measured again, by the clocks of `budget.py`: 14.6 % is the most there is (every mesh that can go and no pixel changes, tried one by
  one in 473 pictures).
- Built: `tools/hide.c`, a step after the bake, writes into each key what nobody sees until the next. The player leaves it out, and by itself what lies between
  two sample lines. `masagin.dat` is 'MSG3' now and 569 KB larger. The bake writes `build/baked.dat`: the old `masagin.dat` with the new magic is the same file.
- By the costs 8.2 % fewer clocks over the demo at 640x360 (5.57 to 5.11 M a picture, 15.4 to 16.4 pictures a second), 10.1 % at 320x180. Scenes: `docs/bench.md`.
  Simulated: 73.75 s 23.3 %, 309.25 s 20.6 %, 406.75 s 5.6 % fewer. Not measured on the board.
- The same to the last bit, on the PC: with and without in 479,000 pictures at both sizes, blur on and off (195,000 at random times, both sides of every key, both sides of the
  records: of all at 320x180 with blur, of a fourth in the other three),
  and against the player and the data of c0962ef in 18,000. A first version was wrong in 112 pictures in keys of 0.26 ms, found by the times at the keys.
- Left: a key part in which the number of sample lines changes draws everything, 64.75 s with 22 M clocks; so do pictures light enough for blur.
- It depends on ROWS4, ROWS2 and BUDGET of the player: whoever changes them runs `tools/hide.c` again. `make test` tells.
- 2026-12-28, merged: `make test` and `make test-machine` pass on main.

## Result
Done with 2ce0dad: 8.2 % fewer clocks over the demo by the costs, just over the 8 % asked. Not measured on the board.
