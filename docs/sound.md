# Sound: `masagin.snd`

The song (Ogg Vorbis, 474.46 s, 44.1 kHz stereo) becomes 4-bit IMA ADPCM, which the Amiga decodes once at load.
`src/adpcm.h` holds the decoder; the encoder includes it, so both sides use the same tables and rounding.

File, big-endian: `u32 'MSND'`, `u32 rate` (44100), `u32 frames` (20923754), then one byte per stereo sample, left in
the low nibble. The program checks tag and length; `adpcm_decode()` does not. Its `state[4]` starts at zeros.

## Building and testing

```sh
sudo apt install build-essential ffmpeg python3-numpy python3-scipy
code --install-extension bartmanabyss.amiga-debug     # the m68k compiler; only the 68k check needs it
# the PC release must be unpacked; default PAK: ~/.cache/masagin/pc/masagin.pak
make build/masagin.snd PAK=$HOME/.cache/masagin/pc/masagin.pak
make test-sound       # length, offset, pieces, signal to noise; compiles the decoder for the 68k; about 10 s
make paula            # what dropping samples and the upper byte do to the Paula version; about 15 s
```

## Result (27 December 2026, ffmpeg 8.0.1)

| check | result |
|---|---|
| size | 20,923,766 bytes: 12 + 20,923,754 |
| length | 20,923,754 frames, equal to the ogg |
| offset | cross-correlation of the whole song peaks at 0 |
| decoding in uneven pieces (0 to 70,000 frames) | identical to decoding in one go |
| 68k build of `adpcm.h` | no warnings with `-Wall -Wextra`, no undefined symbols |

Signal to noise per 10 s, without the mean:

| | lowest | median |
|---|---|---|
| 16 bit | 29.0 dB (at 330 s) | 32.6 dB |
| Paula, stretches above -50 dBFS | 21.2 dB (at 450 s) | 32.0 dB |
| Paula, the quiet stretch at 460 s (-51.8 dBFS) | -1.0 dB | |

The 16-bit version has 35.5 dB in the quiet stretch at 460 s. From 470 s the song is digital silence, where a ratio
means nothing: the 16-bit version is off by at most 1 of 32768. The Paula figures compare with every second sample of
the ogg's decode, so they do not contain the folding below.

## Paula: dropping samples without a filter

Dropping every second sample folds everything above 11 kHz back below it. `make paula` holds the noise against a
rough masking threshold (left channel, 46 ms pieces; the source has the details). It shows where noise can be heard,
not that it is.

| | pieces with noise above the threshold | the same, only below 9.2 kHz | signal to noise, median |
|---|---|---|---|
| folding alone | 69.9 % | 32.1 % | 29.3 dB |
| the plan: every second sample, upper byte | 83.7 % | 49.6 % | 27.3 dB |
| `1 2 1` before dropping, rounded | 27.4 % | 20.1 % | 33.2 dB |
| `-1 0 9 16 9 0 -1` before dropping, rounded | 25.8 % | 18.6 % | 33.4 dB |
| a proper filter, rounded | 20.3 % | 16.8 % | 35.0 dB |

The upper byte alone has a second fault: it turns the end of the fade-out into a rattle between -1 and 0. At 464 s
the music is at -82.5 dBFS and the Paula version at -48.9 dBFS; rounding makes that silence.

Recommendation: `(a + 2 * b + c + 512) >> 10`, limited to 127, with `b` the sample that is kept and `a` and `c` its
neighbours on the same side. It gets most of what a proper filter gets, and costs treble: 1.1 dB at 5 kHz, 3.0 dB at
8 kHz, 4.8 dB at 10 kHz. The plan's version is still the default until that is decided.
