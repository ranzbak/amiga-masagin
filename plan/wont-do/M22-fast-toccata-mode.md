# M22 The Fast mode of the Toccata instead of 16 bit stereo++

## Goal
No multiplications when AHI mixes.

## Result
- No gain, board: stallingangle 14.1 -> 14.2, sidrevival 9.8 -> 9.9, betterland 13.4 -> 13.4. It does no harm either; Paul's AHI is set to it.
- Without the ++ one side of our sound is mute. `HiFi` is slower.
