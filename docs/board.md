# Runs on the board

All on 2026-12-28, core image p8a (AP68080 at 113.44 MHz), AMMX, by Paul, read from photos of `Masagin STATS`. Pictures a second / drawing, ms / copying, ms.

| run | 1 | 2 | 3 |
|---|---|---|---|
| program, bytes | 99384 | 120824 | 120824 |
| commit | before a0ff4ea | a0ff4ea | a0ff4ea |
| screen | RTG 640x360 | RTG 640x360 | AGA 320x180 |
| sound | Toccata 16 bit stereo++ | the same | Paula, OS off |
| blur, budget | yes, older rule | 5.5 M | 5.5 M |
| **whole demo** | **11.3** / 69.2 / 18.3 | **14.3** / 50.5 / 18.8 | **18.0** / 31.8 / 23.7 |
| plain writes, MB/s | 36.7 | 36.7 | 5.8 |
| sound read, decoded, s | 40.3, 20.5 | 40.4, 20.4 | 35.7, 26.1 |
| flutepart | 8.3 / 102.7 / 16.5 | 13.3 / 57.3 / 17.2 | 17.9 / 35.7 / 20.0 |
| bellydub | 5.2 / 174.8 / 17.5 | 9.1 / 92.0 / 17.3 | 10.7 / 72.0 / 20.8 |
| mysticdub | 4.9 / 181.7 / 22.8 | 7.8 / 104.6 / 23.1 | 11.1 / 63.2 / 26.9 |
| stallingangle | 10.4 / 75.5 / 20.4 | 14.1 / 49.0 / 21.0 | 18.5 / 28.0 / 26.0 |
| sidrevival | 6.8 / 124.8 / 22.3 | 9.8 / 79.7 / 21.4 | 14.1 / 44.1 / 26.5 |
| betterland | 9.8 / 82.1 / 19.5 | 13.4 / 55.4 / 18.8 | 19.8 / 27.2 / 23.2 |
| sugarfairy | 9.7 / 83.8 / 18.6 | 13.0 / 56.8 / 19.1 | 16.6 / 37.0 / 23.2 |
| itsallright | 25.3 / 21.6 / 17.3 | 31.5 / 14.0 / 17.2 | 37.0 / 6.7 / 20.3 |
| eternalhappiness | 5.6 / 156.4 / 21.0 | 8.8 / 92.5 / 20.3 | 11.9 / 58.8 / 24.9 |
| turbulences | 6.6 / 128.9 / 22.8 | 7.6 / 108.4 / 23.1 | 11.3 / 49.1 / 39.7 |
| aurevoir | 8.0 / 103.3 / 20.9 | 12.7 / 57.4 / 20.6 | 14.7 / 40.9 / 27.1 |
| readysteadygo | 10.1 / 79.1 / 19.6 | 13.7 / 53.5 / 18.9 | 18.8 / 29.4 / 23.8 |
| evolution | 4.3 / 207.4 / 24.8 | 6.4 / 133.8 / 22.7 | 9.8 / 74.2 / 27.8 |
| alienvisit | 10.3 / 77.2 / 19.2 | 12.5 / 60.0 / 19.1 | 17.0 / 35.9 / 22.8 |
| showdown | 6.5 / 129.2 / 23.6 | 8.5 / 92.5 / 23.7 | 11.7 / 52.0 / 33.6 |
| credits | 47.7 / 6.0 / 14.5 | 44.5 / 6.0 / 15.9 | 44.9 / 3.7 / 17.9 |

## 88 to 178 s, program 120824, RTG 640x360, Toccata Fast 16 bit stereo++, budget 5.5 M

| | blur | `NOBLUR` |
|---|---|---|
| **the stretch** | **12.7** / 57.7 / 20.2 | **17.3** / 38.2 / 18.8 |
| stallingangle | 14.2 / 49.1 / 20.9 | 21.3 / 27.1 / 19.3 |
| sidrevival | 9.9 / 79.3 / 21.5 | 10.0 / 78.4 / 21.2 |
| betterland | 13.4 / 54.9 / 19.0 | 20.0 / 31.9 / 17.6 |

Of mysticdub and sugarfairy less than a second is in it. No shape was left out for want of room in any run.

## 88 to 98 s, program 67c1da8 (122812 bytes), budget 2.2 M, with blur, p8a

