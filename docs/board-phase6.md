# What to run on the board: the machine layer (phase 6)

No scenes yet: slanted bars of flat colours over black and white, with the real song. Nothing here has run on the board.
The emulator's speeds say nothing about it.

`make dist` makes `Masagin.zip` (the program and `masagin.snd`, 18 MB packed). Over the serial line that takes about 30 minutes, so
the SD card is the better way. Unpack it, open a Shell in the drawer, then:

| | command | takes | read off |
|---|---|---|---|
| 1 | `Masagin STATS TIME 20` | 20 s + loading | sound through the Toccata, left and right right, no cracks; the last 7 lines |
| 2 | `Masagin STATS TIME 20 FULL` | the same | "to the card": the time when every pixel changes |
| 3 | `Masagin STATS TIME 20 AGA` | the same | "to chip RAM", and "plain writes there": the first figure of the chip RAM's write speed |
| 4 | `Masagin STATS TIME 20 PAULA` | the same | sound from Paula; "its timer against the E clock": within some tens of ticks |
| 5 | `Masagin STATS AGA` | 8 minutes | no cracks up to the end, then back to the Workbench by itself |

Loading is about 20 s to read and about 21 s to decode (from the simulated 114 clocks a sample); the second last lines give both.
F1 shows the pictures a second. F10, Esc or a mouse button stops it, with AGA as well; Ctrl-C only while the OS is on.
"To the card" and "to chip RAM" are measured on one line of 8; the clock's own time is in there.
