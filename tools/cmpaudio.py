# cmpaudio.py masagin.snd reference.pcm adpcm.so: the Amiga's sound against the decoded ogg, both 16-bit stereo.
# Ends with an error when length, offset, pieces or the 20 dB limit fail.
import ctypes, struct, sys
import numpy as np
from scipy import fft

QUIET = -50                                             # dBFS: from there on 8 bits have nothing left to say; such stretches are marked
snd, ref, lib = open(sys.argv[1], 'rb').read(), np.fromfile(sys.argv[2], '<i2').reshape(-1, 2), ctypes.CDLL(sys.argv[3])
tag, rate, frames = struct.unpack('>4sII', snd[:12])
data = np.frombuffer(snd, np.uint8, offset=12)
fail = []
def check(ok, what):
    print('ok  ' if ok else 'FAIL', what)
    if not ok: fail.append(what)

lib.adpcm_decode.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_long, ctypes.c_void_p]
def decode(sizes):
    out, state, at = np.zeros((frames, 2), np.int16), (ctypes.c_int * 4)(), 0
    for n in sizes:
        n = min(n, frames - at)
        lib.adpcm_decode(data.ctypes.data + at, out.ctypes.data + 4 * at, n, state)
        at += n
    assert at == frames
    return out
def uneven():                                           # many tiny pieces and some of up to 70000 frames, the same every time
    rng, left = np.random.default_rng(1), frames
    while left > 0:
        n = int(rng.integers(0, [3, 100, 70000][rng.integers(3)]))
        yield n
        left -= n

check(tag == b'MSND' and rate == 44100 and len(data) == frames, f'header: {tag}, {rate} Hz, {frames} frames, file {len(snd)} bytes')
check(frames == len(ref), f'length: {frames} frames, the ogg {len(ref)}, {frames / rate:.2f} s')
out = decode([frames])
check(np.array_equal(out, decode(uneven())), 'decoding in uneven pieces equals decoding in one go')

a, b = (x.astype(np.float32).sum(1) for x in (out, ref))
n = fft.next_fast_len(2 * frames, True)
c = fft.irfft(fft.rfft(a, n) * np.conj(fft.rfft(b, n)), n)
lag = int(np.argmax(c)); lag -= n * (lag > n // 2)
check(lag == 0, f'offset: {lag} samples')
del a, b, c

# powers without the mean: a constant is not heard, and the upper byte alone sits half a step low
def db(x): return 10 * np.log10(x) if x > 0 else -np.inf
def power(x): return float(x.astype(np.float64).var(0).sum())
def ratio(new, old): return db(power(old)) - db(power(new - old))
out, ref = out.astype(np.int32), ref.astype(np.int32)
rows = []
print('\n from   level   16 bit    Paula   (level in dBFS, signal to noise in dB)')
for i in range(0, frames, 10 * rate):
    o, r = out[i:i + 10 * rate], ref[i:i + 10 * rate]
    if not r.any():
        print(f'{i // rate:5d}  silent, largest error of 32768: 16 bit {abs(o).max()}, Paula {abs(o >> 8 << 8).max()}')
        continue
    rows.append((i // rate, db(power(r) / 2 / 32768 ** 2), ratio(o, r), ratio(o[::2] >> 8 << 8, r[::2])))
    print('%5d %7.1f %8.1f %8.1f' % rows[-1], '   quiet' if rows[-1][1] < QUIET else '')
rows = np.array(rows)
for what, r in ('all but silence', rows), ('without the quiet', rows[rows[:, 1] >= QUIET]):
    for name, k in ('16 bit', 2), ('Paula', 3):
        print(f'{what}, {name}: lowest {r[:, k].min():.1f} dB at {r[r[:, k].argmin(), 0]:.0f} s, median {np.median(r[:, k]):.1f} dB')
check(rows[:, 2].min() > 20, '16 bit: every stretch above 20 dB')
sys.exit(bool(fail))