| | AGA 320x180, Paula, OS off | RTG 640x360, Paula, OS on |
|---|---|---|
| pictures a second / drawing / copying | 16.0 / 38.0 / 24.5 | 13.7 / 55.9 / 16.4 |
| the sound takes | 0.0 % | 0.0 % |
| 64 bytes not in the cache, read, ns (two places) | 1309, 1220 | 1374, 1224 |
| the same, written, copyback, ns | 1826 | 1859 |

Both memory lines were taken with the OS on and no sound, so they differ in the display alone: 0 to 5 %.

1,224 ns are 139 clocks at 113.44 MHz for a line of 64 bytes, 52 MB/s. The simulation of `docs/bench.md` (`ACK=10`) has 68 for the same loop; it is 28 + 4 x `ACK`, so the board is like
`ACK=28` (simulated: 10, 20, 25, 30, 35 give 68, 108, 128, 148, 168). Writes are like `ACK=18`, a long word to the card (12.4 clocks) like 7 to 8: 15 clocks at `ACK=10`, 25 at 20.

## 80 to 90 s, the same program and image, RTG 640x360, Toccata Fast 16 bit stereo++, with blur

10.4 pictures a second / 73.6 / 22.1; mysticdub (80 to 88.6 s) 10.7 / 70.6 / 22.2, stallingangle (its first 1.5 s) 8.7 / 93.1 / 21.7. **The sound takes 11.9 % of the processor.**
64 bytes not in the cache: 1249 and 1240 ns to read, 1972 to write. Plain writes 37.5 MB/s.

## 80 to 90 s, program 8c19dc5 (118552 bytes, `masagin.dat` MSG2), second patch of toccata.library, else as before

11.1 pictures a second / 68.7 / 20.9 (before 10.4 / 73.6 / 22.1); mysticdub 11.3 / 67.2 / 20.8, stallingangle (its first 1.5 s) 10.0 / 77.7 / 21.5. 64 bytes not in the cache: 1259 and 1241 ns to read, 1853 to write.
Plain writes 37.5 MB/s. "The sound takes 0.0 %" is **not to be trusted**: the writes to the card alone need 5 % (`TocTest`), and the time without sound was taken while the Shell printed the results. The copy of the same
pictures, 5 % shorter, fits a sound of about 7 % (estimate). The program after this one measures it before it prints, three times, and shows the ticks.

## The whole demo, program 8c19dc5 (118552 bytes, `masagin.dat` MSG2), budget 2.2 M, RTG 640x360, Toccata Fast 16 bit stereo++, second patch of toccata.library, p8a

**19.0** pictures a second / 35.3 / 16.7, page flip 0.6 (run 2 above, same screen and sound: 14.3 / 50.5 / 18.8). Between them: cheaper growing shapes (M01, M02), less blur (M04), the library (M15).
"The sound takes 0.0 %" again, not explained. No shape left out for want of room. Plain writes 36.7 MB/s; 64 bytes not in the cache 1308 and 1215 ns to read, 1961 to write.

| scene | |
|---|---|
| flutepart | 23.6 / 26.8 / 14.9 |
| bellydub | 22.0 / 29.8 / 15.0 |
| mysticdub | 8.6 / 94.0 / 21.6 |
| stallingangle | 24.4 / 21.6 / 18.8 |
| sidrevival | 12.7 / 58.8 / 19.2 |
| betterland | 21.4 / 29.7 / 16.3 |
| sugarfairy | 14.9 / 49.7 / 16.5 |
| itsallright | 33.3 / 12.1 / 17.3 |
| eternalhappiness | 13.8 / 53.8 / 17.9 |
| turbulences | 8.2 / 99.2 / 22.3 |
| aurevoir | 15.7 / 44.6 / 18.5 |
| readysteadygo | 17.1 / 40.7 / 17.2 |
| evolution | 7.6 / 110.8 / 20.2 |
| alienvisit | 15.1 / 48.6 / 16.9 |
| showdown | 9.2 / 86.0 / 22.4 |
| credits | 54.5 / 5.1 / 12.8 |

## 80 to 90 s, the same program, RTG 640x360, Paula, OS on

