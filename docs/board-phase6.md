# What to run on the board: the whole demo (phase 6)

The demo has run in FS-UAE only, where there is no AMMX: the AMMX loops have been in the simulated core, but never in this program or on the
board. The emulator's speeds say nothing about the board.

`make dist` makes `Masagin.zip`: a drawer with the program, `masagin.dat` (the shapes), `masagin.snd` (the song) and icons. It is too large for
the serial line (3/4 of an hour), so take the SD card. It needs about 100 MB of free fast RAM; `PAULA` or `AGA` about 40.

Loading is 35 MB to read, about 30 s, and about 21 s to decode (from the simulated 114 clocks a sample). A start from the Workbench shows
its progress in a small window. Then comes the start card: any key or a mouse button goes on. With `STATS` or `TIME` there are no cards.

| | command in a Shell | takes | read off |
|---|---|---|---|
| 1 | `Masagin STATS TIME 20` | 20 s + loading | does it run at all; picture and sound right |
| 2 | `Masagin STATS TIME 20 NOAMMX` | the same | only if 1 stops or draws wrong: does the C code do better |
| 3 | `Masagin STATS` | 8 min + loading | **the table: a photo of all lines**, 16 scenes and the 8 or 9 below; sound and scene changes together at 29.5 s and 443 s |
| 4 | `Masagin STATS NOBLUR` | the same | the table again: what the blur costs |
| 5 | `Masagin STATS AGA` | the same | the table again; does the picture tear or flicker; "plain writes there" is the chip RAM's speed |
| 6 | the icon, a key at the card | 8 min + loading | the end card comes with the last note; a key leaves it |

The line below the scenes says `AMMX` or `C`, whichever ran. The last line must be "shapes left out for want of room: 0".

`FROM 200` starts at second 200. F1 shows the pictures a second. F10, Esc or a mouse button stops the demo, Ctrl-C only with the OS on.
`PAULA` plays through Paula though there is a sound card. "To the card" and "to chip RAM" are measured on one line of 8; the clock's own time is in there.

AmigaOS does not save the AMMX registers when it changes tasks. So with Picasso96 no other program that uses AMMX may run beside it.
With AGA the OS is off while the demo plays.
