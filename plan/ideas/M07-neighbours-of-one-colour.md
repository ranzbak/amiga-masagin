# M07 Shapes of one colour that follow each other are drawn as one

## Goal
In many scenes a good part of the shapes has the same opaque colour as the one before: 32 % in scene 7, 37 % in 9, 36 % in 12, 61 % in 8 (counted). The rays of the sun are two layers of 8 shapes in 4 colours.

## Acceptance
Clocks by `budget.py`; the same pictures within the limits of `make test`.

## Notes
- 2026-12-28, counted for all pictures: drawing neighbours of one plain opaque colour in one pass saves 2 % (rows that two of them share, 307 clocks each); bellydub 9, evolution and betterland 5. Small: M26 first.
