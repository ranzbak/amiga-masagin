# What masagin.dat asks of the player, per scene: median / 90th percentile / maximum.
# Every 0.5 s like table 2.2 of docs/plan.md. "On the picture" goes by the boxes of the meshes.
# usage: python3 -I tools/datstat.py DAT
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import numpy as np
import datview
from cmpvideo import SCENE
W, H = 640, 360

def rows(lo, hi): return np.clip(np.floor(hi - 0.5), -1, H - 1) - np.clip(np.floor(lo - 0.5), -1, H - 1)

def picture(dat, recs):
    """meshes on the picture, their points; of the edges those on the picture and their rows, the rows left of it"""
    n = np.zeros(6)
    for e, r in recs.items():
        n[0] += 1
        for me in dat.ent(e)[1]:
            px = datview.pixels(me, r)
            if px is None: continue
            b, _ = datview.clip(datview.view(datview.corners(me.box), me, r), np.array([4])); b = b[:, :2] / b[:, 2:]
            if (b.max(0) < 0).any() or (b.min(0) >= (W, H)).any(): continue
            _, lens, xy = me.lods[datview.level(me, px)]
            x0, y0, x1, y1 = datview.edges(*datview.clip(datview.view(xy, me, r), lens)).astype(float).T
            row = rows(np.minimum(y0, y1), np.maximum(y0, y1)); iny = (np.maximum(y0, y1) >= 0) & (np.minimum(y0, y1) < H)
            on = iny & (np.maximum(x0, x1) >= 0) & (np.minimum(x0, x1) < W)
            n[1:] += 1, len(xy), on.sum(), row[on].sum(), row[iny & (np.maximum(x0, x1) < 0)].sum()
    return n

def line(name, cols): print('| %s | %s |' % (name, ' | '.join('%.0f/%.0f/%.0f' % (np.median(c), np.percentile(c, 90), c.max()) for c in cols)))

if __name__ == '__main__':
    dat = datview.Dat(sys.argv[1])
    pics = np.array([(min(int(t / SCENE), 15), *picture(dat, dat.at(t)[1])) for t in np.arange(0.25, 473, 0.5)])
    print('| scene | entities | meshes | points | edges on the picture | their rows | rows left of it |\n' + '|---' * 7 + '|')
    for s in range(16): line(s + 1, pics[pics[:, 0] == s][:, 1:].T)
    line('all', pics[:, 1:].T)
    print('most records in a key: %d' % max(dat.u('H', k + 4)[0] for k in dat.keys))