**12.1** pictures a second / 62.6 / 18.8, page flip 1.0; mysticdub 12.4 / 61.0 / 18.8, stallingangle 10.9 / 72.5 / 18.6. 64 bytes not in the cache 1383 and 1327 ns to read, 1876 to write; plain writes 37.2 MB/s.
Drawing and copying together 81.4 ms, 89.6 with the Toccata and the second patch: **the Toccata takes 9.2 % of the time of a picture** (mysticdub 9.3, stallingangle 8.2). That is more than the 6.8 % expected for the processor alone;
what the sound throws out of the caches may be the rest (not measured). The same comparison with the original library was not made.

## The whole demo, the same program 8c19dc5, RTG 640x360, Toccata, core p9s1

Read from Paul's photo, evening of 2026-12-28. p9s1 was loaded at 21:42 (word of the session that builds the images; the photo does not show the image).
**19.9** pictures a second / 33.7 / 15.8, page flip 0.5; on p8a 19.0 / 35.3 / 16.7. **This is what later programs are compared with.** No shape left out for want of room, no crash.
Plain writes 37.4 MB/s; 64 bytes not in the cache 1290 and 1241 ns to read, 1859 to write. Sound read in 17.9 s (40 s in the first runs), decoded in 18.9.
"The sound takes 7.0 % of the processor": for the first time a figure that fits the 6.8 % expected of the second patch of the library.
Drawing and copying are both about 5 % shorter. Why was not looked into: the copy hardly depends on the faster comparisons of floats, so it is not those alone.

| scene | |
|---|---|
| flutepart | 24.7 / 25.9 / 14.1 |
| bellydub | 22.6 / 28.9 / 14.8 |
| mysticdub | 8.8 / 91.2 / 21.4 |
| stallingangle | 25.9 / 20.4 / 17.5 |
| sidrevival | 13.4 / 55.2 / 18.6 |
| betterland | 22.1 / 29.0 / 15.5 |
| sugarfairy | 15.7 / 47.7 / 15.5 |
| itsallright | 37.4 / 11.4 / 14.7 |
| eternalhappiness | 14.3 / 52.1 / 17.4 |
| turbulences | 8.3 / 98.1 / 21.6 |
| aurevoir | 16.2 / 43.3 / 17.8 |
| readysteadygo | 18.2 / 39.0 / 15.3 |
| evolution | 7.9 / 105.8 / 19.4 |
| alienvisit | 15.8 / 46.5 / 16.4 |
| showdown | 9.3 / 84.3 / 22.1 |
| credits | 56.7 / 4.9 / 12.2 |

## The whole demo in AGA, 320x180, Paula, OS off, with blur, core p9s3

Read from Paul's photo, night of 2026-12-29. p9s3 was loaded at 00:37 (word of the session that builds the images; p9s1 without Turbo chip RAM). The program is presumably 8c19dc5: no newer one was sent
to the board, the photo does not show it. **21.7** pictures a second / 22.2 / 23.9, page flip 0.1. **This is what later AGA runs are compared with.** No shape left out for want of room, no crash.
Plain writes 5.9 MB/s; 64 bytes not in the cache 1281 and 1310 ns to read, 1829 to write. Sound read in 37.2 s, decoded in 24.5. "The sound takes 0.0 % of the processor": with the OS off that is not measured properly, as before.
Run 3 (a0ff4ea, p8a) had 18.0 / 31.8 / 23.7: 30 % less drawing, by the newer program and the newer core together. The copy is the larger half now, and M06, M24 and M25 do nothing for it.

| scene | |
|---|---|
| flutepart | 27.8 / 15.3 / 20.5 |
| bellydub | 23.2 / 21.8 / 21.3 |
| mysticdub | 12.0 / 55.8 / 27.2 |
| stallingangle | 25.0 / 14.2 / 25.7 |
| sidrevival | 17.7 / 29.9 / 26.4 |
| betterland | 25.9 / 15.5 / 23.0 |
| sugarfairy | 19.0 / 29.4 / 23.1 |
| itsallright | 37.3 / 5.8 / 20.9 |
| eternalhappiness | 17.5 / 31.6 / 25.5 |
| turbulences | 13.9 / 33.2 / 38.0 |
| aurevoir | 17.7 / 29.5 / 27.0 |
| readysteadygo | 20.8 / 24.2 / 24.0 |
| evolution | 10.9 / 64.4 / 27.6 |
| alienvisit | 18.8 / 30.1 / 23.0 |
| showdown | 13.3 / 42.3 / 33.0 |
| credits | 44.4 / 3.6 / 18.5 |
