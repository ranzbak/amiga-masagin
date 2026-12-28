# M08 The card's blitter fills runs of one colour

## Goal
Of the blocks of 8 pixels, 78 % have one colour, 49 % are copied to the card, and more than half of those have one colour too (measured on the PC). The copy takes 18.8 ms; all of a picture by plain writes would be 12.6.

## Acceptance
A test program on the board first: how small may a fill be before the start of the blitter costs more than it saves.
