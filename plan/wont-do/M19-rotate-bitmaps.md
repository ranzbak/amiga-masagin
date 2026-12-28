# M19 Draw a shape once and rotate the bitmap (the rays of the sun)

## Goal
Paul's idea: cheaper than drawing it again.

## Result
- No gain: the two layers cover the whole screen and turn against each other, so each pixel would be read from memory and put together again, while drawing only pays for edges and writes plain runs. M07 is the better way for the rays.
