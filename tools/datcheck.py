# Pictures drawn from masagin.dat alone (tools/datview.py) against the reference (tools/dump.py), both without blur.
# usage: python3 -I tools/datcheck.py DAT [T...]     without times: the 48 of cmpvideo.py and 48 halfway between two
# records, those of the shape that has them closest together (it moves fastest) near T + a twelfth of a scene
# Prints the mean absolute difference (0-255) of the 640x360 pictures; fails if one is LIMIT or more.
# Writes build/datcheck/T.png: file | reference | difference x 8.
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import multiprocessing, statistics
import numpy as np
from PIL import Image
import cmpvideo, datview, dump, engine
LIMIT = 1.0
OUT = os.path.join(os.path.dirname(dump.RAST), 'datcheck')

def start(path):
    global dat, world
    dat = datview.Dat(path); world = engine.World()

def standard(path):
    """the 96 times"""
    dat = datview.Dat(path); times = []
    for t in np.add(cmpvideo.TIMES, cmpvideo.SCENE / 12):
        near = [(b.t - a.t, a.t) for a, b in dat.pairs(dat.keys[np.searchsorted(dat.times, t, 'right') - 1], t) if b and b.t - a.t > 1e-3]
        d, a = min(near, default=(0, t)); times.append(a + d / 2)
    return cmpvideo.TIMES + times

def check(t):
    a, b = datview.picture(dat, t).astype(int), dump.picture(world, t).astype(int); d = abs(a - b)
    Image.fromarray(np.hstack((a, b, np.minimum(d * 8, 255))).astype(np.uint8)).save(os.path.join(OUT, '%07.3f.png' % t))
    return t, d.mean(), (d.max(2) > 32).mean() * 100

if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    times = [float(t) for t in sys.argv[2:]] or standard(sys.argv[1])
    with multiprocessing.Pool(2, start, sys.argv[1:2]) as pool:
        rows = []; print('%8s %10s %22s' % ('time', 'difference', '% of pixels off by >32'))
        for r in pool.imap(check, times):
            rows.append(r[1]); print('%8.3f %10.3f %22.2f' % r, flush=True)
    print('median %.3f, worst %.3f' % (statistics.median(rows), max(rows)))
    if max(rows) >= LIMIT: sys.exit('%d of %d at %g or above' % (sum(r >= LIMIT for r in rows), len(rows), LIMIT))
