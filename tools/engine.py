# Stateless re-implementation of the Masagin script engine (libs/msglib): any time t, evaluated directly.
# Row-vector matrices as in Altona: rows i,j,k,l; a*b == a @ b.
import os as _o, sys as _s; _s.path.insert(0, _o.path.dirname(_o.path.abspath(__file__)))
import math, re, numpy as np
from msgfmt import Pak, read_msgo
import models as M

ASPECT = 16.0 / 9.0
SPF = 1.0 / 1920.0
# A dead entity keeps the state of its last step, and children go on using it.  The original steps once per picture and
# blur sample, so that step lies 0 to 1/60 s before the end, by chance: every run of the demo differs a little.
EPS = 1.0 / 120.0               # the mean, where it does not show
# Where it shows: milliseconds before the end in the run that the video recorded (tools/README.md, "The last step").
# script line and time of death: ms
LAST_STEP = {
    '02_bellydub:275@29.73': 6.5, '02_bellydub:279@31.00': 5.9, '02_bellydub:251@32.19': 2.5, '02_bellydub:256@37.77': 4.7,
    '02_bellydub:150@39.85': 2.4, '02_bellydub:241@40.47': 4.9, '02_bellydub:148@40.78': 12.6,
    '04_stallingangle:291@118.15': 8.6, '06_betterland:183@177.23': 3.5, '09_eternalhappiness:268@265.85': 2.0,
}
(MODEL, ROOT, ANCHOR, COLOR, TEXTURE, CAMERA, MODELCAM, AUX0, AUX1, PARENT) = range(10)
OP_SCALE, OP_TRANSLATE, OP_ROTATE, OP_TROUTE, OP_RROUTE, OP_LOGSCALE, OP_SKEW, OP_PROJECT = range(8)
OP_MUL, OP_IDENT, OP_STORE, OP_INVERT, OP_LOAD, OP_SETGLOBAL = 10, 11, 12, 13, 14, 15
F_LOOP, F_CLAMP, F_UNIFORM = 1, 2, 4
VF = dict(COLOR=1, ZWRITE=2, ZREAD=4, ZCLEAR0=8, ZCLEAR1=16, ALPHA=32, TEXTURE=64, ADD=128, SUB=256, MUL=512)
from decimal import Decimal as D, getcontext
getcontext().prec = 60
class DM:
    """4x4 matrix of Decimals, row vectors; the demo zooms through >20 decades so doubles cancel out"""
    __slots__ = ('a',)
    def __init__(s, a): s.a = a
    @staticmethod
    def of(m): return DM([D(float(x)) for x in np.asarray(m).reshape(16)])
    def __matmul__(s, o):
        a, b = s.a, o.a
        return DM([a[r] * b[c] + a[r + 1] * b[4 + c] + a[r + 2] * b[8 + c] + a[r + 3] * b[12 + c] for r in (0, 4, 8, 12) for c in range(4)])
    def f(s): return np.array([float(x) for x in s.a]).reshape(4, 4)
    def copy(s): return s
    def m34(s):
        a = list(s.a); a[3] = a[7] = a[11] = D(0); a[15] = D(1); return DM(a)
I4 = DM.of(np.eye(4))

