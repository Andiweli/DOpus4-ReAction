#!/usr/bin/env python3
"""make-chest.py OUT.info [PREVIEW.png] - draws the treasure chest icon (closed / open when selected).
The icon holds 4 colour images for every Workbench and colour images (ColorIcon, FORM ICON) for OS 3.5+ and newer
icon.libraries. Needs Pillow."""
import struct, sys
from PIL import Image, ImageDraw

W, H = 46, 38
# index: colour, pen of the classic 4 colour Workbench (0 grey, 1 black, 2 white, 3 blue)
PAL = [((170, 170, 170), 0), ((20, 14, 10), 1), ((134, 78, 34), 3), ((174, 108, 52), 3), ((92, 50, 20), 1),
       ((255, 206, 64), 2), ((255, 240, 170), 2), ((190, 136, 24), 2), ((220, 40, 48), 3), ((250, 250, 250), 2),
       ((40, 150, 70), 1), ((60, 30, 14), 1)]
BG, OUT, WOOD, LIGHT, DARK, GOLD, SHINE, OLD, RED, WHITE, GREEN, INNER = range(12)

def front(d, top):
    """the lower half of the chest, from line TOP on"""
    d.rectangle((3, top, 42, 35), fill=WOOD, outline=OUT)
    for y in range(top + 4, 34, 4): d.line((5, y, 40, y), fill=DARK)
    d.line((4, top + 1, 41, top + 1), fill=LIGHT)
    for x in (7, 36): d.rectangle((x, top, x + 3, 35), fill=GOLD, outline=OUT)
    d.rectangle((3, top, 42, top + 2), fill=GOLD, outline=OUT)

def closed():
    im = Image.new('P', (W, H), BG); d = ImageDraw.Draw(im)
    d.pieslice((3, 5, 42, 33), 180, 360, fill=WOOD, outline=OUT)
    for y, x in ((9, 12), (13, 7)): d.line((x, y, 45 - x, y), fill=DARK)
    d.arc((5, 7, 40, 31), 200, 300, fill=LIGHT)
    for x in (7, 36): d.rectangle((x, 11, x + 3, 19), fill=GOLD, outline=OUT)
    front(d, 18)
    d.rectangle((19, 16, 26, 25), fill=GOLD, outline=OUT); d.rectangle((22, 19, 23, 22), fill=OUT)
    d.point((20, 17), fill=SHINE)
    # a red ribbon with holly on the lid
    d.ellipse((17, 1, 22, 6), fill=GREEN, outline=OUT); d.ellipse((23, 1, 28, 6), fill=GREEN, outline=OUT)
    d.ellipse((20, 4, 25, 9), fill=RED, outline=OUT); d.point((22, 6), fill=WHITE)
    return im

def opened():
    im = Image.new('P', (W, H), BG); d = ImageDraw.Draw(im)
    d.polygon(((6, 2), (39, 2), (42, 15), (3, 15)), fill=INNER, outline=OUT)       # lid, seen from inside
    d.line((6, 2, 39, 2), fill=LIGHT); d.line((7, 3, 38, 3), fill=WOOD)
    d.rectangle((3, 15, 42, 20), fill=INNER, outline=OUT)
    for x, y in ((6, 13), (11, 11), (16, 9), (21, 8), (26, 9), (31, 11), (35, 13), (13, 14), (19, 13), (25, 13), (29, 14), (9, 15), (33, 15)):
        d.ellipse((x, y, x + 5, y + 5), fill=GOLD, outline=OLD); d.point((x + 2, y + 1), fill=SHINE)
    d.ellipse((15, 12, 19, 16), fill=RED, outline=OUT); d.point((16, 13), fill=WHITE)
    d.ellipse((28, 12, 32, 16), fill=GREEN, outline=OUT); d.point((29, 13), fill=WHITE)
    front(d, 18)
    d.rectangle((19, 18, 26, 25), fill=GOLD, outline=OUT); d.rectangle((22, 20, 23, 22), fill=OUT)
    for x, y in ((8, 7), (37, 6), (23, 3)):                                        # sparkles
        d.line((x - 1, y, x + 1, y), fill=WHITE); d.line((x, y - 1, x, y + 1), fill=WHITE)
    return im

def planar(im):
    px = im.load(); wb = (W + 15) // 16 * 2; out = b''
    for p in (0, 1):
        for y in range(H):
            row = bytearray(wb)
            for x in range(W):
                if PAL[px[x, y]][1] >> p & 1: row[x >> 3] |= 0x80 >> (x & 7)
            out += row
    return struct.pack('>hhhhhIBBI', 0, 0, W, H, 2, 1, 3, 0, 0) + out

def chunk(name, data): return name + struct.pack('>I', len(data)) + data + (b'\0' if len(data) & 1 else b'')

def imag(im):
    pix = im.tobytes(); pal = b''.join(bytes(c) for c, _ in PAL)
    return chunk(b'IMAG', struct.pack('>BBBBBBHH', BG, len(PAL) - 1, 3, 0, 0, 4, len(pix) - 1, len(pal) - 1) + pix + pal)

a, b = closed(), opened()
gadget = struct.pack('>IhhhhHHHIIIIIHI', 0, 0, 0, W, H + 1, 6, 3, 1, 1, 1, 0, 0, 0, 0, 1)
head = struct.pack('>HH', 0xE310, 1) + gadget + struct.pack('>BBIIIIIII', 3, 0, 0, 0, 0x80000000, 0x80000000, 0, 0, 4096)
assert len(head) == 78
form = b'ICON' + chunk(b'FACE', struct.pack('>BBBBH', W - 1, H - 1, 0, 0x11, len(PAL) * 3 - 1)) + imag(a) + imag(b)
open(sys.argv[1], 'wb').write(head + planar(a) + planar(b) + b'FORM' + struct.pack('>I', len(form)) + form)
if len(sys.argv) > 2:
    o = Image.new('RGB', (W * 4 + 12, H), (170, 170, 170)); flat = [((170,)*3), (0, 0, 0), (255,)*3, (102, 136, 187)]
    for i, im in enumerate((a, b)):
        for x in range(W):
            for y in range(H):
                c = PAL[im.getpixel((x, y))]
                o.putpixel((x + i * (W + 4), y), c[0]); o.putpixel((x + (i + 2) * (W + 4), y), flat[c[1]])
    o.resize((o.width * 6, o.height * 6), 0).save(sys.argv[2])
