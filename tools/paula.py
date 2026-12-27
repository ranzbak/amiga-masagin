# paula.py masagin.snd reference.pcm adpcm.so: what is heard of dropping every second sample without a filter, and of
# the upper byte alone. Left channel. Noise is held against a rough masking threshold: in each of 23 critical bands and
# 46 ms, 6 dB below the music there (spread to its neighbours), or the threshold of hearing with full scale at 90 dB.
import ctypes, sys
import numpy as np
from scipy import signal

snd, ref = np.fromfile(sys.argv[1], np.uint8)[12:], np.fromfile(sys.argv[2], '<i2').reshape(-1, 2)
out, state, lib = np.zeros_like(ref), (ctypes.c_int * 4)(), ctypes.CDLL(sys.argv[3])
lib.adpcm_decode.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_long, ctypes.c_void_p]
lib.adpcm_decode(snd.ctypes.data, out.ctypes.data, len(ref), state)
ref, out = ref[:, 0].astype(float), out[:, 0].astype(float)

N = 1024; W = np.hanning(N); FULL = 20 * np.log10(32768 * W.sum() / 2)
f = np.fft.rfftfreq(N, 1 / 22050)
band = np.floor(13 * np.arctan(.00076 * f) + 3.5 * np.arctan((f / 7500) ** 2)).astype(int)
d = np.subtract.outer(np.arange(band.max() + 1), np.arange(band.max() + 1)) + .474
SPREAD = 10 ** ((15.81 + 7.5 * d - 17.5 * np.sqrt(1 + d * d)) / 10)
hearing = 3.64 * (f / 1000 + .001) ** -.8 - 6.5 * np.exp(-.6 * (f / 1000 - 3.3) ** 2) + .001 * (f / 1000) ** 4
HEARING = 10 ** ((np.array([hearing[band == b].min() for b in range(band.max() + 1)]) - 90 + FULL) / 10)
def bands(y):
    y = y[:len(y) // N * N].reshape(-1, N) * W
    return abs(np.fft.rfft(y, axis=1)) ** 2 @ np.eye(band.max() + 1)[band]

sharp = signal.firwin(1023, 11025, fs=44100)
def fir(x, k): return signal.oaconvolve(x, np.array(k) / sum(k), 'same')
clean = fir(ref, sharp)                                 # nothing left that could fold
music = bands(clean[::2])
loud = 10 * np.log10(music.sum(1) + 1) - FULL > -50
limit = np.maximum(music @ SPREAD.T * 10 ** -.6, HEARING)
def cut(x): return np.floor(x / 256) * 256 + 128        # + 128: the mean of what is lost
def near(x): return np.clip(np.floor(x / 256 + .5), -128, 127) * 256
top = f[band == band.max()].min()
print(f'share of {loud.sum()} pieces of 46 ms with noise above the threshold      any band   below {top:.0f} Hz    signal to noise, median')
def show(name, y, k=[1]):                               # the filter's own dulling is no noise: against clean, filtered alike
    noise = bands(y - fir(clean, k)[::2])
    over = (noise > limit)[loud]
    print(f'{name:60s} {100 * over.any(1).mean():9.1f} % {100 * over[:, :-1].any(1).mean():9.1f} % '
          f'{np.median(10 * np.log10(music[loud].sum(1) / noise[loud].sum(1))):13.1f} dB')
    if len(k) > 1: print('    gain at 5, 8, 10 kHz:', *(f'{20 * np.log10(abs(signal.freqz(np.array(k) / sum(k), worN=[g], fs=44100)[1][0])):.1f}' for g in (5e3, 8e3, 1e4)), 'dB')
show('folding alone (16 bit, no ADPCM)', ref[::2])
show('the plan: every second sample, upper byte', cut(out[::2]))
show('1 2 1 before dropping, rounded', near(fir(out, [1, 2, 1])[::2]), [1, 2, 1])
show('-1 0 9 16 9 0 -1 before dropping, rounded', near(fir(out, [-1, 0, 9, 16, 9, 0, -1])[::2]), [-1, 0, 9, 16, 9, 0, -1])
show('a proper filter (1023 taps), rounded', near(fir(out, sharp)[::2]))

print('\nthe end of the song, level in dBFS   music   upper byte   rounded   1 2 1 rounded')
def level(x): return 20 * np.log10(max(x.std() / 32768, 1e-6))
soft = near(fir(out, [1, 2, 1])[::2])
for t in range(456, 468, 2):
    s = slice(t * 22050, (t + 2) * 22050)
    print(f'{t:5d} s {level(ref[::2][s]):33.1f} {level(cut(out[::2][s])):11.1f} {level(near(out[::2][s])):10.1f} {level(soft[s]):12.1f}')
