# Bakes the whole demo into masagin.dat: every shape as an outline, where each is at the moments that matter, and what shows.
# The format is src/data.h.
# usage: python3 -I tools/bake.py OUT       about 25 minutes on 2 cores
import os as _o, sys as _s; _s.path.insert(0, _o.path.dirname(_o.path.abspath(__file__)))
import functools, itertools, multiprocessing, struct
import numpy as np
from collections import Counter, defaultdict
from types import SimpleNamespace as NS
import cards, datview, dump, engine as E
from datview import TILT, COL, GROW, ZWRITE, ZCLEAR, V_ALPHA, V_GROW, corners

HZ = 3840                       # ticks a second: the time is counted in them
STEP = 128                      # ticks between two looks at the demo; between them it is halved as far as needed
LOOK = STEP // 2
FARTHEST = 16 * STEP            # from record to record; from key to key a quarter of it
CHUNK = 60 * STEP               # for one call of a worker
END = (int(474.46 * HZ) // STEP + 1) * STEP     # the song's length
SCENE = 64 * 60 / 130
RAMP_ERR = 8 / 255
PIECE = 32                      # points of a ring, about, that have their own level of detail
PLACE = 0.125                   # pixels, and
TINT = 2 / 255                  # differences of colour, that may be between two records
OPAQUE = 0.996                  # alpha from here on is 1 in 8 bits

# ---- shapes

def area(q): return (q[:, 0] * np.roll(q[:, 1], -1) - np.roll(q[:, 0], -1) * q[:, 1]).sum() / 2

def rings(q, f):
    """triangles f on points q -> closed rings of point numbers that wind around every place as often as triangles cover it"""
    a, b, c = q[f[:, 0]], q[f[:, 1]], q[f[:, 2]]
    turn = (b[:, 0] - a[:, 0]) * (c[:, 1] - a[:, 1]) - (c[:, 0] - a[:, 0]) * (b[:, 1] - a[:, 1])
    f = np.r_[f[turn > 0], f[turn < 0][:, ::-1]]
    pt = q[:, 0] * 65536 + q[:, 1]
    net = Counter(zip(pt[f].reshape(-1).tolist(), pt[np.roll(f, -1, 1)].reshape(-1).tolist()))
    follow = defaultdict(list)
    for (p, r), n in net.items(): follow[p] += [r] * (n - net.get((r, p), 0))        # edges inside the shape cancel
    out = []
    for start in list(follow):
        path = [start]; where = {start: 0}
        while follow[path[-1]]:
            p = follow[path[-1]].pop()
            if p in where:                          # back at a point of the path: that loop is a ring
                n = where[p]; out.append(path[n:])
                for x in path[n + 1:]: del where[x]
                path = path[:n + 1]
            else: where[p] = len(path); path.append(p)
        assert len(path) == 1
    first = dict(zip(pt[::-1].tolist(), range(len(pt) - 1, -1, -1)))
    return [np.array([first[p] for p in r]) for r in out if len(r) > 2]

def weights(r, stay):
    """per point of a ring the tolerance up to which it must stay (Douglas-Peucker). stay: those that always do, in order, the first point is one"""
    r = np.r_[r, r[:1]].astype(float); stay = [*stay, len(r) - 1]; w = np.zeros(len(r)); w[stay] = np.inf
    todo = [(a, b, np.inf) for a, b in zip(stay, stay[1:])]
    while todo:
        a, b, most = todo.pop()
        if b - a < 2: continue
        d = r[b] - r[a]; p = r[a + 1:b] - r[a]; l = d @ d
        dist = np.hypot(*(p - np.outer(np.clip(p @ d / l, 0, 1), d) if l else p).T)
        m = int(dist.argmax()); w[a + 1 + m] = most = min(most, dist[m])
        todo += [(a, a + 1 + m, most), (a + 1 + m, b, most)]
    return w[:-1]

def pieces_of(r):
    """a ring, from another of its points on; where its pieces begin, at points that stay long anyway; and its weights: these points stay in every level"""
    r = np.roll(r, -int(((r - r.mean(0)) ** 2).sum(1).argmax()), 0); w = weights(r, [0, int(((r - r[0]) ** 2).sum(1).argmax())]); at = [0]
    while len(r) - at[-1] > 2 * PIECE: n = at[-1] + PIECE // 2; at.append(n + int(w[n:n + PIECE].argmax()))
    return r, at, weights(r, at) if len(at) > 1 else w

def thick(q, a, tol, box):
    """what is left of a ring, its sides moved out or in until it has the area a again, but not out of the box of the mesh; of two points a rectangle"""
    p = q.astype(float); d = np.roll(p, -1, 0) - p; l = np.hypot(*d.T)
    if len(q) == 2:
        h = np.array([d[0, 1], -d[0, 0]]) * a / (2 * l[0] ** 2); p = np.array([p[0] + h, p[1] + h, p[1] - h, p[0] - h])
        return np.clip(np.round(p), *box).astype(np.int64)
    n = np.c_[d[:, 1], -d[:, 0]] / np.maximum(l, 1e-9)[:, None]; m = n + np.roll(n, 1, 0); m /= np.maximum((m ** 2).sum(1) / 2, .5)[:, None]
    by = (a - area(p)) / l.sum()
    return np.clip(np.round(p + m * by), *box).astype(np.int64) if abs(by) <= tol / 2 else q

def levels(rs):
    """detail levels: the tolerance doubles; a ring keeps its area within 5 %, or thin lines and dots would vanish. Of each its tolerance, its rings and where
    the pieces begin, None if it has none; and the circles the pieces lie in"""
    p = np.concatenate(rs); rs, at, ws = zip(*map(pieces_of, rs)); ar = [area(r) for r in rs]; now = list(rs); keep = [np.ones(len(r), bool) for r in rs]; out = []; tol = 1; circles = []
    def add(t):
        n = np.cumsum([0] + [len(r) for r in now]); out.append((t, list(now), [n[i] + int(k[:x].sum()) for i, k in enumerate(keep) for x in at[i]] + [int(n[-1])]))
    add(0)
    while tol < 32768:
        for i, (r, w, a) in enumerate(zip(rs, ws, ar)):
            k = w > tol; n = r[k]
            if len(at[i]) == 1 and len(n) > 1: n = thick(n, a, tol, (p.min(0), p.max(0)))
            if len(n) > 2 and len(n) < len(now[i]) and abs(area(n) - a) <= 0.05 * abs(a): now[i] = n; keep[i] = k
        if sum(map(len, now)) < sum(map(len, out[-1][1])): add(tol)
        tol *= 2
    half = np.ptp(p, 0) / 2; a = sum(ar)
    if sum(map(len, now)) > 8 and abs(a) >= 1:      # where all of it is about a pixel: a rectangle as large
        x, y = half * min(1, np.sqrt(abs(a) / 4 / half.prod())); box = np.array([(-x, -y), (x, -y), (x, y), (-x, y)])[::1 if a > 0 else -1]
        out.append((half.max() / 2, [np.round((p.min(0) + p.max(0)) / 2 + box).astype(np.int64)], None))
    for r, x in zip(rs, at):
        for a, b in zip(x, x[1:] + [len(r)]):
            q = np.r_[r, r[:1]][a:b + 1]; m = np.round((q.min(0) + q.max(0)) / 2).astype(int); circles.append((*m, int(np.ceil(np.hypot(*(q - m).T).max()))))
    return out, circles

def ramp(p, c):
    """the linear colour ramp through colours c at points p, and its worst error"""
    o = p.mean(0); x, *_ = np.linalg.lstsq(np.c_[np.ones(len(p)), p - o], c, rcond=None)
    err = np.abs(np.c_[np.ones(len(p)), p - o] @ x - c).max()
    x[0] -= o @ x[1:]
    return x, err

def pieces(q, f, c):
    """connected parts of a shape with a colour per point that one ramp fits"""
    f = f[np.abs(np.linalg.det(np.dstack((q[f], np.ones(f.shape))))) > 0.5]
    fit = lambda t: ramp(q[t].reshape(-1, 2), c[t].reshape(-1, 4))
    x, err = fit(f)
    if err <= RAMP_ERR: return [(f, x)]
    sides = defaultdict(list); pt = q[:, 0] * 65536 + q[:, 1]
    for i, t in enumerate(pt[f]):
        for k in range(3): sides[frozenset((t[k], t[k - 1]))].append(i)
    near = defaultdict(set)
    for l in sides.values():
        for i in l: near[i].update(l)
    left = set(range(len(f))); out = []
    while left:
        part = [min(left)]; left -= set(part); no = set()
        for i in part:                              # grows while it is walked
            for j in sorted(near[i] & left - no):
                if fit(f[part + [j]])[1] <= RAMP_ERR: part.append(j); left.discard(j)
                else: no.add(j)
        out.append((f[part], fit(f[part])[0]))
    return out

def grid(v):
    """places -> origin, scale and 16-bit points"""
    lo, hi = v.min(0), v.max(0); scale = np.float32(max((hi - lo).max(), 1e-9) / 65534); o = ((lo + hi) / 2).astype('f4')
    return o, scale, np.clip(np.round((v - o) / scale), -32767, 32767).astype(np.int64)

AROUND = np.array([(x, y) for x in range(-2, 3) for y in range(-2, 3)])
def snap(p):
    """a ring to the grid: of 25 places around each point the one closest to the lines of its two edges, for thin rays shake otherwise"""
    d = np.roll(p, -1, 0) - p; n = np.c_[-d[:, 1], d[:, 0]] / np.maximum(np.hypot(*d.T), 1e-9)[:, None]
    e = np.round(p)[:, None] + AROUND - p[:, None]; far = lambda n: (e * n[:, None]).sum(2) ** 2
    best = (far(n) + far(np.roll(n, 1, 0)) + 1e-3 * (e ** 2).sum(2)).argmin(1)
    return np.clip(np.round(p) + AROUND[best], -32767, 32767).astype(np.int64)

def way_along(r):
    """per row of a strip (left x, y, right x, y, u) the tolerance up to which it must stay: how far its ends are from where u says between two others"""
    w = np.full(len(r), 65535); todo = [(0, len(r) - 1, 65535)]
    while todo:
        a, b, most = todo.pop()
        if b - a < 2: continue
        u = r[a:b + 1, 4]; d = r[a + 1:b, :4] - r[a, :4] - np.outer((u[1:-1] - u[0]) / max(u[-1] - u[0], 1), r[b, :4] - r[a, :4])
        dist = np.maximum(np.hypot(d[:, 0], d[:, 1]), np.hypot(d[:, 2], d[:, 3])); m = int(dist.argmax()); w[a + 1 + m] = most = min(most, int(np.ceil(dist[m])))
        todo += [(a, a + 1 + m, most), (a + 1 + m, b, most)]
    return np.c_[r, w]

def growth(q, uv, f):
    """a growing mesh: its strips, or where they do not make it, u as a plane over it. A strip has rows of three points, v = 0, 1, 0, the second in
    the middle of the others, and four triangles from row to row"""
    p, same = np.unique(np.c_[q, uv], axis=0, return_inverse=True); f = same.reshape(-1)[f]; strips = []
    if len(f) % 4:
        a = np.c_[np.ones(len(p)), p[:, :2]]; plane, *_ = np.linalg.lstsq(a, p[:, 2] / 65535, rcond=None)
        assert abs(a @ plane * 65535 - p[:, 2]).max() < 1.5
        return plane
    for a, b, c, d in (map(set, t) for t in f.reshape(-1, 4, 3).tolist()):
        (m,), (m_,) = a & b & c, b & c & d; (l_,), (r,) = a & b - {m}, c & d - {m_}; (l,), (r_,) = a - {m, l_}, d - {r, m_}
        if not strips or strips[-1][-1] != (l, m, r): strips.append([(l, m, r)])
        strips[-1].append((l_, m_, r_))
    for s in strips:
        l, m, r = p[np.array(s)].transpose(1, 0, 2)
        assert not l[:, 3].any() and (m[:, 3] == 65535).all() and not r[:, 3].any() and (l[:, 2] == m[:, 2]).all() and (r[:, 2] == m[:, 2]).all()
        assert (np.diff(m[:, 2]) >= 0).all() and abs(l + r - 2 * m)[:, :2].max() <= 1
    return [way_along(np.c_[p[s[:, 0], :2], p[s[:, 2], :3]]) for s in map(np.array, strips)]

def mesh(o, scale, rs, fine, hsla, hard=0, ramp=None, grow=None):
    assert max(map(len, rs)) <= 4096                # src/play.c
    p = np.concatenate(rs); lods, circles = ([(0, rs, None)], None) if hard else levels(rs)
    return NS(fine=fine, ox=o[0], oy=o[1], scale=scale, hard=hard, ramp=ramp, grow=grow, hsla=hsla, box=(*p.min(0), *p.max(0)), lods=lods, circles=circles)

def convert(me, grows):
    """a model's mesh -> meshes for the file"""
    v = me['v'][:, :2]; o, scale, q = grid(v); f = me['f']
    def part(t, hard=0, *rest):
        rs = rings(q, t)
        return [mesh(o, scale, [q[r] if hard else snap((v[r] - o) / scale) for r in rs], [v[r] for r in rs], me['hsla'], hard, *rest)] if rs else []
    if me['vc'] is None: return part(f, 0, None, growth(q, np.round(me['uv'] * 65535).astype(int), f) if grows else None)
    assert not grows
    c = np.stack([me['vc'] >> s & 255 for s in (16, 8, 0, 24)], 1) / 255; ps = pieces(q, f, c)
    return [x for t, r in ps for x in part(t, len(ps) > 1, r)]

def growing(g):
    """for the file"""
    if not isinstance(g, list): return struct.pack('>HH3f', 0, 0, *g)
    b = struct.pack('>%dH' % (1 + len(g)), len(g), *map(len, g))
    return b + bytes(-len(b) % 4) + (np.concatenate(g) & 65535).astype('>u2').tobytes()

def write(path, ents, finest, recs, keys, cards):
    """ents: flags and meshes of each entity, in drawing order; finest: pixels for a model unit it is ever drawn at;
    recs: {(entity, tick): (tick of the next one, record)}; keys and cards: {tick: (background, its records)}"""
    out = bytearray(32); size = Counter(); at = {}
    def add(part, b):
        n = len(out); out.extend(b + bytes(-len(b) % 4)); size[part] += len(out) - n
        return n
    need = defaultdict(float)
    for (_, ms), px in zip(ents, finest):
        for me in ms: need[id(me)] = max(need[id(me)], px)
    for _, ms in ents:
        for me in ms:
            if id(me) in at: continue
            lods = []; head = b''
            for l in me.lods[max([i for i, l in enumerate(me.lods) if l[0] * me.scale * need[id(me)] < datview.TOL], default=0):]:     # of these, those that save something
                if not lods or sum(map(len, l[1])) <= 0.75 * sum(map(len, lods[-1][1])): lods.append(l)
            for tol, rs, _ in lods:
                n = [len(r) for r in rs]; b = np.array(n, '>u2').tobytes()
                head += struct.pack('>fHHI', tol, len(rs), sum(n), add('outlines', b + bytes(-len(b) % 4) + np.concatenate(rs).astype('>i2').tobytes()))
            r = add('ramps', me.ramp.astype('>f4').tobytes()) if me.ramp is not None else 0; t = 0
            if me.grow is not None: t = add('growing', growing(me.grow))
            first = [l[2] for l in lods if l[2]]; p = 0
            if first and first[0][-1] >= PIECE: p = add('pieces', struct.pack('>HH', len(first), 0) + (np.c_[np.r_[me.circles, [(0, 0, 0)]], np.array(first).T] & 65535).astype('>u2').tobytes())
            at[id(me)] = add('meshes', struct.pack('>HH3f4h4f3I', me.hard, len(lods), me.ox, me.oy, me.scale, *me.box, *me.hsla, r, t, p) + head)
    lists = {}
    for _, ms in ents:
        l = tuple(at[id(me)] for me in ms)
        if l not in lists: lists[l] = add('entities', struct.pack('>%dI' % len(l), *l))
    table = add('entities', b''.join(struct.pack('>HHI', fl, len(ms), lists[tuple(at[id(me)] for me in ms)]) for fl, ms in ents))
    for (e, t), (then, r) in sorted(recs.items(), reverse=True): at[e, t] = add('records', struct.pack('>fI', t / HZ, at.get((e, then), 0)) + r)
    def key(bg, rs): return add('keys', struct.pack('>3BxHxx%dI' % len(rs), *np.round(np.clip(bg, 0, 1) * 255).astype(int), len(rs), *[at[r] for r in rs]))
    index = add('keys', b''.join(struct.pack('>fI', t / HZ, key(*keys[t])) for t in sorted(keys))); cards = [key(*c) for c in cards]
    out[:32] = struct.pack('>8I', 0x4d534734, len(out), len(keys), index, len(ents), table, *cards)
    with open(path + '.tmp', 'wb') as f: f.write(out)
    _o.replace(path + '.tmp', path)
    return size

# ---- keys

def used(world): return [e for e in world.ents if e.group is not None and e.ops is not None and e.group['meshes']]

MIDDLE = np.array([dump.W / 2, dump.H / 2, 1])
LARGEST = 1e7                   # pixels for a model unit in the file. The engine goes on to 1e40: no float, and the picture is all one place
FAR = 1e12                      # the same for the tests here, in long floats

@functools.cache
def states(t):
    """background and what is alive at tick t, as records for the file"""
    fr = world.frame(t / HZ); out = {}
    if np.isnan(fr['zoom']): return np.array(fr['bg']), out
    vp = world.viewproj(fr, dump.W, dump.H)
    for e, mats, _ in fr['live']:
        if e not in number: continue
        g = groups[id(e.group)]; m = mats[E.MODEL].m34(); x0, y0, x1, y1 = g.box; h = (world.rel(fr, m) @ vp)[[0, 1, 3]][:, [0, 1, 3]].T
        try: x, y, w = np.linalg.solve(h, MIDDLE)
        except np.linalg.LinAlgError: continue      # scaled to nothing
        piv = np.float32([min(max(x / w, x0), x1), min(max(y / w, y0), y1)])
        move = np.eye(4); move[3, :2] = piv         # the pivot is moved to 0 in the engine's long numbers, not in floats
        h = (world.rel(fr, E.DM.of(move) @ m) @ vp)[[0, 1, 3]][:, [0, 1, 3]].T; size = abs(h[:2, :2]).max()
        if not 1e-30 < size or abs(h).max() > 1e30 * max(size, 1): continue     # a point, or far outside
        tilt = abs(h[2, :2]).max() * dump.W > 1e-4 * size
        unit = datview.NEAR / dump.NEAR if tilt else 1 / h[2, 2]; h *= unit
        def limit(most):                            # smaller about the middle of the picture
            k = min(1, most / size / unit); r = k * h + (1 - k) * np.outer(MIDDLE * unit / w, (0, 0, 1))
            if not tilt: r[2] = 0, 0, 1
            return r
        s = NS(flags=e.flags, group=g, tilt=tilt, flip=0, piv=piv, h=limit(FAR), m=limit(LARGEST).astype('f4'), col=mats[E.COLOR].f(), grow=None, part=False, none=False)
        a, b, c, d = h[:2, :2].reshape(-1); s.flat = abs(a * d - b * c) <= 1e-7 * (abs(a * d) + abs(b * c))     # scaled to a line
        if e.flags & V_GROW:                        # how far each corner is inside the two growing ends
            s.grow = np.ones(4) @ mats[E.TEXTURE].f(); d = datview.inside(*s.grow, *g.uv.T)
            s.part = d.min() < 1 / 32; s.none = d.max(0).min() < -1 / 32        # 1/32: the softest end
        p, _ = datview.clip(datview.view(corners(g.box), g, s), np.array([4])); p = p[:, :2] / p[:, 2:]
        s.box = (*p.min(0), *p.max(0)) if len(p) else None; s.px = datview.pixels(g, s) or 0
        s.alpha = 1
        if e.flags & V_ALPHA:
            alphas = g.hsla[:, 3] * s.col[3, 3]; s.alpha = g.alpha * alphas.min(); s.none |= alphas.max() <= 0
        out[number[e]] = s
    return np.array(fr['bg']), out

CW, CH = dump.W // 2, dump.H // 2       # cells of 2 x 2 pixels
def fill(s):
    """cells inside the shape, cells within one cell of an edge"""
    if hasattr(s, 'fill'): return s.fill
    px = 2.0 ** np.ceil(np.log2(s.px))
    if px not in s.group.outlines:
        rs = [r for me in s.group.meshes for r in (lambda l: [r * float(me.scale) + (me.ox, me.oy) for r in me.lods[l][1]] if l else me.fine)(datview.level(me, px))]
        s.group.outlines[px] = np.concatenate(rs), np.array([len(r) for r in rs])
    xy, lens = s.group.outlines[px]; p = np.c_[xy - s.piv.astype(float), np.ones(len(xy))] @ s.h.T
    e = datview.edges(*datview.clip(p, lens)) / 2
    e = e[(np.minimum(e[:, 1], e[:, 3]) < CH) & (np.maximum(e[:, 1], e[:, 3]) >= 0)]
    turn = np.where(e[:, 1] < e[:, 3], 1, -1); e = np.where((turn > 0)[:, None], e, e[:, [2, 3, 0, 1]])
    r0 = np.clip(np.floor(e[:, 1]), 0, CH - 1).astype(int); n = np.clip(np.floor(e[:, 3]), 0, CH - 1).astype(int) - r0 + 1
    i = np.repeat(np.arange(len(e)), n); y = np.arange(n.sum()) - np.repeat(np.cumsum(n) - n, n) + r0[i]; x0, y0, x1, y1 = e[i].T
    slope = (x1 - x0) / np.maximum(y1 - y0, 1e-9)
    at = lambda yy: np.clip(x0 + (np.clip(yy, y0, y1) - y0) * slope, -9, CW + 9)
    a, b = at(y), at(y + 1); c = y * (CW + 1)
    def count(k, w): return np.bincount((c + np.clip(k, 0, CW)).astype(int), w, CH * (CW + 1)).reshape(CH, CW + 1).cumsum(1)[:, :CW]
    one = np.ones(len(c)); mid = (y + 0.5 >= y0) & (y + 0.5 < y1)
    within = abs(count(np.ceil(at(y + 0.5) - 0.5), turn[i] * mid)) > 0.5
    edge = count(np.floor(np.minimum(a, b)) - 1, one) - count(np.floor(np.maximum(a, b)) + 2, one) > 0.5
    edge[1:] |= edge[:-1].copy(); edge[:-1] |= edge[1:].copy()
    s.fill = within, edge
    return s.fill

def bare(s):
    """the shape is so large that none of its edges is on the picture"""
    return s.box and s.box[0] < 0 and s.box[1] < 0 and s.box[2] > dump.W and s.box[3] > dump.H and not fill(s)[1].any()

@functools.cache
def shown(t):
    """the entities of which something may show at tick t: their boxes, swept from the look before to the one after,
    are not wholly outside the picture nor under opaque shapes"""
    around = [states(i)[1] for i in (t, t - LOOK, t + LOOK) if i >= 0]; now = around[0]; over = np.zeros((CH, CW), bool); out = set()
    for e in sorted(now, reverse=True):
        s = now[e]; same = [x[e] for x in around if e in x]; b = np.array([x.box for x in same if x.box])
        if s.flags & (ZWRITE | ZCLEAR): out.add(e); continue
        if s.none or s.flat or not len(b): continue
        (x0, y0), (x1, y1) = np.clip(np.floor(b[:, :2].min(0) / 2), 0, (CW, CH)).astype(int), np.clip(np.floor(b[:, 2:].max(0) / 2) + 1, 0, (CW, CH)).astype(int)
        if over[y0:y1, x0:x1].all() or all(bare(x) and not fill(x)[0].any() for x in same): continue     # covered, or the picture is in a gap
        out.add(e)
        if s.alpha >= OPAQUE and s.flags & 0x381 == 1 and not s.flags & E.VF['ZREAD'] and not s.part and s.box and (x1 - x0) * (y1 - y0) > CW * CH / 16:      # smaller ones hide little
            within, edge = fill(s); over |= within & ~edge
    return out

def kept(a, b):
    """the entities that may show from a to b or within 1/30 s of it, a whole exposure"""
    return set().union(*(shown(t) for t in range(max(a - 2 * LOOK, 0), b + 3 * LOOK, LOOK)))

SPOTS = np.array([(x, y, 1.0) for x in (0, 320, 640) for y in (0, 180, 360)])
def off(true, s):
    """how far places of the shape on the picture are from the true ones, in pixels; 0 if no edge shows"""
    if true.flat or true.none or bare(true): return 0
    q = SPOTS @ np.linalg.inv(true.m.astype(float)).T; x0, y0, x1, y1 = true.group.box
    p = np.clip(q[:, :2] / q[:, 2:], np.subtract((x0, y0), true.piv), np.subtract((x1, y1), true.piv))
    def place(s): q = np.c_[p + (true.piv.astype(float) - s.piv), np.ones(9)] @ s.m.astype(float).T; return q[:, :2] / np.maximum(q[:, 2:], 1e-3)
    a = place(true); on = ((a > -1) & (a < (dump.W + 1, dump.H + 1))).all(1)
    return np.hypot(*(place(s) - a)[on].T).max(initial=0)

def grown(true, s):
    """the same for the growing end"""
    return 0 if s.grow is None or true.none or not true.part else abs(s.grow[0] - true.grow[0]) * min(true.px * max(np.subtract(true.group.box[2:], true.group.box[:2])), dump.W)

def tint(e, a, b):
    """the greatest difference between two colour matrices for entity e, 0 to 1"""
    fl = us[e].flags
    if not fl & 33 or abs(a - b).max() < 1e-4: return 0
    def colour(col, h):
        c = dump.mesh_color(dict(hsla=h), col)
        if fl & 0x380 not in (0, E.VF['ADD'], E.VF['SUB']): c[3] = c[3] > 0       # inversion and multiply: alpha only says whether
        return c
    return max(abs(colour(a, h) - colour(b, h)).max() for h in groups[id(us[e].group)].hsla[:16])

def flip(e, a, b, looks):
    """how the colour gets from a to b: 0 = straight, 1..255 = at once, at that part of the way, None = neither"""
    ca, cb = states(a)[1][e].col, states(b)[1][e].col; near = lambda x, y: tint(e, x, y) <= TINT
    seen = [(t, states(t)[1][e].col) for t in looks if e in states(t)[1]]
    if all(near(c, ca + (cb - ca) * ((t - a) / (b - a))) for t, c in seen) and not (us[e].flags & V_ALPHA and (ca[3, 3] == 0) != (cb[3, 3] == 0)): return 0
    first = [near(c, ca) for _, c in seen]; n = first.index(False) if False in first else len(seen)
    if not all(near(c, cb) for _, c in seen[n:]): return None
    lo = seen[n - 1][0] if n else a; hi = seen[n][0] if n < len(seen) else b
    while hi - lo > max(1, (b - a) // 256):
        t = (lo + hi) // 2; world.cache = {}; world.glob = {}; c = world.state(us[e], t / HZ)[0][E.COLOR].f()
        if near(c, ca): lo = t
        elif near(c, cb): hi = t
        else: return None
    return min(max(round(((lo + hi) / 2 - a) / (b - a) * 256), 1), 255)

def way(e, a, b, looks):
    """whether records of entity e at a and b alone say well enough what is at the looks between them: None, or its flip"""
    now, nxt = states(a)[1][e], states(b)[1][e]
    for t in looks:
        true = states(t)[1].get(e)
        if true:
            s = datview.between(now, nxt, (t - a) / (b - a))
            if max(off(true, s), grown(true, s)) > PLACE: return None
    return flip(e, a, b, looks)

def paper(a, b, looks):
    """the same for the background"""
    bg = lambda t: states(t)[0]
    return None if any(abs(bg(a) + (bg(b) - bg(a)) * ((t - a) / (b - a)) - bg(t)).max() > TINT for t in looks) else 0

def track(way, a, b):
    """the ticks from a to b that need a record, {tick: flip}, and all that were looked at"""
    cut = [a, *range((a // STEP + 1) * STEP, b, STEP), b]; ticks = [a]; todo = list(zip(cut, cut[1:]))[::-1] if b > a else []
    while todo:                                     # halve where it is needed, at round ticks: others look there too
        a, b = todo.pop()
        if b - a > 1:
            m = next(m for n in range(6, -1, -1) for m in [(a + b) // 2 >> n << n] if m > a)
            if way(a, b, [m]) is None: todo += [(m, b), (a, m)]; continue
        ticks.append(b)
    looks = sorted({*ticks, *((a + b) // 2 for a, b in zip(ticks, ticks[1:]))}); out = {}; i = 0
    while i < len(ticks) - 1:                       # leave out those that are not needed
        k = i + 1; a = ticks[i]; out[a] = 0
        while k < len(ticks) and ticks[k] - a <= FARTHEST:
            w = way(a, ticks[k], [t for t in looks if a < t < ticks[k]])
            if w is None and k > i + 1: break
            out[a] = w or 0; k += 1
        i = k - 1
    return {**out, ticks[-1]: 0}, looks

def lives(e, a, b):
    """from when to when entity e is alive between ticks a and b"""
    has = lambda t: e in states(t)[1]; start = a if has(a) else None
    for t in range(a + LOOK, b + 1, LOOK):
        if has(t) == (start is not None): continue
        lo, hi = t - LOOK, t
        while hi - lo > 1:
            m = (lo + hi) // 2
            if has(m) == (start is not None): lo = m
            else: hi = m
        if start is None: start = hi
        else: yield start, lo; start = None
    if start is not None: yield start, b

def bake(first):
    """the records and keys from first to the end of its chunk, for write(); what was counted"""
    last = min(first + CHUNK, END); cells = [kept(t, t + LOOK) for t in range(first, last, LOOK)]; spans = []; recs = {}; count = Counter(); finest = Counter()
    for e in sorted(set().union(*cells)):
        for on, run in itertools.groupby(range(len(cells)), lambda i: e in cells[i]):
            if not on: continue
            run = list(run); end = first + (run[-1] + 1) * LOOK
            for a, b in lives(e, first + run[0] * LOOK, end):
                flips, looks = track(functools.partial(way, e), a, b); ticks = list(flips); spans.append((e, a, b + (b < end or b == END), ticks))
                if a == first: looks = [*range(max(a - FARTHEST, 0), a, LOOK), *looks]      # what the chunk before comes from
                for i, t in enumerate(ticks):
                    s = states(t)[1][e]; bits = 0; finest[e] = max(finest[e], s.px); extra = b''; near = ticks[i - 1] if i else 0, ticks[min(i + 1, len(ticks) - 1)]; sc = min(int(t / HZ / SCENE), 15)
                    if s.tilt: bits |= TILT; extra += struct.pack('>3f', *s.m[2])
                    if s.flags & 33 and abs(s.col - np.eye(4)).max() > 1e-6:
                        assert not (s.col[:3] * (1 - np.eye(4)[:3])).any()
                        bits |= COL; extra += struct.pack('>7f', *np.diag(s.col), *s.col[3, :3])
                    if s.flags & V_GROW and any(e in states(x)[1] and states(x)[1][e].part for x in looks if near[0] <= x <= near[1]):
                        assert not s.grow[1] and s.grow[2] >= .5 or all(isinstance(m.grow, list) for m in s.group.meshes)
                        bits |= GROW; extra += struct.pack('>4f', *s.grow)
                    recs[e, t] = near[1], struct.pack('>HBB8f', e, bits, flips[t], *s.piv, *s.m[:2].reshape(-1)) + extra
                    count[sc, 'records'] += 1; count[sc, 'jumps'] += near[1] - t == 1; count[sc, 'flips'] += flips[t] > 0
                    count[sc, 'too large'] += bool(abs(s.h[:2, :2]).max() > LARGEST and not bare(s))
    keys = {}
    for t in sorted({*track(paper, first, last)[0], *range(first, last, FARTHEST // 4), *(x for s in spans for x in s[1:3])}):
        if t >= last != END or t > END: continue
        keys[t] = states(t)[0], [(e, max(x for x in ticks if x <= t)) for e, a, b, ticks in spans if a <= t < b]; sc = min(int(t / HZ / SCENE), 15); count[sc, 'keys'] += 1
    for t in range(first, last, STEP):
        sc = min(int(t / HZ / SCENE), 15); now = states(t)[1]; count[sc, 'alive'] += len(now); count[sc, 'kept'] += len(kept(t, t + LOOK) & now.keys())
        count[sc, 'on the picture'] += sum(bool(s.box and s.box[0] < dump.W and s.box[1] < dump.H and s.box[2] > 0 and s.box[3] > 0) for s in now.values())
    states.cache_clear(); shown.cache_clear()
    return recs, keys, count, finest

if __name__ == '__main__':
    out = _s.argv[1]; world = E.World(); us = used(world); number = {e: i for i, e in enumerate(us)}; groups = {}; ents = []; done = {}
    assert not [e for e in world.ents if e.flags & ZCLEAR and e not in number]
    grows = {id(m) for e in us if e.flags & V_GROW for m in e.group['meshes']}
    for e in us:
        ms = e.group['meshes']
        for m in ms:
            if id(m) not in done: done[id(m)] = convert(m, id(m) in grows)
        ents.append((e.flags, [x for m in ms for x in done[id(m)]]))
        groups[id(e.group)] = NS(ox=0, oy=0, scale=1, box=e.group['bounds'], outlines={}, meshes=ents[-1][1], hsla=np.unique([m['hsla'] for m in ms], axis=0),
            alpha=min((m['vc'] >> 24).min() / 255 if m['vc'] is not None else 1 for m in ms), uv=np.concatenate([m['uv'] for m in ms]))
    print('shapes done')
    recs = {}; keys = {}; count = Counter(); finest = Counter()
    with multiprocessing.get_context('fork').Pool(2) as pool:
        for r, k, c, f in pool.imap(bake, range(0, END, CHUNK)):
            recs.update(r); keys.update(k); count.update(c)
            for e, px in f.items(): finest[e] = max(finest[e], px)
            print('\r%d of %d s, %d records' % (max(keys) // HZ, END // HZ, len(recs)), end='', flush=True)
    print()
    finest = [finest[i] * 1.01 for i in range(len(ents))]; extra = []
    for bg, parts in cards.cards():
        shapes = []
        for c, rs in parts:
            v = np.concatenate(rs); o, scale, q = grid(v); cut = np.cumsum([len(r) for r in rs])[:-1]
            recs[len(ents), 0] = 0, struct.pack('>HBB8f', len(ents), 0, 0, 0, 0, 1, 0, 0, 0, 1, 0); shapes.append((len(ents), 0))
            ents.append((1, [mesh(o, scale, np.split(q, cut), rs, np.array([*E.rgb2hsl(*c), 1]))])); finest.append(1)
        extra.append((bg, shapes))
    size = write(out, ents, finest, recs, keys, extra)
    print(', '.join('%s %d' % x for x in size.items()) + ', together %d bytes' % sum(size.values()))
    cols = ['alive', 'on the picture', 'kept', 'keys', 'records', 'jumps', 'flips', 'too large']     # the first three at 30 moments a second
    print('| scene | %s |\n' % ' | '.join(cols) + '|---' * (len(cols) + 1) + '|')
    for sc in range(16): print('| %d | %s |' % (sc + 1, ' | '.join(str(count[sc, c]) for c in cols)))
    print('| all | %s |' % ' | '.join(str(sum(count[sc, c] for sc in range(16))) for c in cols))
