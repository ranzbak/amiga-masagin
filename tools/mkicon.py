#!/usr/bin/env python3
"""mkicon.py CARD.ppm: build/Masagin.info, a Workbench tool icon in the four standard colours, with a second image for selected, and build/Drawer.info."""
import struct, sys
from PIL import Image, ImageDraw
W, H = 64, 54
GREY, BLACK, WHITE, BLUE = range(4)

card = Image.open(sys.argv[1]).convert('L').crop((60, 118, 129, 174)).resize((45, 36), Image.LANCZOS)     # the m of the start card

def picture(open_):
    im = Image.new('P', (W, H), GREY); d = ImageDraw.Draw(im)
    d.rounded_rectangle([0, 0, W-1, H-1], 5, fill=WHITE if open_ else BLACK, outline=BLACK)
    im.paste(BLACK if open_ else WHITE, (9, 6), card.point(lambda v: 255 if v > 120 else 0).convert('1'))
    d.rectangle([7, 45, 56, 47], fill=BLUE); return im

def image(im):
    px, o = im.load(), struct.pack('>5hLBBL', 0, 0, W, H, 2, 1, 3, 0, 0)
    for p in range(2):
        for y in range(H):
            row = [px[x, y] >> p & 1 if x < W else 0 for x in range((W+15)//16*16)]
            o += bytes(int(''.join(map(str, row[i:i+8])), 2) for i in range(0, len(row), 8))
    return o

a, b = picture(False), picture(True)
NOWHERE = 0x80000000                                            # Workbench picks the place
gadget = struct.pack('>L4h3H5LHL', 0, 0, 0, W, H+1, 6, 3, 1, 1, 1, 0, 0, 0, 0, 1)
def icon(name, kind, drawer=0, window=b'', end=b''):
    obj = struct.pack('>HH', 0xE310, 1)+gadget+struct.pack('>BB7L', kind, 0, 0, 0, NOWHERE, NOWHERE, drawer, 0, 16384)
    assert len(obj) == 78
    open(name, 'wb').write(obj+window+image(a)+image(b)+end)
icon('build/Masagin.info', 3)                                        # the tool
window = struct.pack('>4hBB7L4hH2L', 60, 40, 260, 130, 255, 255, 0, 0x0240027F, 0, 0, 0, 0, 0, 90, 40, -1, -1, 1, 0, 0)
assert len(window) == 56
icon('build/Drawer.info', 2, 1, window, bytes(6))               # its drawer in the archive
rgb = Image.new('RGB', (2*W+30, H+20), (149, 149, 149))
for i, im in enumerate((a, b)):
    im.putpalette([149, 149, 149, 0, 0, 0, 255, 255, 255, 59, 103, 162]); rgb.paste(im.convert('RGB'), (10+i*(W+10), 10))
rgb.resize((rgb.width*5, rgb.height*5), 0).save('build/icon.png')
