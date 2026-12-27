# Readers for the PC release: masagin.pak, .msg.o scripts, .bsm models.  Throwaway planning tool.
import struct, sys
PAK = '/home/paul/.cache/masagin/pc/masagin.pak'

def hashname(n):
    h = 5381
    for c in n.encode('latin1'):
        h = (h * 33 + (c | 0x20)) & 0xffffffff
    return h

class Pak:
    def __init__(s, path=PAK):
        s.d = open(path, 'rb').read()
        tag, ver, n = struct.unpack('<4sII', s.d[:12])
        assert tag == b'FPFB'
        s.dir = {}
        for i in range(n):
            h, c, o, p, sz = struct.unpack('<5I', s.d[12 + 20 * i:32 + 20 * i])
            assert c == 0
            s.dir[h] = (o, sz)
    def get(s, name):
        o, sz = s.dir[hashname(name)]
        return s.d[o:o + sz]

class R:
    def __init__(s, d): s.d = d; s.p = 0
    def u(s, f):
        n = struct.calcsize(f); v = struct.unpack_from('<' + f, s.d, s.p); s.p += n; return v
    def i(s): return s.u('i')[0]
    def I(s): return s.u('I')[0]
    def f(s): return s.u('f')[0]
    def str(s):
        n = s.u('h')[0]; v = s.d[s.p:s.p + n].decode('latin1'); s.p += n; return v
    def fv(s): return s.u('ifff')       # funcvalue: type, a0, a1, a2

def read_msgo(d):
    r = R(d); m = {}
    m['song'] = r.str(); m['bpm'] = r.f(); m['bg'] = r.u('fff')
    m['faders'] = []
    for _ in range(r.I()):
        m['faders'].append(dict(type=r.i(), fader=r.i(), k=r.fv(), mass=r.fv(), friction=r.fv(),
                                phase=r.fv(), cycles=r.fv(), exp1=r.fv(), exp2=r.fv()))
    m['verbs'] = []
    for _ in range(r.I()):
        v = dict(flags=r.i(), ops=[])
        for _ in range(r.I()):
            o = dict(op=r.i(), index=r.i(), index2=r.i(), t0=r.fv(), t1=r.fv())
            assert r.I() == 4; o['r0'] = [r.fv() for _ in range(4)]
            assert r.I() == 4; o['r1'] = [r.fv() for _ in range(4)]
            o['flags'] = r.i(); o['fader'] = r.i()
            v['ops'].append(o)
        m['verbs'].append(v)
    m['models'] = [r.str() for _ in range(r.I())]
    def obj():
        e = dict(source=r.str(), model=r.i(), group=r.str(), verb=r.i(), bud=r.i(), back=r.i(),
                 delay=r.fv(), focus=r.fv(), lifespan=r.fv())
        e['children'] = [obj() for _ in range(r.I())]
        return e
    m['root'] = obj()
    assert r.p == len(d), (r.p, len(d))
    return m

def read_bsm(d):
    import numpy as np
    r = R(d); b = {}
    b['size'] = r.u('ff'); b['viewbox'] = r.u('ffff'); b['meshes'] = []
    for _ in range(r.I()):
        me = {}
        me['color'] = r.u('ffff')
        n = r.I(); me['v'] = np.frombuffer(r.d, '<f4', n * 3, r.p).reshape(n, 3).astype(float); r.p += 12 * n
        n2 = r.I(); assert n2 == n
        me['uv'] = np.frombuffer(r.d, '<u2', n * 2, r.p).reshape(n, 2) / 65535.0; r.p += 4 * n
        nc = r.I(); me['vc'] = np.frombuffer(r.d, '<u4', nc, r.p).copy() if nc else None; r.p += 4 * nc
        nf = r.I(); me['f'] = np.frombuffer(r.d, '<i2', nf * 3, r.p).reshape(nf, 3).astype(int); r.p += 6 * nf
        b['meshes'].append(me)
    b['shapes'] = []
    for _ in range(r.I()):
        sid = r.str(); cls = r.i(); n = r.I()
        pts = np.frombuffer(r.d, '<f4', n * 2, r.p).reshape(n, 2).astype(float); r.p += 8 * n
        b['shapes'].append(dict(id=sid, cls=cls, pts=pts))
    b['groups'] = []
    for _ in range(r.I()):
        gid = r.str()
        ms = [r.i() for _ in range(r.i())]; ss = [r.i() for _ in range(r.i())]
        b['groups'].append(dict(id=gid, meshes=ms, shapes=ss))
    assert r.p == len(d), (r.p, len(d))
    return b

if __name__ == '__main__':
    p = Pak()
    for nm in ('loader.msg.o', 'demo.msg.o'):
        m = read_msgo(p.get(nm))
        def cnt(e): return 1 + sum(cnt(c) for c in e['children'])
        print(nm, 'song', repr(m['song']), 'bpm', m['bpm'], 'bg', m['bg'], 'faders', len(m['faders']),
              'verbs', len(m['verbs']), 'models', len(m['models']), 'entities', cnt(m['root']))
        print(m['models'])