class Rnd:                                   # altona sRandom, static instance starts with kern 0
    def __init__(s): s.k = 0
    def int32(s):
        r0 = (s.k * 0x343fd + 0x269ec3) & 0xffffffff
        r1 = (r0 * 0x343fd + 0x269ec3) & 0xffffffff
        s.k = r1
        return ((r1 >> 10) & 0xffff) | ((r0 << 6) & 0xffff0000)
    def flt(s, mx): return float(np.float32(np.float32(s.int32()) * np.float32(mx) / np.float32(4294967296.0)))
    def seed(s, seed):
        v = (seed + seed * 17 + seed * 121 + (seed * 121 // 17)) & 0xffffffff
        s.k = v; s.int32()
        for _ in range(3): s.k ^= v; s.int32()
RND = Rnd()
def fget(fv):
    t, a0, a1, a2 = fv
    if t == 0: return a0
    if a0 > 0:
        r = Rnd(); r.seed(int(a0)); return a1 + r.flt(a2 - a1)
    return a1 + RND.flt(a2 - a1)

def absmod(v, w): return math.fmod(v, w) if v >= 0 else w - math.fmod(-v, w)
def rgb2hsl(r, g, b):
    mx, mn = max(r, g, b), min(r, g, b); l = (mn + mx) / 2
    if mn == mx: return 0.0, 0.0, l
    s = (mx - mn) / (mx + mn) if l <= 0.5 else (mx - mn) / (2 - mx - mn)
    rc, gc, bc = (mx - r) / (mx - mn), (mx - g) / (mx - mn), (mx - b) / (mx - mn)
    h = bc - gc if r == mx else (2 + rc - bc if g == mx else 4 + gc - rc)
    return absmod(h / 6, 1.0), s, l
def _v(m1, m2, h):
    h = absmod(h, 1.0)
    if h < 1 / 6: return m1 + (m2 - m1) * h * 6
    if h < 0.5: return m2
    if h < 2 / 3: return m1 + (m2 - m1) * (2 / 3 - h) * 6
    return m1
def hsl2rgb(h, s, l):
    if s == 0: return l, l, l
    m2 = l * (1 + s) if l <= 0.5 else l + s - l * s
    m1 = 2 * l - m2
    return _v(m1, m2, h + 1 / 3), _v(m1, m2, h), _v(m1, m2, h - 1 / 3)

def euler(x, y, z):
    sx, cx, sy, cy, sz, cz = math.sin(x), math.cos(x), math.sin(y), math.cos(y), math.sin(z), math.cos(z)
    m = np.eye(4)
    m[0, :3] = cy * cz, cy * sz, -sy
    m[1, :3] = sx * cz * sy - cx * sz, sx * sz * sy + cx * cz, sx * cy
    m[2, :3] = cx * cz * sy + sx * sz, cx * sz * sy - sx * cz, cx * cy
    return m
def rotaxis(u, a):
    u = np.array(u, float); u /= np.linalg.norm(u); ac, as_ = math.cos(a), math.sin(a); x, y, z = u
    m = np.eye(4)
    m[0, :3] = (1 - x * x) * ac + x * x, -x * y * ac + x * y - z * as_, -x * z * ac + x * z + y * as_
    m[1, :3] = -y * x * ac + y * x + z * as_, (1 - y * y) * ac + y * y, -y * z * ac + y * z - x * as_
    m[2, :3] = -z * x * ac + z * x - y * as_, -z * y * ac + z * y + x * as_, (1 - z * z) * ac + z * z
    return m
def m34(m):
    r = m.copy(); r[:, 3] = (0, 0, 0, 1); return r

_spring = {}
def spring_frames(k, mass, fr):
    key = (k, mass, fr)
    if key in _spring: return _spring[key]
    def run(collect):
        pos = 0.0; spd = 0.0; t = 0.0; out = []
        damp = fr ** (60.0 * SPF)
        while abs(spd) > 0.001 or abs(1.0 - pos) > 0.001:
            if collect is not None:
                if len(out) >= collect: break
                out.append(pos)
            spd *= damp; spd += (k * (1.0 - pos) / mass) * SPF; pos += spd * SPF
            t += SPF
            if collect is None and t > 60.0: break
        if collect is not None:
            while len(out) < collect: out.append(pos)
        return t, out
    length, _ = run(None)
    n = int(length / SPF + 0.5)
    _, fr_ = run(n)
    _spring[key] = np.array(fr_)
    return _spring[key]

class Fader:
    def __init__(s, msg, fd):
        s.t = fd['type']; s.sub = Fader(msg, msg['faders'][fd['fader']]) if fd['fader'] != -1 else None
        s.frames = None
        if s.t == 0: s.frames = spring_frames(fget(fd['k']), fget(fd['mass']), fget(fd['friction']))
        elif s.t in (1, 2, 3): s.phase = fget(fd['phase']); s.cycles = fget(fd['cycles'])
        elif s.t == 4:
            def tn(x):
                x = min(max(x, -1.0), 1.0); return x if x >= 0 else 1.0 / -x
            s.e1 = tn(fget(fd['exp1'])); s.e2 = tn(fget(fd['exp2']))
        elif s.t == 5:
            e1 = fget(fd['exp1']); e2 = fget(fd['exp2'])
            s.off = e1; s.scale = 1.0 / (e2 - e1); s.e1 = math.log(e1 + 0.0001); s.e2 = math.log(e2 + 0.0001)
    def duration(s): return len(s.frames) * SPF if s.frames is not None else 0.0
    def tr(s, x):
        if s.sub: x = s.sub.tr(x)
        t = s.t
        if t == 0:
            x = min(max(x, 0.0), 1.0); return s.frames[int(x * (len(s.frames) - 1) + 0.5)]
        if t == 1: return (math.sin(x * s.cycles * 2 * math.pi + s.phase) + 1) * 0.5
        if t == 2:
            x = absmod(x * s.cycles + s.phase, 1.0); return x * 2 if x < 0.5 else 1 - (x - 0.5) * 2
        if t == 3:
            x = absmod(x * s.cycles + s.phase, 1.0); return 0.0 if x < 0.5 else 1.0
        if t == 4:
            return (x ** s.e1 if x > 0 else 0.0) * (1 - x) + (1 - ((1 - x) ** s.e2 if x < 1 else 0.0)) * x
        return (math.exp(s.e1 * (1 - x) + s.e2 * x) - s.off) * s.scale

class Op:
    def __init__(s, msg, od, ent):
        s.type = od['op']; s.index = od['index']; s.index2 = od['index2']; s.flags = od['flags']
        s.t0 = fget(od['t0']); s.t1 = fget(od['t1'])
        s.r0 = np.array([fget(x) for x in od['r0']]); s.r1 = np.array([fget(x) for x in od['r1']])
        s.fader = Fader(msg, msg['faders'][od['fader']]) if od['fader'] != -1 else None
        if s.fader and s.fader.duration() and s.t1 == s.t0: s.t1 = s.t0 + s.fader.duration()
        s.route = None
        if s.type in (OP_TROUTE, OP_RROUTE) and ent.parent and ent.parent.group:
            rts = ent.parent.group['routes']
            if rts: s.route = rts[s.index2 % len(rts)]
        s.const = (s.t1 == s.t0) or (s.r0 == s.r1).all()
    def pos(s, time):
        rng = s.t1 - s.t0
        if rng == 0: x = s.t0
        else:
            x = (time - s.t0) / rng
            if s.flags & F_CLAMP: x = max(x, 0.0)
            elif x < 0: return None
            if s.flags & F_LOOP: x = math.fmod(x, 1.0)
            elif s.flags & F_CLAMP: x = min(x, 1.0)
            elif x >= 1.0: return None
        if s.fader: x = s.fader.tr(x)
        return x
    def apply(s, mtx, time, world):
        t = s.type
        if t == OP_MUL: mtx[s.index2] = mtx[s.index2] @ mtx[s.index]; return
        if t == OP_IDENT: mtx[s.index] = I4; return
        if t == OP_INVERT: raise NotImplementedError('invert')
        if t == OP_STORE: mtx[s.index] = mtx[s.index2].copy(); return
        if t == OP_LOAD: mtx[s.index2] = mtx[s.index].copy(); return
        x = s.pos(time)
        if x is None: return
        if t == OP_SETGLOBAL:
            c = mtx[s.index2].f()[3]
            world['bg'] = hsl2rgb(c[0], min(max(c[1], 0), 1), min(max(c[2], 0), 1)); return
        if t == OP_LOGSCALE:
            v = np.exp(np.log(s.r0 + 1e-6) * (1 - x) + np.log(s.r1 + 1e-6) * x)
            if s.index != COLOR and s.r0[3] == 1 and s.r1[3] == 1: v[3] = 1.0   # original leaves w = 1.000001: a gauge-dependent 1e-6 drift, not intended
        else:
            v = s.r0 + (s.r1 - s.r0) * x
        if s.flags & F_UNIFORM: v = np.array([v[0] * v[2], v[1] * v[2], 1.0, v[3]])
        m = np.eye(4)
        if t in (OP_SCALE, OP_LOGSCALE): m[0, 0], m[1, 1], m[2, 2], m[3, 3] = v
        elif t == OP_TRANSLATE: m[3] += v
        elif t == OP_ROTATE: m = euler(v[0], v[1], v[2])
        elif t == OP_SKEW: m[0, 1] = math.tan(v[1]); m[1, 0] = math.tan(v[0])
        elif t == OP_PROJECT: m[2, 0], m[2, 1], m[2, 2] = 0.2, 0.1, 0.0
        elif t == OP_TROUTE:
            if s.route is None: return
            p = route_point(s.route, v[2]); m[3, 0] += p[0]; m[3, 1] += p[1]
        elif t == OP_RROUTE:
            if s.route is None: return
            s1, s2 = v[0], v[1]
            if abs(s2 - s1) < 0.0001: s2 = s1 + 0.0001
            a_ = route_point(s.route, v[2] - s1); b_ = route_point(s.route, v[2] + s2)
            m = euler(0, 0, math.atan2(b_[1] - a_[1], b_[0] - a_[0]))
        mtx[s.index] = mtx[s.index] @ DM.of(m)

def route_point(rt, pos):
    pts, ln = rt
    pos = min(max(pos, 0.0), 1.0)
    if pos <= 0: return pts[0]
    if pos >= 1: return pts[-1]
    pos *= ln[-1]; lo, hi = 0, len(ln) - 1
    while hi - lo > 1:
        i = (hi + lo) // 2
        if pos > ln[i]: lo = i
        elif pos < ln[i]: hi = i
        else: return pts[i]
    f = (pos - ln[lo]) / (ln[hi] - ln[lo])
    return pts[lo] + (pts[hi] - pts[lo]) * f

def shape_matrix(sh):
    pts = (1.0 + sh['pts']) * 0.5
    d = pts[-1] - pts[0]; L = math.hypot(d[0], d[1]); ang = math.atan2(d[0], d[1])
    tr = np.eye(4); sc = np.eye(4)
    if sh['cls'] == 1:      # root
        tr[3, 0] -= pts[0][0]; tr[3, 1] -= pts[0][1]; s = 1.0 / L; sc[0, 0] = sc[1, 1] = sc[2, 2] = s
        return tr @ euler(0, 0, ang) @ sc
    tr[3, 0] += pts[0][0]; tr[3, 1] += pts[0][1]; sc[0, 0] = sc[1, 1] = sc[2, 2] = L
    return sc @ euler(0, 0, -ang) @ tr

def prep_models(models):
    out = {}
    for name, b in models.items():
        for sh in b['shapes']:
            if sh['cls'] in (0, 1): sh['mtx'] = DM.of(shape_matrix(sh))
            elif sh['cls'] == 2:
                pts = (1.0 + sh['pts']) * 0.5; pts = pts - pts[0]
                seg = np.hypot(*(np.diff(pts, axis=0, prepend=pts[:1])).T)
                sh['route'] = (pts, np.cumsum(seg))
        for i, me in enumerate(b['meshes']):
            r, g, bl, a = me['color']
            me['hsla'] = np.array([1, 1, 1, 1.0]) if me['vc'] is not None else np.array(list(rgb2hsl(r, g, bl)) + [a])
            me['usealpha'] = a < 1 or (me['vc'] is not None and ((me['vc'] >> 24) != 255).any())
            me['bounds'] = (me['v'][:, 0].min(), me['v'][:, 1].min(), me['v'][:, 0].max(), me['v'][:, 1].max())
        def mk(gid, meshes, shapes):
            g = dict(id=gid, meshes=[b['meshes'][i] for i in meshes], model=name)
            sh = [b['shapes'][i] for i in shapes]
            g['anchors'] = [s['mtx'] for s in sh if s['cls'] == 0]
            g['routes'] = [s['route'] for s in sh if s['cls'] == 2]
            roots = [s['mtx'] for s in sh if s['cls'] == 1]
            g['root'] = roots[-1] if roots else None
            if g['meshes']:
                bb = np.array([m['bounds'] for m in g['meshes']])
                ne = bb[(bb[:, 0] != bb[:, 2]) | (bb[:, 1] != bb[:, 3])]
                g['bounds'] = (ne[:, 0].min(), ne[:, 1].min(), ne[:, 2].max(), ne[:, 3].max()) if len(ne) else (0, 0, 0, 0)
            else: g['bounds'] = (0, 0, 0, 0)
            g['usealpha'] = any(m['usealpha'] for m in g['meshes'])
            return g
        whole = mk('', range(len(b['meshes'])), range(len(b['shapes'])))
        out[name] = (whole, {g['id']: mk(g['id'], g['meshes'], g['shapes']) for g in reversed(b['groups'])})
    return out

class Ent:
    pass

class World:
    def __init__(s, script='demo.msg.o', models=None):
        pak = Pak(); s.msg = read_msgo(pak.get(script)); s.bpm = s.msg['bpm']
        s.models = prep_models(models if models is not None else M.load())
        s.ents = []; s.bg0 = hsl2rgb(*s.msg['bg']); s.frozen = {}
        s.root = s._load(s.msg['root'], None)
        s.eps = {}
        for e in s.ents:
            at = re.search(r'(\w+)\.msg", line (\d+)', e.source)
            key = '%s:%s@%.2f' % (*at.groups(), e.delay + e.life) if at else ''
            if key in LAST_STEP: s.eps[e] = LAST_STEP[key] / 1000
        s.setters = [e for e in s.ents if e.ops and any(o.type == OP_SETGLOBAL for o in e.ops)]; s.bgfrozen = {}
    def _load(s, d, parent):
        e = Ent(); e.parent = parent; e.source = d['source']; e.children = []
        s.ents.append(e)
        e.group = None
        if d['model'] >= 0:
            whole, groups = s.models[s.msg['models'][d['model']]]
            e.group = groups.get(d['group'], whole) if d['group'] else whole
        e.gname = d['group']; e.vindex = d['verb']
        e.ops = None; e.flags = 0
        if d['verb'] >= 0:
            vd = s.msg['verbs'][d['verb']]
            e.ops = [Op(s.msg, od, e) for od in vd['ops']]
            fl = vd['flags']; ut = ua = False
            for o in e.ops:
                if o.type in (OP_SCALE, OP_TRANSLATE, OP_ROTATE, OP_TROUTE, OP_RROUTE, OP_MUL, OP_IDENT, OP_STORE, OP_INVERT, OP_LOAD):
                    if TEXTURE in (o.index, o.index2): ut = True
                    if COLOR in (o.index, o.index2): ua = True
            if not fl and e.group:
                fl = VF['COLOR']
                if ua or e.group['usealpha']: fl |= VF['ALPHA']
                if ut: fl |= VF['TEXTURE'] | VF['ALPHA']
            e.flags = fl
        e.anchor = d['bud']; e.back = d['back']
        if e.back and parent:
            s.ents.remove(e); s.ents.insert(s.ents.index(parent), e)
        e.root_m = e.group['root'] if (e.group and e.group['root'] is not None) else I4
        e.anchor_m = I4
        e.delay = fget(d['delay']); e.focus = fget(d['focus']); e.life = fget(d['lifespan'])
        for i, cd in enumerate(d['children']):
            c = s._load(cd, e); e.children.append(c)
            if e.group and e.group['anchors']:
                a = (i if c.anchor == -1 else c.anchor) % len(e.group['anchors'])
                c.anchor_m = e.group['anchors'][a]
        return e
    def alive(s, e, t):
        tl = t - e.delay
        return tl >= 0 and not (e.life and tl >= e.life)
    def aside(s, e, t):
        """state of e at another time, and what it set; must not touch the background colour of the frame in work"""
        save = s.cache, s.glob; s.cache, s.glob = {}, {}
        r = s.state(e, t), s.glob
        s.cache, s.glob = save
        return r
    def state(s, e, t):
        """matrices [0..17] + camera vec of entity e as the original would hold them at global time t"""
        key = (id(e), t)
        c = s.cache.get(key)
        if c is not None: return c
        tl = t - e.delay
        if tl < 0:
            m = [I4] * 18; m[ROOT] = e.root_m; m[ANCHOR] = e.anchor_m; r = (m, np.array([0, 0, 0, 1.0]))
        elif e.life and tl >= e.life:
            fk = id(e)
            if fk not in s.frozen: s.frozen[fk] = s.aside(e, e.delay + e.life - s.eps.get(e, EPS))[0]
            r = s.frozen[fk]
        else:
            m = [I4] * 18; m[ROOT] = e.root_m; m[ANCHOR] = e.anchor_m
            p = e.parent
            if p is not None:
                if not (p.life and tl >= p.life): pm = s.state(p, t)[0]
                else:
                    fk = (id(e), 'p')
                    if fk not in s.frozen: s.frozen[fk] = s.aside(p, e.delay + p.life - s.eps.get(p, EPS))[0][0]
                    pm = s.frozen[fk]
                m[9:18] = pm[0:9]
            if e.ops is not None:
                for o in e.ops: o.apply(m, tl, s.glob)
            else:
                m[MODEL] = m[ROOT] @ m[ANCHOR] @ m[PARENT]; m[MODELCAM] = m[MODEL]
            cam = np.array([0, 0, 0, 1.0])
            if tl < e.focus:
                x = tl / e.focus; x = x / 0.25 if x < 0.25 else (1.0 if x < 0.75 else (1 - x) / 0.25); cam[0] = x * x
            r = (m, cam @ m[CAMERA].f())
        s.cache[key] = r
        return r
    def frame(s, t):
        """returns dict: bg, cam (zoom, angle, pos, tilt), draw list [(ent, model34, colormtx, grow)]"""
        s.cache = {}; s.glob = {}
        live = []
        for e in s.ents:
            if s.alive(e, t): live.append((e,) + s.state(e, t))
        # camera, msg.cpp UpdateCam
        weight = 0.0; angle = 0.0
        for e, m, cam in live:
            uw = min(max(cam[1], 0), 1)
            if uw > 0:
                mc = m[MODELCAM].a; up = (float(mc[4]), float(mc[5]))
                a = math.atan2(-up[0], up[1])
                if not weight: angle = a
                else:
                    fa = (angle / (2 * math.pi)) % 1.0; fb = (a / (2 * math.pi)) % 1.0; d = fb - fa
                    if d < -0.5: d += 1
                    if d > 0.5: d -= 1
                    angle += d * 2 * math.pi * uw
                weight += uw
        dc = D(math.cos(angle)); ds = (1 - dc * dc).sqrt() * (1 if math.sin(angle) >= 0 else -1); Z = D(0); O = D(1)
        drot = DM([dc, -ds, Z, Z, ds, dc, Z, Z, Z, Z, O, Z, Z, Z, Z, O]); dinv = DM([dc, ds, Z, Z, -ds, dc, Z, Z, Z, Z, O, Z, Z, Z, Z, O])
        weight = zoom = tilt = 0.0; counted = 0
        px = py = dweight = D(0)       # a float sum of the weights rounds, and zoomed in 1e29 times that moves the camera off the picture
        for e, m, cam in live:
            bw = min(max(cam[0], 0), 1)
            if bw > 0:
                x0, y0, x1, y1 = [D(float(v)) for v in (e.group['bounds'] if e.group else (0, 0, 1, 1))]
                a = (m[MODELCAM].m34() @ drot).a
                xs = [x * a[0] + y * a[4] + a[12] for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1))]
                ys = [x * a[1] + y * a[5] + a[13] for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1))]
                bx0, bx1, by0, by1 = min(xs), max(xs), min(ys), max(ys)
                weight += bw; dweight += D(bw)
                sz = max(float(bx1 - bx0) / ASPECT, float(by1 - by0))
                zoom += (math.log(sz) if sz > 0 else -1e9) * bw
                cx, cy = (bx0 + bx1) / 2, (by0 + by1) / 2; b = dinv.a
                px += (cx * b[0] + cy * b[4] + b[12]) * D(bw); py += (cx * b[1] + cy * b[5] + b[13]) * D(bw)
                tilt += min(max(cam[2], 0), 1); counted += 1
        if weight > 0:
            zoom = math.exp(zoom / weight); px /= dweight; py /= dweight; tilt /= counted
        else: zoom = float('nan')
        if not zoom: zoom = 1.0
        bg = s.glob.get('bg')
        if bg is None:      # nobody alive sets it: the value the last setter left behind
            best = None
            for e in s.setters:
                td = e.delay + e.life
                if e.life and td <= t and (best is None or td > best[0]): best = (td, e)
            if best is None: bg = s.bg0
            else:
                if id(best[1]) not in s.bgfrozen: s.bgfrozen[id(best[1])] = s.aside(best[1], best[0] - s.eps.get(best[1], EPS))[1].get('bg', s.bg0)
                bg = s.bgfrozen[id(best[1])]
        return dict(t=t, bg=bg, zoom=zoom, angle=angle, pos=(px, py), tilt=tilt, live=live, focus=counted)
    def rel(s, fr, m):
        """entity MODEL matrix -> float matrix giving q = (p - campos) / zoom (camera-relative, benign numbers)"""
        a = m.a; z = D(fr['zoom']); px, py = fr['pos']
        r = np.zeros((4, 4))
        r[0] = float(a[0] / z), float(a[1] / z), float(a[2]), 0
        r[1] = float(a[4] / z), float(a[5] / z), float(a[6]), 0
        r[2] = float(a[8] / z), float(a[9] / z), float(a[10]), 0
        r[3] = float((a[12] - px) / z), float((a[13] - py) / z), float(a[14]), 1
        return r
    def viewproj(s, fr, W, H):
        """camera-relative q -> pixels, homogeneous (row vectors).  msg.cpp sAutoCam::Get with zoom 1, pos 0"""
        angle, tilt = fr['angle'], fr['tilt']
        xr, yr = math.cos(angle), math.sin(angle); sc = 0.05
        skew = rotaxis((xr, yr, 0), sc * 2 * math.pi * tilt)
        st = np.eye(4); st[3, 1] -= xr * sc * 7.07 * 0.5 * tilt; st[3, 0] += yr * sc * 7.07 * 0.5 * tilt
        rot = rotaxis((0, 0, 1), -angle)
        cam = skew @ st @ rot; cam[3, 2] = -0.5
        view = np.eye(4); view[:3, :3] = cam[:3, :3].T; view[3, :3] = -cam[3, :3] @ cam[:3, :3].T   # TransR
        proj = np.zeros((4, 4)); proj[0, 0] = 1 / ASPECT; proj[1, 1] = 1.0; proj[2, 2] = 1; proj[2, 3] = 1
        pix = np.array([[W / 2, 0, 0, 0], [0, -H / 2, 0, 0], [0, 0, 1, 0], [W / 2, H / 2, 0, 1.0]])
        return view @ proj @ pix
