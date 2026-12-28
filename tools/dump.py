# The reference picture of any moment of the demo.
# usage: python3 -I tools/dump.py T OUT.ppm [W H [BLUR]]     BLUR = sub-pictures over the original's exposure, default 1
import os as _o, sys as _s; _s.path.insert(0, _o.path.dirname(_o.path.abspath(__file__)))
import numpy as np, struct, subprocess, tempfile
import engine as E
W, H = 640, 360
EXPO = 1 / 30.0             # msg.cpp Step() at 60 pictures a second, without the frame-drop option
RAST = _o.path.join(_o.path.dirname(_o.path.dirname(_o.path.abspath(__file__))), 'build', 'rast')

def mesh_color(me, colormtx):
    c = me['hsla'] @ colormtx
    r, g, b = E.hsl2rgb(c[0], min(max(c[1], 0), 1), min(max(c[2], 0), 1))
    return np.array([r, g, b, min(max(c[3], 0), 1)])

NEAR = 0.125
def project(v, mvp):
    p = np.c_[v[:, 0], v[:, 1], v[:, 2], np.ones(len(v))] @ mvp
    w = p[:, 3]
    with np.errstate(divide='ignore', invalid='ignore'):
        return p[:, 0] / w, p[:, 1] / w, w

def draw_list(world, fr, w=W, h=H):
    """yields (ent, mesh, flags, rgba, grow, sx, sy, ww) for every mesh the original would draw; ('zclear',) markers"""
    vp = world.viewproj(fr, w, h)
    for e, m, cam in fr['live']:
        if e.group is None or e.ops is None: continue
        if e.flags & E.VF['ZCLEAR1']: yield ('zclear',)
        mvp = world.rel(fr, m[E.MODEL].m34()) @ vp
        grow = np.ones(4) @ m[E.TEXTURE].f() if e.flags & E.VF['TEXTURE'] else None
        cm = m[E.COLOR].f()
        for me in e.group['meshes']:
            col = mesh_color(me, cm) if e.flags & (E.VF['COLOR'] | E.VF['ALPHA']) else np.ones(4)
            if col[3] == 0 and e.flags & E.VF['ALPHA']: continue
            sx, sy, ww = project(me['v'], mvp)
            yield (e, me, e.flags, col, grow, sx, sy, ww)

def triangles(fl, f, sx, sy, ww, c, d, w=W, h=H):
    """triangles for rast.c: f = corners, per point the place, the depth, r g b a and the two growing distances"""
    att = np.c_[sx, sy, c, d, ww]
    nearok = ww[f] > NEAR
    cross = nearok.any(axis=1) & ~nearok.all(axis=1)
    extra = []
    if cross.any():                                # clip against the near plane in homogeneous space
        hom = np.c_[sx * ww, sy * ww, ww]
        for tri in f[cross]:
            poly = []
            for k in range(3):
                i0, i1 = tri[k], tri[(k + 1) % 3]; w0, w1 = ww[i0], ww[i1]
                if w0 > NEAR: poly.append(att[i0])
                if (w0 > NEAR) != (w1 > NEAR):
                    tt = (NEAR - w0) / (w1 - w0); hp = hom[i0] + (hom[i1] - hom[i0]) * tt
                    poly.append(np.r_[hp[0] / hp[2], hp[1] / hp[2], att[i0][2:] + (att[i1][2:] - att[i0][2:]) * tt])
            for k in range(1, len(poly) - 1): extra.append(np.r_[poly[0], poly[k], poly[k + 1]])
    tv = att[f[nearok.all(axis=1)]]                 # triangles x 3 x 9
    if extra: tv = np.r_[tv, np.array(extra).reshape(-1, 3, 9)]
    x, y = tv[:, :, 0], tv[:, :, 1]
    tv = tv[(x.max(1) >= 0) & (x.min(1) <= w) & (y.max(1) >= 0) & (y.min(1) <= h)]
    rec = np.zeros((len(tv), 28), '<f4')            # flags, 3 x xy, 3 x rgba, 3 x d1 d2, 3 x w
    for i, part in enumerate((slice(0, 2), slice(2, 6), slice(6, 8), slice(8, 9))):
        rec[:, (1, 7, 19, 25)[i]:(7, 19, 25, 28)[i]] = tv[:, :, part].reshape(len(tv), 3 * (part.stop - part.start))
    rec.view('<i4')[:, 0] = fl
    return rec.tobytes()

ZCLEAR = struct.pack('<i', -1)
def shapes(world, fr, w=W, h=H, dx=0, dy=0):
    """the frame as triangles for rast.c, moved by dx, dy pixels"""
    for it in draw_list(world, fr, w, h):
        if it[0] == 'zclear': yield ZCLEAR; continue
        e, me, fl, col, grow, sx, sy, ww = it
        nv = len(me['v'])
        if me['vc'] is not None:
            vc = me['vc']
            c = np.c_[(vc >> 16) & 255, (vc >> 8) & 255, vc & 255, vc >> 24] / 255.0 * col
        else: c = np.tile(col, (nv, 1))
        d = np.ones((nv, 2))
        if grow is not None:
            # shaders.asc sMsgMaterialGrowable: distance inside the growing end and inside the edge, in texture coordinates
            g, gy, gz, gw = grow; u = me['uv'][:, 0]; v = me['uv'][:, 1]
            d[:, 0] = -0.1 - u if g <= 0 else (1.1 - u if g >= 1 else (g - u) * gz * 64)
            pos = np.clip((g - u) * gw, -0.1, 1.1)
            d[:, 1] = v - 0.5 + pos * gy + (1 - gy) - 0.5
        yield triangles(fl, me['f'], sx + dx, sy + dy, ww, c, d, w, h)

def raster(shapes, bg, ss, w=W, h=H):
    """draws shapes with rast.c, ss x ss samples a pixel: array h x w x 3 of bytes"""
    with tempfile.TemporaryDirectory() as d:
        with open(d + '/in', 'wb') as f: f.write(struct.pack('<ii3f', w, h, *bg) + b''.join(shapes))
        subprocess.run([RAST, d + '/in', d + '/out', str(ss)], check=True)
        return np.frombuffer(open(d + '/out', 'rb').read()[-3 * w * h:], np.uint8).reshape(h, w, 3)

def picture(world, t, ss=4, w=W, h=H, n=None):
    """the picture at t without blur
    n = its number among the sub-pictures of a blur: each samples at another point of the pixel, as in the original"""
    dx, dy = ((n * a % 1 - 0.5) / ss for a in (0.7549, 0.5698)) if n is not None else (0, 0)     # an even spread
    fr = world.frame(t)
    return raster(shapes(world, fr, w, h, dx, dy), fr['bg'], ss, w, h)

def blurred(world, t, n, w=W, h=H):
    """the original's motion blur: the mean of n pictures spread over the exposure"""
    return sum(picture(world, t + ((i + 0.5) / n - 0.5) * EXPO, 2, w, h, i).astype(float) for i in range(n)) / n

def write_ppm(path, pic):
    with open(path, 'wb') as f: f.write(b'P6\n%d %d\n255\n' % pic.shape[1::-1] + (pic + 0.5).astype(np.uint8).tobytes())

def render(world, t, out, ss=4, w=W, h=H): write_ppm(out, picture(world, t, ss, w, h))

if __name__ == '__main__':
    t, out, (w, h, n) = float(_s.argv[1]), _s.argv[2], ([int(x) for x in _s.argv[3:]] + [W, H, 1][len(_s.argv) - 3:])
    if n > 1: write_ppm(out, blurred(E.World(), t, n, w, h))
    else: render(E.World(), t, out, 4, w, h)
