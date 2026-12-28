#!/usr/bin/env python3
"""shapes.py TIME... or FROM:TO:STEP > file: what the original draws at these times, as the planning engine in ~/.cache/masagin/plan
   works it out: for each shape its blend, its colour and its outline in pixels, 640x360. In 32 bits, for tools/bench/main.c on the PC:
   time, background (f), shapes; a shape: kind (0 rings, 1 the triangles of a shape partly grown), mode, alpha, shade, r, g, b at (0, 0)
   and by x and by y (f, 0..1), n; then n rings (points; x, y (f) each) or n triangles (3 times x, y, d1, d2 (f): drawn where both d > 0)"""
import os, struct, sys
sys.dont_write_bytecode = True
PLAN = os.path.expanduser('~/.cache/masagin/plan'); sys.path.insert(0, PLAN); os.chdir(PLAN)
import numpy as np
import engine as E, dump
OPAQUE, ALPHA, ADD, SUB, INVERT, MULTIPLY = range(6)

rings_of = {}
def rings(me):
    """the outline of a mesh as closed rings: the edges that its triangles, all turned the same way, do not take back"""
    if id(me) in rings_of: return rings_of[id(me)]
    v, f = me['v'], me['f']
    _, inv = np.unique(np.round(v[:, :2] * 1e6).astype(np.int64), axis=0, return_inverse=True); inv = inv.reshape(-1)
    rep = np.zeros(inv.max() + 1, int); rep[inv] = np.arange(len(v))
    g = inv[f]; p = v[rep][:, :2]; a, b, c = p[g[:, 0]], p[g[:, 1]], p[g[:, 2]]
    area = (b[:, 0] - a[:, 0]) * (c[:, 1] - a[:, 1]) - (c[:, 0] - a[:, 0]) * (b[:, 1] - a[:, 1])
    g = np.where((area < 0)[:, None], g[:, ::-1], g)[area != 0]
    e = np.concatenate([g[:, [0, 1]], g[:, [1, 2]], g[:, [2, 0]]]).astype(np.int64); e = e[e[:, 0] != e[:, 1]]
    n = len(rep); lo, hi = e.min(1), e.max(1); u, idx = np.unique(lo * n + hi, return_inverse=True)
    net = np.zeros(len(u), int); np.add.at(net, idx.reshape(-1), np.where(e[:, 0] == lo, 1, -1))
    nxt = {}
    for k in np.nonzero(net)[0]:
        i, j = divmod(int(u[k]), n)
        if net[k] < 0: i, j = j, i
        nxt.setdefault(i, []).extend([j] * abs(int(net[k])))
    out = []
    for s in list(nxt):
        while nxt[s]:
            r = [s]; k = nxt[s].pop()
            while k != s: r.append(k); k = nxt[k].pop()
            out.append(rep[r])
    rings_of[id(me)] = out
    return out

def near_clip(h):                                       # rows x*w, y*w, w
    ok = h[:, 2] > dump.NEAR
    if ok.all(): return h
    if not ok.any(): return h[:0]
    out = []
    for i in range(len(h)):
        a, b = h[i - 1], h[i]
        if ok[i - 1] != ok[i]: out.append(a + (b - a) * ((dump.NEAR - a[2]) / (b[2] - a[2])))
        if ok[i]: out.append(b)
    return np.array(out)

def picture(world, t):
    fr = world.frame(t); out = []; VF = E.VF
    for it in dump.draw_list(world, fr):
        if it[0] == 'zclear': continue
        e, me, fl, col, grow, sx, sy, ww = it
        ok = ww > dump.NEAR
        if not ok.any(): continue
        if ok.all() and (sx.max() < 0 or sx.min() > 640 or sy.max() < 0 or sy.min() > 360): continue
        plane = np.zeros((3, 3)); plane[0] = col[:3]; alpha = col[3]
        shade = me['vc'] is not None
        if shade:
            vc = me['vc'][ok]; c = np.c_[(vc >> 16) & 255, (vc >> 8) & 255, vc & 255, vc >> 24] / 255.0 * col; alpha = c[:, 3].mean()
            plane = np.linalg.lstsq(np.c_[np.ones(ok.sum()), np.clip(sx[ok], -2000, 2640), np.clip(sy[ok], -2000, 2360)], c[:, :3], rcond=None)[0]
            shade = abs(plane[1:]).max() * 640 > 1 / 255
            if not shade: plane = np.zeros((3, 3)); plane[0] = c[:, :3].mean(0)
        a = fl & (VF['ADD'] | VF['SUB'])
        mode = INVERT if a == VF['ADD'] | VF['SUB'] else ADD if a == VF['ADD'] else SUB if a else MULTIPLY if fl & VF['MUL'] else ALPHA if fl & VF['ALPHA'] and alpha < .996 else OPAQUE
        if mode in (OPAQUE, INVERT, MULTIPLY): alpha = 1
        part = False
        if grow is not None:
            g, gy, _, gw = grow; u, v = me['uv'][:, 0], me['uv'][:, 1]
            if g <= 0: continue
            d1 = np.ones(len(u)) if g >= 1 else g - u; d2 = v - .5 + np.clip((g - u) * gw, -.1, 1.1) * gy + (1 - gy) - .5
            part = (d1 <= 0).any() or (d2 < 0).any()
        if part:
            f = me['f'][ok[me['f']].all(1)]; f = f[(d1[f].max(1) > 0) & (d2[f].max(1) > 0)]
            area = (sx[f[:, 1]] - sx[f[:, 0]]) * (sy[f[:, 2]] - sy[f[:, 0]]) - (sx[f[:, 2]] - sx[f[:, 0]]) * (sy[f[:, 1]] - sy[f[:, 0]])
            f = np.where((area < 0)[:, None], f[:, ::-1], f)[area != 0]; n = len(f)
            body = np.c_[sx, sy, d1, d2][f].astype('<f4').tobytes()
        else:
            h = np.c_[sx * ww, sy * ww, ww]; body = []
            for r in rings(me):
                q = near_clip(h[r])
                if len(q) > 2: body.append(struct.pack('<i', len(q)) + (q[:, :2] / q[:, 2:]).astype('<f4').tobytes())
            n = len(body); body = b''.join(body)
        if n: out.append(struct.pack('<iifi9fi', int(part), mode, alpha, int(shade), *plane.reshape(-1), n) + body)
    return struct.pack('<ffffi', t, *fr['bg'], len(out)) + b''.join(out)

if __name__ == '__main__':
    times = []
    for a in sys.argv[1:]:
        if ':' in a: lo, hi, st = map(float, a.split(':')); times += list(np.arange(lo, hi, st))
        else: times.append(float(a))
    world = E.World()
    for t in times: sys.stdout.buffer.write(picture(world, float(t))); sys.stdout.buffer.flush()
