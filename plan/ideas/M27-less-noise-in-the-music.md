# M27 Less noise in the music, by a better encoder

## Goal
The encoder looks 3 samples ahead instead of taking the nearest value. The file format and the player stay the same.

## Acceptance
Signal to noise of `masagin.snd` against the song, before and after, over the whole song and its quietest 10 s; Paul hears no fault.

## Notes
- 2026-12-28, from the Metamorphosis port (`../motamorphosis-asd-demo/tools/mkmusic.c`, about 20 lines): 23.4 to 30.7 dB in that song's quietest 10 s, 45 s to encode. Not tried on ours, nobody has listened to it.
- Paul is content with the music as it is. It needs a new `masagin.snd` on the card.
