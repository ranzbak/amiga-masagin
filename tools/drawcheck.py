# The demo's own renderer (src/play.c, src/draw.c; build/host) against the pictures of tools/datview.py, without blur, and against the
# reference's blur (tools/dump.py) at 16 times, one a scene.
# usage: python3 -I tools/drawcheck.py DAT [T...]        without times: the 96 of datcheck.py, both cards, and the 16 with blur
# Prints the mean absolute difference (0-255) of the 640x360 pictures. The first column has 4 sample lines a row in every picture and fails at
# LIMIT; the second is what the demo shows, with fewer lines where the picture has many edges.
# Writes build/drawcheck/T.png, as the demo shows it, and blur-T.png: ours | theirs | difference x 4.
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import multiprocessing, statistics, subprocess
import numpy as np
from PIL import Image
import cmpvideo, datcheck, datview, dump, engine
LIMIT = 3.0
# Here two fans of rays lie over each other almost exactly and both invert. Blending shape by shape cannot know that they cover the same part of
# a pixel: with exact coverage it is still 6.5 and 7.3 away.
# The end card: its background has no closer colour in RGB565
KNOWN = {'270.770': 9.5, '273.232': 9.9, 'end': 3.3}
BUILD = os.path.dirname(dump.RAST); OUT = os.path.join(BUILD, 'drawcheck')
BLUR = [round((s + 0.5) * cmpvideo.SCENE + 0.31 * (s % 5), 2) for s in range(16)]

def start(path):
    global dat, world
    dat = datview.Dat(path); world = engine.World()

def ours(t, *how):
    r = subprocess.run([os.path.join(BUILD, 'host'), *how, sys.argv[1], t if isinstance(t, str) else 'times'], input=str(t).encode(), check=True, capture_output=True)
    return np.frombuffer(r.stdout[-3 * dump.W * dump.H:], np.uint8).reshape(dump.H, dump.W, 3).astype(int)

def check(job):
    t, blur = job; off = '-b', '1'
    a = ours(t, *(() if blur else off)); b = dump.blurred(world, t, 16) if blur else datview.picture(dat, t).astype(int)
    name = t if isinstance(t, str) else '%07.3f' % t
    Image.fromarray(np.hstack((a, b, np.minimum(abs(a - b) * 4, 255))).astype(np.uint8)).save(os.path.join(OUT, 'blur-' * blur + name + '.png'))
    d = [abs(x - b).mean() for x in ((a, ours(t, *off)) if blur else (ours(t, '-f', *off), a))]
    return name, *d, bool(not blur and d[0] >= KNOWN.get(name, LIMIT))

def run(pool, jobs, title):
    print(title); rows = []
    for r in pool.imap(check, jobs): rows.append(r); print('%8s %10.3f %10.3f%s' % (*r[:3], '  TOO FAR' * r[3]), flush=True)
    for i in 1, 2: d = [r[i] for r in rows]; print('column %d: median %.3f, %d at %g or above, worst %.3f at %s' % (i, statistics.median(d), sum(x >= LIMIT for x in d), LIMIT, max(d), rows[np.argmax(d)][0]))
    return sum(r[3] for r in rows)

if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True); times = [float(t) for t in sys.argv[2:]]
    with multiprocessing.Pool(2, start, sys.argv[1:2]) as pool:
        bad = run(pool, [(t, False) for t in times or datcheck.standard(sys.argv[1]) + ['start', 'end']], '    time    4 lines    as shown   without blur')
        run(pool, [(t, True) for t in times or BLUR], '    time  with blur    without   against the blurred reference')
    if bad: sys.exit('%d too far' % bad)
