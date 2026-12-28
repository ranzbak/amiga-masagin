# The reference against the video of the original.
# usage: python3 -I tools/cmpvideo.py [T...]      without times: the 48 standard ones, three per scene
# Prints per time the mean absolute difference (0-255, both reduced to 160x90) of the plain reference, of the
# reference with the original's motion blur, and with blur and bloom.  Fails if the last one exceeds LIMIT.
# Writes build/cmp/T.png: plain | blur and bloom | video.
import os, sys; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import io, statistics, subprocess
import numpy as np
from PIL import Image, ImageFilter
import dump, engine

VIDEO = os.path.expanduser('~/.cache/masagin/masagin.mp4')
SCENE = 64 * 60 / 130.0
TIMES = [round((s + f) * SCENE, 2) for s in range(16) for f in (1 / 6, 1 / 2, 5 / 6)]
TIMES[10], TIMES[37] = 100.0, 370.0         # the two differences the plan asked about
OUT = os.path.join(os.path.dirname(dump.RAST), 'cmp')
N = 16                                      # sub-pictures of the original
STEP = dump.EXPO / N
SOUND = 0.0096                              # the video's sound is the song, this much later
def lag(t): return 0.015 + 0.00013 * t      # its pictures are later still, and drift; measured, see README
LIMIT = 8                                   # worst seen in 96 pictures: 7.5, see README
JITTER = 16                                 # and jump about by this many STEPs at most

def video(t):
    r = subprocess.run(['ffmpeg', '-v', 'error', '-ss', '%.4f' % (t + SOUND), '-i', VIDEO, '-frames:v', '1', '-vf',
                        'scale=640:360:flags=area:in_color_matrix=bt709', '-f', 'image2pipe', '-c:v', 'ppm', '-'], check=True, capture_output=True)
    return Image.open(io.BytesIO(r.stdout)).convert('RGB')

def bloom(im):
    """msg.cpp Paint(): 3/4 picture + 1/4 of it blurred by 8 binomial taps 3 pixels apart,
    sigma 4 pixels at the 2560x1440 the video was made from"""
    return Image.blend(im, im.filter(ImageFilter.GaussianBlur(1)), 0.25)

def small(im): return np.asarray(im.resize((160, 90), Image.BOX), float)
def diff(a, b): return np.abs(small(a) - small(b)).mean()

def compare(world, t):
    """-> lag of the video's picture in s; plain, blurred, blurred + bloom reference and the video as images"""
    v = video(t); sub = {}
    def blur(d):
        for i in range(d - N // 2, d + N // 2):
            if i not in sub: sub[i] = dump.picture(world, t - lag(t) + (i + 0.5) * STEP, 2, n=i % N)
        return Image.fromarray((sum(sub[i].astype(np.uint16) for i in range(d - N // 2, d + N // 2)) // N).astype(np.uint8))
    d = min(range(-JITTER, JITTER + 1), key=lambda d: diff(blur(d), v))
    at = t - lag(t) + d * STEP
    return t - at, Image.fromarray(dump.picture(world, at)), blur(d), bloom(blur(d)), v

if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    world = engine.World(); rows = []
    print('%8s %7s %7s %7s %7s' % ('time', 'lag ms', 'plain', 'blur', '+bloom'))
    for t in [float(x) for x in sys.argv[1:]] or TIMES:
        late, *pics, v = compare(world, t); r = [diff(p, v) for p in pics]; rows.append(r)
        im = Image.new('RGB', (1928, 360), (255, 0, 0))
        for i, p in enumerate((pics[0], pics[2], v)): im.paste(p, (644 * i, 0))
        im.save(os.path.join(OUT, '%06.2f.png' % t))
        print('%8.2f %7.0f %7.2f %7.2f %7.2f' % (t, late * 1000, *r), flush=True)
    print('%8s %7s %7.2f %7.2f %7.2f' % ('median', '', *(statistics.median(c) for c in zip(*rows))))
    bad = max(r[2] for r in rows)
    if bad > LIMIT: sys.exit('worst difference %.2f is above %g' % (bad, LIMIT))
