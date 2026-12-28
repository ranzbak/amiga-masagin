# M15 The Toccata is fed with less work

## Goal
Through AHI it takes **11.9 % of the processor** (board, `docs/board.md`): about 300 clocks for each stereo sample. All times of a picture are 1.14 times as long for it. Without, 14.3 pictures a second would be about 16 (estimate).
The writes to the card, two words a sample over the chip bus, should be about 80 of these 300 clocks (estimate from the 5.8 MB/s of chip RAM). Where the rest goes is not known.

Ways, from small to large:
1. The driver's own setting `ENV:AHItoccataNoTask`: no task switch for each of the 345 interrupts a second. Nothing to build, a board run tells.
2. The demo feeds the card itself, without AHI: at best about 3 % (estimate). AHI must be off the card meanwhile, with a clean exit.
3. The core's Toccata (`rtl/openaars/toccata/` of the core's repository) reads its samples from memory by itself: 0 %, for all programs that have a driver for it. A change to the core: Paul decides.
`PAULA` costs 0.0 % today, at 22 kHz and 8 bits.

## Acceptance
`the sound takes` of `STATS` at most 5 % on the board, and the sound as before.
