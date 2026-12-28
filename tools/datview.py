# Reads masagin.dat, and nothing else of the demo, the way src/data.h tells the Amiga to, and draws pictures from it.
# usage: python3 -I tools/datview.py DAT T OUT.ppm      T = seconds, or "start" or "end" for a card
import os as _o, sys as _s; _s.path.insert(0, _o.path.dirname(_o.path.abspath(__file__)))
import numpy as np, struct
from types import SimpleNamespace as NS
import dump
NEAR, TOL = 0.25, 0.35
OUTLINE = 1 << 16                   # tools/rast.c
ZWRITE, ZCLEAR, V_ALPHA, V_GROW = 2, 16, 32, 64
TILT, COL, GROW = 1, 2, 4

class Dat:
    def __init__(s, path):
        s.d = open(path, 'rb').read(); s.seen = {}
        magic, size, s.nkey, keys, s.nent, s.ents, *s.cards = s.u('8I', 0)
        assert magic == 0x4d534733 and size == len(s.d), 'not a masagin.dat'
        s.times = s.a('f4', 2 * s.nkey, keys)[::2]; s.keys = s.a('u4', 2 * s.nkey, keys)[1::2].tolist()
    def u(s, f, at): return struct.unpack_from('>' + f, s.d, at)
    def a(s, t, n, at): return np.frombuffer(s.d, '>' + t, n, at).astype(t)
    def ent(s, i):
        """-> flags, meshes"""
        flags, n, at = s.u('HHI', s.ents + 8 * i)
        return flags, [s.mesh(m) for m in s.u('%dI' % n, at)]
    def mesh(s, at):
        if at in s.seen: return s.seen[at]
        me = NS(); me.hard, nlod, me.ox, me.oy, me.scale = s.u('HH3f', at)
        me.box = s.u('4h', at + 16); me.hsla = s.a('f4', 4, at + 24); ramp, grow = s.u('2I', at + 40)
        me.ramp = s.a('f4', 12, ramp).reshape(3, 4) if ramp else None
        me.grow = None; me.rows = (); me.lods = []
        if grow:
            n, = s.u('H', grow); rows = s.u('%dH' % n, grow + 2); me.grow = s.a('i2', 6 * sum(rows), grow + (2 * n + 5 & ~3)).reshape(-1, 6) if n else s.a('f4', 3, grow + 4)
            me.rows = rows
        for i in range(nlod):
            tol, nr, n, r = s.u('fHHI', at + 52 + 12 * i)
            me.lods.append((tol, s.a('u2', nr, r).astype(int), s.a('i2', 2 * n, r + (2 * nr + 3 & ~3)).reshape(n, 2)))
        s.seen[at] = me
        return me
    def rec(s, at):
        t, next, e, bits, flip = s.u('fIHBB', at); f = s.a('f4', 8, at + 12); at += 44
        r = NS(t=t, next=next, ent=e, flip=flip, piv=f[:2], w=np.float32([0, 0, 1]), col=np.eye(4, dtype='f4'), grow=None)
        if bits & TILT: r.w = s.a('f4', 3, at); at += 12
        r.m = np.vstack((f[2:].reshape(2, 3), r.w))
        if bits & COL: f = s.a('f4', 7, at); r.col = np.diag(f[:4]); r.col[3, :3] = f[4:]; at += 28
        if bits & GROW: r.grow = s.a('f4', 4, at)
        return r
    def pairs(s, at, t):
        """what the key at offset at draws, t seconds: of each entity the last record before t and the next one, or 0"""
        for x in s.u('%dI' % s.u('H', at + 4), at + 8):
            a = s.rec(x); b = a.next and s.rec(a.next)
            while b and b.t <= t: a = b; b = a.next and s.rec(a.next)
            yield a, b
    def key(s, at, t):
        """-> background, {entity: record}"""
        recs = {}
        for a, b in s.pairs(at, t):
            assert not recs or a.ent > max(recs); recs[a.ent] = between(a, b, (t - a.t) / (b.t - a.t)) if b else a
        return s.a('u1', 3, at) / 255, recs
    def at(s, t):
        """-> background, {entity: record} at t seconds"""
        i = max(np.searchsorted(s.times, t, 'right') - 1, 0); j = min(i + 1, s.nkey - 1)
        bg, recs = s.key(s.keys[i], t); f = (t - s.times[i]) / (s.times[j] - s.times[i]) if j > i else 0
        return bg + (s.key(s.keys[j], t)[0] - bg) * f, recs

def between(a, b, f):
    f = np.float32(f); c = np.float32(f * 256 >= a.flip) if a.flip else f
    m = b.m.copy(); m[:, 2] += m[:, :2] @ (a.piv - b.piv)
    return NS(piv=a.piv, m=a.m + (m - a.m) * f, col=a.col + (b.col - a.col) * c, grow=None if a.grow is None or b.grow is None else a.grow + (b.grow - a.grow) * f)

def inside(g, gy, gz, gw, u, v):
    """growing: the distances from the two cuts, src/data.h"""
    return np.c_[-0.1 - u if g <= 0 else 1.1 - u if g >= 1 else (g - u) * gz * 64, v - 1 + (1 - gy) + gy * np.clip((g - u) * gw, -0.1, 1.1)]

