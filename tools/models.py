# All models of the demo with the outline edges (edges of one triangle only) of every mesh; kept in build/ after the first run.
import numpy as np, pickle, os
import os as _o, sys as _s; _s.path.insert(0, _o.path.dirname(_o.path.abspath(__file__)))
from msgfmt import Pak, read_msgo, read_bsm
CACHE = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'build', 'models.pkl')

def boundary(v, f):
    # weld by position (the converter splits vertices that differ only in texcoord)
    key = np.round(v[:, :2] * 1e6).astype(np.int64)
    _, inv = np.unique(key, axis=0, return_inverse=True)
    inv = inv.reshape(-1)
    g = inv[f]
    e = np.concatenate([g[:, [0, 1]], g[:, [1, 2]], g[:, [2, 0]]])
    orig = np.concatenate([f[:, [0, 1]], f[:, [1, 2]], f[:, [2, 0]]])
    lo = np.minimum(e[:, 0], e[:, 1]); hi = np.maximum(e[:, 0], e[:, 1])
    code = lo.astype(np.int64) * (inv.max() + 1) + hi
    u, idx, cnt = np.unique(code, return_index=True, return_counts=True)
    keep = idx[(cnt == 1)]
    keep = keep[lo[keep] != hi[keep]]
    return orig[keep], int(inv.max() + 1)

def load():
    if os.path.exists(CACHE):
        return pickle.load(open(CACHE, 'rb'))
    p = Pak(); out = {}
    for nm in ('loader.msg.o', 'demo.msg.o'):
        m = read_msgo(p.get(nm))
        for mn in m['models']:
            b = read_bsm(p.get(mn + '.bsm'))
            for me in b['meshes']:
                me['be'], me['nweld'] = boundary(me['v'], me['f'])
            out[mn] = b
    os.makedirs(os.path.dirname(CACHE), exist_ok=True)
    with open(CACHE + '.tmp', 'wb') as f: pickle.dump(out, f)
    os.replace(CACHE + '.tmp', CACHE)
    return out