def triangles(me):
    """of a growing mesh of strips: points, their u and v, triangles"""
    r = me.grow.astype('f4'); a, b = r[:, :2], r[:, 2:4]; u = me.grow[:, 4].astype('u2') / np.float32(65535)
    i = 3 * np.delete(np.arange(len(r)), np.cumsum(me.rows) - 1)
    return np.stack((a, (a + b) / 2, b), 1).reshape(-1, 2), np.c_[np.repeat(u, 3), np.tile((0, 1, 0), len(r))], (i[:, None, None] + ((0, 1, 3), (1, 4, 3), (1, 2, 4), (2, 5, 4))).reshape(-1, 3)

def corners(box): x0, y0, x1, y1 = box; return [[x0, y0], [x1, y0], [x1, y1], [x0, y1]]

def clip(p, lens, d=None):
    """the parts of closed rings of points (x, y, w) in front of the eye, still closed; or those where d > 0"""
    if d is not None: q, lens = clip(np.c_[p[:, :2], d + NEAR], lens); return q[:, :2], lens
    ok = p[:, 2] > NEAR
    if ok.all(): return p, lens
    last = np.cumsum(lens); nxt = np.arange(1, len(p) + 1); nxt[last - 1] = last - lens      # each point's follower
    q = p[nxt]; cut = ok != ok[nxt]
    with np.errstate(divide='ignore', invalid='ignore', over='ignore'): x = p + (q - p) * ((NEAR - p[:, 2]) / (q[:, 2] - p[:, 2]))[:, None]
    x[:, 2] = NEAR                                  # rounding could make it 0
    keep = np.c_[ok, cut].reshape(-1)
    return np.stack((p, x), 1).reshape(-1, 3)[keep], np.add.reduceat(np.r_[keep, 0], 2 * (last - lens)) if len(lens) else lens

def view(xy, me, r):
    """mesh points -> x, y, w before the division"""
    o = np.float32([np.float32(me.ox) - r.piv[0], np.float32(me.oy) - r.piv[1], 1])
    return np.asarray(xy, 'f4') @ (r.m[:, :2].T * np.float32(me.scale)) + r.m @ o

def edges(p, lens):
    """points (x, y, w) of closed rings -> x0 y0 x1 y1 on the picture"""
    last = np.cumsum(lens)[lens > 0]; n = lens[lens > 0]; nxt = np.arange(1, len(p) + 1); nxt[last - 1] = last - n
    p = p[:, :2] / p[:, 2:]; return np.c_[p, p[nxt]]

def pixels(me, r):
    """pixels for a model unit, src/data.h step 4"""
    p, _ = clip(view(corners(me.box), me, r), np.array([4]))
    if not len(p): return None
    s = r.m[:2, :2] - np.float32([[320], [180]]) * r.m[2, :2]
    return np.hypot(*s).max() / p[:, 2].min()

def level(me, px):
    """the coarsest level that is fine enough"""
    return max([i for i, l in enumerate(me.lods) if l[0] * me.scale * px < TOL], default=0)

def records(dat, recs):
    """the picture for rast.c"""
    out = []; W, H = dump.W, dump.H
    for e, r in recs.items():
        flags, meshes = dat.ent(e)
        if flags & ZCLEAR: out.append(dump.ZCLEAR)
        for me in meshes:
            col = dump.mesh_color(dict(hsla=me.hsla), r.col) if flags & 33 else np.ones(4)
            px = pixels(me, r)
            if px is None or flags & 32 and col[3] == 0: continue
            if r.grow is not None and len(me.rows):
                xy, uv, f = triangles(me); d = inside(*r.grow, *uv.T)
                p = view(xy, me, r)
                out.append(dump.triangles(flags, f, p[:, 0] / p[:, 2], p[:, 1] / p[:, 2], p[:, 2] * dump.NEAR / NEAR, np.tile(col, (len(p), 1)), d)); continue
            tol, lens, xy = me.lods[level(me, px)]
            if r.grow is not None and r.grow[0] < 1: xy, lens = clip(xy, lens, r.grow[0] - me.grow[0] - xy @ me.grow[1:])
            ed = edges(*clip(view(xy, me, r), lens))
            if not len(ed): continue
            s = np.array([[0, 0, 1], [W, 0, 1], [0, H, 1.0]]); c = np.tile(col, (3, 1)); w = np.ones(3)
            if me.ramp is not None:         # the ramp's colour at three corners of the picture
                m = r.m.astype(float); m[:, 2] += m[:, :2] @ (np.float64([me.ox, me.oy]) - r.piv); m[:, :2] *= me.scale
                q = s @ np.linalg.inv(m).T; w = 1 / q[:, 2]; c = c * (np.c_[np.ones(3), q[:, :2] * w[:, None]] @ me.ramp)
            out.append(struct.pack('<i27f', flags & ~V_GROW | OUTLINE, *s[:, :2].reshape(-1), *c.reshape(-1), *[1] * 6, *w) + struct.pack('<i', len(ed)) + ed.astype('<f4').tobytes())
    return out

def picture(dat, t, ss=4):
    bg, recs = dat.at(t) if isinstance(t, float) else dat.key(dat.cards[t == 'end'], 0)
    return dump.raster(records(dat, recs), bg, ss)

if __name__ == '__main__':
    t = _s.argv[2]
    dump.write_ppm(_s.argv[3], picture(Dat(_s.argv[1]), t if t in ('start', 'end') else float(t)))
