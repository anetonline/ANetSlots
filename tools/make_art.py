#!/usr/bin/env python3
"""ANetSlots -- all the art: writes src/hd_data.c and src/hd.h.

  python3 tools/make_art.py [--png DIR] [--look]    (--png: also save the pictures, to look at; --look: only that)

Needs numpy, Pillow, DejaVu fonts and cjxl (libjxl-tools).  Everything is drawn
here, from shapes that are lit as if they were glossy.

Units: 8 to a column, 16 to a row.  A symbol is 72 x 64.
HD: one sheet of sprites and a few pictures for each size of character cell
SyncTERM's screen modes have, as JPEG XL (for SyncTERMs that decode it) and PPM
(for the rest), and a PBM mask: SyncTERM ignores a JXL's alpha.  PPM samples
are BT.709-encoded (SyncTERM decodes them so), the JXL is sRGB.
Half blocks: the same things an eighth the size."""
import hashlib, math, pathlib, subprocess, sys, tempfile, zlib
import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont
ROOT = pathlib.Path(__file__).resolve().parent.parent
CELLS = [(8, 16), (9, 16), (8, 14), (8, 8)]; SW, SH = 72, 64; S = 6          # S: pixels to a unit while drawing symbols
SANS = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'; SERIF = '/usr/share/fonts/truetype/dejavu/DejaVuSerif-Bold.ttf'

# ---------------------------------------------------------------- shapes with light on them
class Art:
    """a canvas in units; every shape is lit from the upper left, with a dark edge"""
    def __init__(self, w=SW, h=SH, s=S): self.w, self.h, self.s = w, h, s; self.im = Image.new('RGBA', (w * s, h * s), (0, 0, 0, 0))
    def mask(self, f):
        m = Image.new('L', self.im.size); f(ImageDraw.Draw(m)); return m
    def p(self, *xy): return [(x * self.s, y * self.s) for x, y in xy]
    def poly(self, *xy): return self.mask(lambda d: d.polygon(self.p(*xy), fill=255))
    def oval(self, x, y, rx, ry=None): ry = ry or rx; s = self.s; return self.mask(lambda d: d.ellipse(((x - rx) * s, (y - ry) * s, (x + rx) * s, (y + ry) * s), fill=255))
    def rect(self, x0, y0, x1, y1, r=0): s = self.s; return self.mask(lambda d: d.rounded_rectangle((x0 * s, y0 * s, x1 * s - 1, y1 * s - 1), r * s, fill=255))
    def line(self, w, *xy):
        def f(d):
            q = self.p(*xy); r = w * self.s / 2; d.line(q, fill=255, width=round(w * self.s), joint='curve')
            for x, y in q: d.ellipse((x - r, y - r, x + r, y + r), fill=255)
        return self.mask(f)
    def curve(self, w, *c, n=40):
        """a stroke along a Bezier curve"""
        pts = []
        for i in range(n + 1):
            t = i / n; q = list(c)
            while len(q) > 1: q = [((1 - t) * a[0] + t * b[0], (1 - t) * a[1] + t * b[1]) for a, b in zip(q, q[1:])]
            pts.append(q[0])
        return self.line(w, *pts)
    def text(self, x, y, t, size, font=SANS): return self.mask(lambda d: d.text((x * self.s, y * self.s), t, font=ImageFont.truetype(font, round(size * self.s)), anchor='mm', fill=255))
    def gloss(self, m, top, bottom=None, bevel=3., edge=(20, 8, 6), ew=1., shine=.8, flat=False):
        """fill the mask: top to bottom color, rounded over `bevel` units"""
        s = self.s; box = m.getbbox()
        if not box: return self
        pad = int(4 * s); box = (max(0, box[0] - pad), max(0, box[1] - pad), min(m.width, box[2] + pad), min(m.height, box[3] + pad)); c = m.crop(box); a = np.asarray(c).astype(np.float32) / 255; h, w = a.shape
        ys = np.nonzero(a.max(1) > .5)[0]; y0, y1 = (ys[0], ys[-1] + 1) if len(ys) else (0, h); t = np.clip((np.arange(h) - y0) / max(1, y1 - y0), 0, 1)[:, None, None]; bottom = bottom or tuple(int(v * .55) for v in top)
        col = np.array(top, np.float32) * (1 - t) + np.array(bottom, np.float32) * t; col = np.broadcast_to(col, (h, w, 3)).copy()
        if not flat:
            z = sum(np.asarray(c.filter(ImageFilter.GaussianBlur(bevel * s * k))).astype(np.float32) / 255 * g for k, g in ((.25, .22), (.55, .33), (1., .45))); gy, gx = np.gradient(z * a); k = bevel * s * 1.5; n = 1 / np.sqrt(gx * gx * k * k + gy * gy * k * k + 1); lx, ly, lz = -.46, -.62, .64
            dot = (-gx * k * lx - gy * k * ly + lz) * n; col = col * np.clip(.52 + .78 * dot, .3, 1.5)[..., None]; hx, hy, hz = -.25, -.36, .9; sp = np.clip((-gx * k * hx - gy * k * hy + hz) * n, 0, 1) ** 36; rim = np.clip(1 - n * 1.02, 0, 1)
            sp = sp * (z < .93) + 0; col = col + 255 * shine * np.clip(sp - .35, 0, 1)[..., None] * 1.1 + 40 * rim[..., None] * (dot > .7)[..., None]
        if ew > 0:
            e = c.filter(ImageFilter.MaxFilter(max(1, int(ew * s)) * 2 + 1)); el = Image.new('RGBA', c.size, edge + (0,)); el.putalpha(e); self.im.alpha_composite(el, box[:2])
        out = Image.fromarray(np.clip(col, 0, 255).astype(np.uint8)).convert('RGBA'); out.putalpha(c); self.im.alpha_composite(out, box[:2]); return self
    def flat(self, m, c, ew=0): return self.gloss(m, c, c, flat=True, ew=ew)
    def glow(self, m, c, r=5., g=1.): b = m.filter(ImageFilter.GaussianBlur(r * self.s)); b = b.point(lambda v: min(255, int(v * g))); l = Image.new('RGBA', self.im.size, c + (0,)); l.putalpha(b); l.alpha_composite(self.im); self.im = l; return self
    def light(self, m, c, r=1.5, g=1.): b = m.filter(ImageFilter.GaussianBlur(r * self.s)).point(lambda v: min(255, int(v * g))); l = Image.new('RGBA', self.im.size, c + (0,)); l.putalpha(b); self.im.alpha_composite(l); return self
    def turn(self, deg, x=None, y=None): self.im = self.im.rotate(deg, Image.BICUBIC, center=((x if x is not None else self.w / 2) * self.s, (y if y is not None else self.h / 2) * self.s)); return self
def cut(a, b): return ImageChops.subtract(a, b)
def both(a, b): return ImageChops.darker(a, b)
def join(*m):
    o = m[0]
    for q in m[1:]: o = ImageChops.lighter(o, q)
    return o
def star(x, y, r, r2, n=5, a0=-90): return [(x + (r if i % 2 == 0 else r2) * math.cos(math.radians(a0 + i * 180 / n)), y + (r if i % 2 == 0 else r2) * math.sin(math.radians(a0 + i * 180 / n))) for i in range(2 * n)]
GOLD, GOLD2 = (255, 214, 92), (176, 100, 20)
def word(a, t, y, size, top=(255, 250, 220), bottom=(255, 200, 60), edge=(120, 16, 10), ew=1.8): return a.gloss(a.text(a.w / 2, y, t, size), top, bottom, bevel=1.2, edge=edge, ew=ew, shine=.4)

# ---- Lucky Sevens
def cherries(a):
    a.gloss(a.curve(2.2, (25, 40), (27, 22), (44, 10)), (120, 190, 60), (50, 110, 30), 1, ew=.8).gloss(a.curve(2.2, (48, 42), (50, 26), (44, 10)), (120, 190, 60), (50, 110, 30), 1, ew=.8)
    a.gloss(both(a.oval(54, 6, 15, 12), a.oval(55, 18, 16, 12)), (110, 210, 70), (30, 120, 40), 2)
    a.gloss(a.oval(24, 44, 13.5), (255, 60, 56), (170, 6, 26), 6).gloss(a.oval(49, 46, 13.5), (255, 50, 50), (160, 4, 24), 6)
    for x, y in ((19, 38), (44, 40)): a.light(a.oval(x, y, 3.2, 2.2), (255, 235, 235), .8)
def lemon(a):
    a.gloss(join(a.oval(36, 33, 23, 17.5), a.oval(13, 36, 5, 4), a.oval(58, 30, 5.5, 4.5)), (255, 240, 70), (232, 150, 6), 8); a.light(a.oval(28, 24, 8, 3), (255, 255, 225), 1.4); a.gloss(both(a.oval(50, 9, 13, 10), a.oval(54, 17, 14, 10)), (120, 214, 70), (36, 126, 40), 2)
def plum(a):
    a.gloss(a.oval(36, 36, 20, 20), (178, 92, 240), (72, 20, 130), 8); a.light(a.curve(1.3, (37, 17), (27, 34), (36, 54)), (60, 10, 110), .5, .8); a.light(a.oval(27, 27, 5, 7), (240, 220, 255), 1.6)
    a.gloss(a.curve(2.6, (37, 18), (37, 10), (42, 6)), (150, 100, 50), (90, 50, 20), 1); a.gloss(both(a.oval(52, 7, 12, 9), a.oval(54, 14, 13, 9)), (120, 214, 70), (36, 126, 40), 2)
def grapes(a):
    a.gloss(a.curve(2.6, (36, 16), (36, 9), (42, 5)), (150, 100, 50), (90, 50, 20), 1); a.gloss(a.poly((36, 13), (24, 4), (18, 12), (22, 17), (30, 20)), (120, 214, 70), (36, 126, 40), 2)
    for r, (y, xs) in enumerate(((22, (20, 31, 42, 53)), (31.5, (25.5, 36.5, 47.5)), (41, (31, 42)), (50.5, (36.5,)))):
        for x in xs: a.gloss(a.oval(x, y, 6.7), (110, 226, 90), (24, 120, 40), 3, ew=.8)
def bell(a):
    b = join(a.poly((22, 46), (25, 24), (30, 14), (42, 14), (47, 24), (50, 46)), a.oval(36, 18, 9, 9)); a.gloss(a.oval(36, 53, 6, 5), (250, 190, 70), (150, 80, 20), 2); a.gloss(a.oval(36, 8, 4), GOLD, GOLD2, 1.5)
    a.gloss(b, (255, 222, 90), (214, 128, 20), 6); a.gloss(a.rect(16, 44, 56, 51, 3.5), (255, 226, 110), (196, 110, 20), 2.5); a.light(a.curve(2.6, (30, 40), (29, 26), (33, 16)), (255, 252, 220), 1.)
def bars(a):
    for y in (15, 32, 49): a.gloss(a.rect(9, y - 7.5, 63, y + 7.5, 4), (120, 130, 150), (28, 32, 46), 2.6); a.gloss(a.text(36, y, 'BAR', 12.5), (255, 255, 255), (255, 214, 110), 1, ew=.5, shine=.3)
def seven(a, top=(255, 74, 50), bottom=(180, 0, 20)):
    m = join(a.poly((13, 8), (59, 8), (59, 19), (42, 57), (26, 57), (42, 22), (24, 22), (22, 28), (13, 28))); a.gloss(m, (255, 236, 150), (232, 150, 30), 2, ew=2.4); a.gloss(m.filter(ImageFilter.MinFilter(int(1.8 * a.s) * 2 + 1)), top, bottom, 4, ew=0)
def wild_sevens(a):
    a.gloss(a.poly(*star(36, 32, 32, 24, 12)), (255, 170, 40), (220, 50, 20), 3); a.gloss(a.oval(36, 32, 22), (255, 226, 90), (255, 130, 20), 5); word(a, 'WILD', 33, 20)
def star_sevens(a): a.gloss(a.poly(*star(36, 30, 30, 13.5)), (255, 240, 120), (255, 150, 20), 6, ew=1.6); word(a, 'FREE', 32, 14, (255, 255, 255), (220, 240, 255), (30, 50, 150), 1.6)
# ---- Pharaoh's Gold
SAND = (24, 14, 8)
def urn(a):
    a.gloss(join(a.poly((22, 25), (50, 25), (46, 52), (40, 58), (32, 58), (26, 52)), a.oval(36, 32, 16, 12)), (90, 170, 220), (24, 70, 130), 7, SAND); a.gloss(join(a.rect(26, 14, 46, 21, 3), a.oval(36, 13, 8, 7)), (240, 226, 190), (170, 130, 80), 3, SAND)
    for y in (33, 44): a.gloss(a.rect(24 + (y > 40) * 2, y, 48 - (y > 40) * 2, y + 3.4), GOLD, GOLD2, 1, SAND, .4)
    a.gloss(a.poly((28, 9), (30, 3), (33, 8)), (240, 226, 190), (170, 130, 80), 1, SAND, .6).gloss(a.poly((39, 8), (42, 3), (44, 9)), (240, 226, 190), (170, 130, 80), 1, SAND, .6)
def ankh(a): m = join(cut(a.oval(36, 18, 12, 14), a.oval(36, 18, 5.6, 8)), a.poly((32, 28), (40, 28), (42.5, 59), (29.5, 59)), a.poly((14, 31), (36, 34), (58, 31), (58, 41), (36, 38), (14, 41))); a.gloss(m, (90, 240, 190), (10, 120, 100), 3.4, SAND, 1.4)
def eye(a):
    lid = both(a.oval(36, 44, 34, 27), a.oval(36, 12, 34, 25)); a.gloss(lid, (250, 244, 224), (214, 190, 150), 3, SAND, 2.2); a.gloss(a.oval(36, 27.5, 9.5), (50, 130, 240), (10, 40, 140), 3, SAND); a.flat(a.oval(36, 27.5, 4.2), (8, 8, 20)); a.light(a.oval(32.5, 24, 2.2), (255, 255, 255), .4)
    a.gloss(a.curve(4.2, (8, 17), (34, -2), (64, 16)), (60, 140, 250), (20, 60, 170), 1.6, SAND); a.gloss(a.curve(4., (30, 39), (29, 50), (22, 59)), (60, 140, 250), (20, 60, 170), 1.6, SAND); a.gloss(a.curve(3.8, (42, 39), (50, 56), (60, 50), (57, 43), (52, 47)), (60, 140, 250), (20, 60, 170), 1.6, SAND)
def scarab(a):
    for sx in (-1, 1):
        for y0, y1, y2 in ((26, 18, 11), (36, 36, 36), (44, 50, 57)): a.gloss(a.line(3, (36 + sx * 12, y0), (36 + sx * 21, y1), (36 + sx * 25, y2)), GOLD, GOLD2, 1.2, SAND)
    a.gloss(a.oval(36, 40, 16.5, 18), (40, 190, 210), (10, 60, 120), 6, SAND); a.gloss(a.oval(36, 22, 13, 8), (60, 210, 220), (16, 90, 140), 4, SAND); a.gloss(a.oval(36, 13, 8, 6), GOLD, GOLD2, 3, SAND); a.light(a.line(1.3, (36, 28), (36, 57)), (6, 30, 60), .3); a.gloss(a.oval(36, 6, 5), (255, 110, 60), (190, 30, 20), 2, SAND)
    a.light(a.curve(2, (26, 48), (23, 38), (29, 30)), (210, 255, 255), .8)
def cat(a):
    a.gloss(a.curve(4, (48, 56), (62, 58), (62, 44), (56, 40)), (70, 76, 100), (20, 22, 34), 2, SAND); a.gloss(join(a.poly((29, 26), (43, 26), (50, 59), (22, 59)), a.oval(36, 48, 15, 12)), (92, 98, 126), (22, 24, 38), 5, SAND)
    a.gloss(join(a.oval(36, 18, 12, 10.5), a.poly((24.5, 16), (24, 2), (33, 9)), a.poly((47.5, 16), (48, 2), (39, 9))), (100, 106, 136), (32, 34, 52), 4, SAND); a.gloss(a.rect(27, 28, 45, 33.5, 2.6), GOLD, GOLD2, 2, SAND); a.gloss(a.oval(36, 37, 3.4), (80, 230, 220), (10, 110, 130), 1.4, SAND, .7)
    for x in (31, 41): a.flat(a.oval(x, 17.5, 3, 2.2), (255, 226, 90)); a.flat(a.oval(x, 17.5, .9, 2.1), (10, 10, 10))
def jackal(a):
    a.gloss(a.poly((14, 60), (18, 44), (36, 38), (54, 44), (58, 60)), GOLD, GOLD2, 3, SAND); a.gloss(a.poly((26, 22), (47, 22), (50, 50), (22, 50)), (40, 110, 200), (14, 40, 100), 4, SAND)
    for y in (32, 38, 44): a.gloss(a.rect(23, y, 49, y + 2.4), GOLD, GOLD2, .8, SAND, .2)
    a.gloss(join(a.poly((29, 22), (27, 0), (36, 13)), a.poly((37, 13), (45, 0), (45, 22)), a.oval(37, 22, 10, 9), a.poly((30, 20), (9, 31), (8, 36), (14, 38), (36, 32))), (74, 78, 100), (14, 14, 24), 4, SAND, 1.2); a.flat(a.oval(32, 21, 3.4, 1.8), (255, 220, 80)); a.flat(a.oval(32, 21, 1.4), (10, 10, 10)); a.flat(a.oval(9.5, 32.5, 1.8), (6, 6, 10))
def pharaoh(a):
    a.gloss(a.poly((36, 2), (56, 12), (65, 58), (48, 60), (24, 60), (7, 58), (16, 12)), (255, 220, 100), (190, 110, 20), 5, SAND, 1.4); hood = a.poly((36, 2), (56, 12), (65, 58), (48, 60), (24, 60), (7, 58), (16, 12)).filter(ImageFilter.MinFilter(13))
    for i in range(8): a.gloss(both(a.rect(0, 9 + i * 6.6, 72, 12 + i * 6.6), hood), (40, 100, 220), (20, 50, 150), 1, ew=0, shine=.3)
    a.gloss(join(a.oval(36, 30, 14, 17), a.rect(28, 40, 44, 50, 3)), (255, 226, 130), (214, 140, 50), 6, SAND, 1); a.gloss(a.rect(33, 47, 39, 61, 2.5), (40, 100, 220), (20, 40, 120), 2, SAND, .8)
    for x in (29.5, 42.5): a.flat(a.oval(x, 28, 4.6, 2.3), (255, 255, 250), .5); a.flat(a.oval(x, 28, 1.9), (10, 20, 50)); a.light(a.line(1.4, (x - 5, 23.5), (x + 5, 23)), (20, 30, 90), .2)
    a.light(a.line(1.2, (36, 30), (34.5, 36), (37.5, 36)), (150, 80, 20), .4); a.gloss(a.oval(36, 41.5, 5, 1.7), (220, 90, 60), (160, 40, 30), 1, ew=.2); a.gloss(a.curve(3.4, (36, 13), (31, 9), (40, 6), (36, 1)), (80, 230, 190), (10, 130, 100), 1.3, SAND, .8)
def wild_pharaoh(a):
    for i in range(12): t = math.radians(i * 30); a.gloss(a.line(3.6, (36 + 20 * math.cos(t), 32 + 20 * math.sin(t)), (36 + 29 * math.cos(t), 32 + 29 * math.sin(t))), GOLD, GOLD2, 1.4, SAND)
    a.gloss(a.oval(36, 32, 22), (255, 150, 60), (190, 40, 16), 6, SAND, 1.4); word(a, 'WILD', 33, 19, edge=(70, 10, 6))
def pyramid(a): a.gloss(a.oval(50, 16, 10), (255, 250, 200), (255, 200, 90), 3, ew=0); a.gloss(a.poly((34, 6), (4, 54), (34, 60)), (255, 226, 130), (232, 170, 70), 3, SAND, 1.2); a.gloss(a.poly((34, 6), (34, 60), (68, 52)), (196, 124, 50), (130, 70, 24), 3, SAND, 1.2); word(a, 'BONUS', 44, 14.5, (255, 255, 255), (255, 236, 150), (120, 30, 10), 1.6)
# ---- Cosmic Cash
SPACE = (4, 6, 22)
def crystal(a): 
    for p, t, b in (([(20, 58), (12, 40), (18, 24), (28, 40), (30, 58)], (110, 200, 255), (30, 80, 200)), ([(44, 58), (46, 36), (56, 22), (61, 38), (54, 58)], (90, 180, 250), (24, 70, 190)), ([(26, 60), (22, 26), (36, 4), (49, 26), (46, 60)], (190, 240, 255), (50, 120, 240))): a.gloss(a.poly(*p), t, b, 3, SPACE, 1.1)
    a.light(a.line(1.6, (36, 6), (33, 28), (34, 58)), (255, 255, 255), .5); a.light(a.line(1, (33, 28), (23, 27)), (255, 255, 255), .5)
def emerald(a): a.gloss(a.poly((22, 8), (50, 8), (62, 22), (62, 42), (50, 56), (22, 56), (10, 42), (10, 22)), (90, 250, 150), (6, 120, 70), 5, SPACE, 1.2); a.gloss(a.poly((27, 17), (45, 17), (52, 25), (52, 39), (45, 47), (27, 47), (20, 39), (20, 25)), (170, 255, 200), (30, 190, 110), 2, (10, 120, 70), .5); a.light(a.line(2, (25, 27), (31, 21)), (255, 255, 255), .5)
def moon(a):
    a.gloss(a.oval(36, 32, 25), (240, 240, 250), (130, 136, 170), 10, SPACE, 1.2)
    for x, y, r in ((27, 24, 6), (45, 34, 7.5), (30, 43, 5), (44, 19, 3.4), (20, 35, 3), (39, 49, 3)): a.gloss(a.oval(x, y, r), (150, 156, 186), (206, 210, 228), 1.6, (110, 116, 150), .4, .2)
def planet(a):
    ring = cut(a.oval(36, 33, 34, 10), a.oval(36, 32, 24, 5.4)); a.gloss(ring, (255, 230, 160), (220, 130, 60), 1.6, SPACE); ball = a.oval(36, 32, 20.5); a.gloss(ball, (255, 160, 90), (170, 40, 90), 9, SPACE)
    for y, h, c in ((22, 3.4, (255, 206, 140)), (31, 4, (214, 90, 90)), (41, 3, (255, 180, 120))): a.light(both(a.rect(10, y, 62, y + h), ball), c, .6, .7)
    a.gloss(both(ring, a.rect(0, 33.5, 72, 64)), (255, 236, 170), (230, 140, 60), 1.6, SPACE, .9); a.light(a.oval(28, 21, 5, 3.4), (255, 240, 220), 1.4)
def rocket(a):
    a.gloss(a.poly((29, 48), (36, 64), (43, 48)), (255, 240, 120), (255, 90, 20), 2, (160, 40, 10), .8); a.gloss(a.poly((25, 34), (12, 52), (27, 50)), (255, 70, 60), (170, 10, 30), 2, SPACE).gloss(a.poly((47, 34), (60, 52), (45, 50)), (255, 70, 60), (170, 10, 30), 2, SPACE)
    b = both(a.oval(22, 32, 27, 34), a.oval(50, 32, 27, 34)); a.gloss(both(b, a.rect(0, 0, 72, 51)), (250, 252, 255), (150, 160, 190), 6, SPACE, 1.2); a.gloss(both(b, a.rect(0, 0, 72, 15)), (255, 80, 60), (190, 20, 36), 4, SPACE, .6); a.gloss(a.oval(36, 26, 6), (120, 220, 255), (20, 70, 170), 2, (90, 96, 120), 1.6)
def saucer(a):
    a.light(a.poly((26, 42), (46, 42), (58, 64), (14, 64)), (140, 255, 170), 1.5, .55); a.gloss(both(a.oval(36, 27, 15, 18), a.rect(0, 0, 72, 30)), (170, 240, 255), (50, 130, 210), 5, SPACE); a.gloss(a.oval(36, 35, 32, 11), (220, 226, 244), (80, 88, 130), 5, SPACE, 1.2); a.gloss(both(a.oval(36, 31, 18, 5.4), a.rect(0, 29, 72, 60)), (150, 160, 200), (110, 116, 160), 2, SPACE, .3)
    for i, x in enumerate((11, 23, 36, 49, 61)): a.gloss(a.oval(x, 37.5 + (1 - ((x - 36) / 26) ** 2) * 3.4, 2.9), ((255, 230, 90), (255, 110, 90))[i % 2], None, 1, SPACE, .6)
def alien(a):
    a.gloss(join(a.oval(36, 25, 21, 21), a.poly((17, 32), (55, 32), (41, 58), (31, 58)), a.oval(36, 54, 6, 6)), (170, 255, 110), (40, 150, 50), 8, SPACE, 1.4)
    for s_ in (-1, 1): e = Art(); e.gloss(e.oval(36 + s_ * 10, 31, 8.4, 5.6), (50, 40, 90), (4, 4, 14), 3, (20, 90, 30), .7); e.light(e.oval(36 + s_ * 10 - 3, 28.6, 2, 1.4), (255, 255, 255), .3); e.turn(-28 * s_ * -1, 36 + s_ * 10, 31); a.im.alpha_composite(e.im)
    a.light(a.curve(1.5, (31, 50), (36, 53), (41, 50)), (16, 80, 30), .2); a.light(a.oval(28, 12, 6, 3), (240, 255, 220), 1.4)
def wild_cosmic(a): a.gloss(a.poly(*star(36, 32, 34, 17, 8, -90)), (190, 110, 255), (70, 20, 180), 3, SPACE); a.gloss(a.oval(36, 32, 21), (120, 90, 250), (30, 10, 110), 6, SPACE); word(a, 'WILD', 33, 19.5, (255, 255, 255), (150, 240, 255), (30, 0, 90))
def comet(a):
    for w, c in ((22, (60, 110, 255)), (14, (120, 200, 255)), (7, (230, 250, 255))): a.light(a.poly((66, 2), (22 + w * .5, 40 + w * .55), (22 - w * .5, 40 - w * .55)), c, 1.6, .9)
    a.gloss(a.poly(*star(24, 38, 21, 12, 9)), (255, 250, 190), (255, 160, 40), 4, SPACE, 1.); word(a, 'BONUS', 47, 14.5, (255, 255, 255), (180, 240, 255), (20, 20, 110), 1.7)
# ---- Pirate's Plunder
SEA = (10, 12, 20)
def barrel(a):
    m = both(a.rect(14, 6, 58, 59, 9), a.oval(36, 32, 25, 40)); a.gloss(m, (214, 146, 76), (110, 58, 24), 7, SEA, 1.2)
    for x in (23, 30, 42, 49): a.light(a.curve(.9, (36 + (x - 36) * .9, 8), (36 + (x - 36) * 1.2, 32), (36 + (x - 36) * .9, 57)), (70, 34, 14), .3)
    for y in (12, 24, 38, 50): a.gloss(both(a.rect(8, y, 64, y + 4.4), m), (190, 200, 214), (70, 78, 96), 1.4, SEA, .5)
    a.gloss(a.oval(36, 33.5, 3.4), (90, 50, 24), (40, 20, 10), 1, SEA, .5)
def anchor(a): a.gloss(join(cut(a.oval(36, 11, 8), a.oval(36, 11, 3.8)), a.rect(32.6, 17, 39.4, 56), a.rect(21, 21, 51, 27, 3), a.curve(6, (13, 38), (16, 58), (36, 57)), a.curve(6, (59, 38), (56, 58), (36, 57)), a.poly((6, 43), (12, 31), (22, 41)), a.poly((66, 43), (60, 31), (50, 41))), (170, 190, 216), (50, 66, 100), 3, SEA, 1.3)
def compass(a):
    a.gloss(a.oval(36, 33, 26), GOLD, GOLD2, 4, SEA, 1.2); a.gloss(a.oval(36, 33, 20), (252, 244, 220), (216, 190, 140), 4, SEA, .6); a.gloss(cut(a.oval(36, 5, 5), a.oval(36, 5, 2)), GOLD, GOLD2, 1, SEA)
    for i in range(8): t = math.radians(i * 45); a.light(a.line(1.2, (36 + 15.5 * math.cos(t), 33 + 15.5 * math.sin(t)), (36 + 18.5 * math.cos(t), 33 + 18.5 * math.sin(t))), (90, 50, 20), .1)
    a.gloss(a.poly((47, 19), (39.5, 36), (32.5, 30)), (255, 70, 50), (190, 10, 20), 1.5, SEA, .7).gloss(a.poly((25, 47), (39.5, 36), (32.5, 30)), (80, 120, 200), (20, 40, 110), 1.5, SEA, .7); a.gloss(a.oval(36, 33, 3), GOLD, GOLD2, 1, SEA, .6)
def cutlass(a):
    a.gloss(a.curve(9, (22, 46), (48, 38), (60, 6)), (240, 246, 255), (120, 134, 170), 3, SEA, 1.2); a.light(a.curve(1.2, (26, 43), (47, 35), (56, 12)), (90, 104, 140), .3)
    a.gloss(a.line(6, (22, 46), (11, 56)), (140, 80, 40), (70, 34, 16), 2, SEA); a.gloss(a.oval(10, 57, 4.4), GOLD, GOLD2, 2, SEA); a.gloss(a.curve(3.8, (30, 54), (18, 62), (10, 56)), GOLD, GOLD2, 1.4, SEA); a.gloss(a.line(5, (15, 38), (31, 54)), GOLD, GOLD2, 2, SEA)
def helm(a):
    for i in range(8): t = math.radians(i * 45); a.gloss(a.line(4, (36, 32), (36 + 26 * math.cos(t), 32 + 26 * math.sin(t))), (200, 128, 64), (110, 56, 24), 1.6, SEA); a.gloss(a.oval(36 + 27 * math.cos(t), 32 + 27 * math.sin(t), 3.8), (230, 160, 90), (130, 70, 30), 1.6, SEA)
    a.gloss(cut(a.oval(36, 32, 20.5), a.oval(36, 32, 14.5)), (224, 150, 80), (124, 66, 28), 2.4, SEA); a.gloss(a.oval(36, 32, 7), GOLD, GOLD2, 3, SEA)
def ship(a):
    for x, h in ((22, 10), (37, 4), (52, 12)): a.gloss(a.line(2, (x, 48), (x, h)), (150, 90, 46), (90, 48, 20), 1, SEA, .6)
    a.gloss(a.poly((37, 4), (48, 7), (37, 10)), (60, 60, 80), (14, 14, 24), 1, SEA, .6)
    for x, y0, y1, w in ((21, 14, 36, 9), (37, 11, 38, 11), (52, 16, 36, 8)): a.gloss(both(a.oval(x - 4, (y0 + y1) / 2, w + 8, (y1 - y0) * .8), a.rect(x - w, y0, x + w + 5, y1)), (255, 250, 236), (200, 176, 140), 4, SEA, .9)
    a.gloss(a.poly((5, 42), (14, 46), (56, 46), (68, 38), (60, 60), (14, 60)), (190, 112, 56), (90, 42, 18), 4, SEA, 1.2); a.gloss(a.poly((8, 47), (64, 45), (63, 49), (9, 51)), GOLD, GOLD2, 1, SEA, .3)
    for x in (20, 31, 42, 53): a.flat(a.oval(x, 54, 2), (30, 14, 10))
def skull(a):
    for s_ in (-1, 1): a.gloss(join(a.line(5.4, (36 - s_ * 28, 58), (36 + s_ * 28, 40)), a.oval(36 + s_ * 29, 37, 3.8), a.oval(36 + s_ * 31, 42, 3.8), a.oval(36 - s_ * 29, 61, 3.4), a.oval(36 - s_ * 31, 56, 3.8)), (246, 240, 220), (180, 164, 130), 2, SEA)
    a.gloss(join(a.oval(36, 32, 16.5, 16), a.rect(27, 40, 45, 55, 4)), (255, 252, 238), (200, 184, 150), 6, SEA, 1.2)
    for x in (29.5, 42.5): a.gloss(a.oval(x, 34, 4.9, 5.2), (50, 20, 30), (10, 4, 8), 1, ew=0, shine=0)
    a.flat(a.poly((36, 39), (33, 44), (39, 44)), (30, 12, 16))
    for x in (32, 36, 40): a.light(a.line(1, (x, 48), (x, 54)), (90, 70, 50), .2)
    a.gloss(join(a.poly((10, 24), (22, 8), (36, 3), (50, 8), (62, 24), (36, 19)),), (66, 62, 80), (16, 14, 24), 3, SEA, 1.2); a.gloss(a.curve(2.2, (11, 24), (36, 15), (61, 24)), GOLD, GOLD2, 1, SEA, .4); a.gloss(a.oval(36, 11, 3.4), (240, 60, 60), (160, 10, 20), 1.4, SEA, .6)
def wild_pirate(a): a.gloss(a.oval(36, 32, 28), (255, 224, 110), (190, 108, 20), 4, SEA, 1.4); a.gloss(a.oval(36, 32, 23), (255, 206, 80), (206, 124, 30), 3, (130, 70, 10), .8); word(a, 'WILD', 33, 19.5, edge=(110, 30, 4))
def chest(a):
    a.gloss(a.oval(36, 25, 22, 10), (255, 236, 120), (230, 150, 30), 3, SEA)
    for x, y, c in ((22, 21, (255, 80, 80)), (33, 17, (90, 230, 255)), (45, 20, (110, 255, 140)), (53, 25, (255, 210, 80)), (39, 23, (255, 236, 130))): a.gloss(a.oval(x, y, 4), c, None, 1.6, SEA, .7)
    a.gloss(a.poly((10, 16), (14, 3), (58, 3), (62, 16), (56, 15), (16, 15)), (176, 104, 50), (100, 50, 20), 3, SEA, 1.2); a.gloss(a.rect(8, 27, 64, 59, 3), (200, 124, 62), (104, 52, 22), 4, SEA, 1.4)
    for x in (12, 55): a.gloss(a.rect(x, 27, x + 5, 59), GOLD, GOLD2, 1.4, SEA, .5)
    word(a, 'BONUS', 43.5, 13, (255, 255, 255), (255, 232, 140), (90, 30, 6), 1.5)
SYM = [[cherries, lemon, plum, grapes, bell, bars, seven, wild_sevens, star_sevens], [urn, ankh, eye, scarab, cat, jackal, pharaoh, wild_pharaoh, pyramid], [crystal, emerald, moon, planet, rocket, saucer, alien, wild_cosmic, comet], [barrel, anchor, compass, cutlass, helm, ship, skull, wild_pirate, chest]]
def jackpot(a): a.gloss(a.rect(3, 5, 69, 59, 8), (255, 226, 110), (190, 100, 10), 3, (60, 20, 4)); a.gloss(a.rect(7, 9, 65, 55, 6), (220, 20, 40), (110, 0, 30), 4, (90, 30, 0), .8); word(a, 'A-NET', 22, 14.5, (255, 255, 255), (200, 230, 255), (60, 0, 20), 1.2); word(a, 'JACKPOT', 41, 12.4, edge=(60, 0, 20), ew=1.2)
TILE = [((255, 252, 240), (226, 216, 196)), ((92, 62, 38), (60, 38, 24)), ((30, 34, 84), (12, 14, 48)), ((30, 84, 104), (12, 48, 70))]        # what's behind the symbols
def tile(m, f):
    """a symbol on its strip of reel: the strip is rounded from left to right"""
    x = np.linspace(-1, 1, SW * S); k = 1 - .34 * np.abs(x) ** 3.; c = np.array(TILE[m][0]) * (1 - .25 * np.abs(x[:, None])) + np.array(TILE[m][1]) * .25 * np.abs(x[:, None]); row = np.clip(c * k[:, None], 0, 255); bg = Image.fromarray(np.broadcast_to(row, (SH * S, SW * S, 3)).astype(np.uint8)).convert('RGBA')
    if f: a = Art(); f(a); sh = Image.new('RGBA', bg.size, (0, 0, 0, 0)); sh.putalpha(a.im.getchannel('A').filter(ImageFilter.GaussianBlur(1.6 * S)).point(lambda v: int(v * .42))); bg.alpha_composite(ImageChops.offset(sh, S, 2 * S)); bg.alpha_composite(a.im)
    return bg.convert('RGB')
def blur(tiles):
    """three symbols going by too fast to see; joins up with itself"""
    a = np.concatenate([np.asarray(t).astype(np.float32) for t in tiles]); n = 30 * S; c = np.cumsum(np.concatenate([a[-n:], a, a[:n]]), 0); o = (c[n:] - c[:-n])[n // 2:n // 2 + len(a)] / n; return [Image.fromarray(np.clip(o[i * SH * S:(i + 1) * SH * S], 0, 255).astype(np.uint8)) for i in range(3)]
# ---------------------------------------------------------------- places
rng = np.random.RandomState(7)
def shade_bg(w, h, top, bottom, s=2): t = np.linspace(0, 1, h * s)[:, None, None]; return Image.fromarray(np.broadcast_to(np.array(top) * (1 - t) + np.array(bottom) * t, (h * s, w * s, 3)).astype(np.uint8)).convert('RGBA')
def big(w, h, top, bottom): a = Art(w, h, 2); a.im = shade_bg(w, h, top, bottom); return a
def put(a, im, x, y, w=None, h=None):
    if w: im = im.resize((round(w * a.s), round(h * a.s)), Image.LANCZOS)
    a.im.alpha_composite(im, (max(0, round(x * a.s)), max(0, round(y * a.s)))) if x >= 0 and y >= 0 else a.im.paste(im, (round(x * a.s), round(y * a.s)), im)
def sym(m, i): a = Art(); SYM[m][i](a); return a.im
def bulbs(a, pts, r=2.6, c=(255, 230, 130)):
    a.light(join(*[a.oval(x, y, r * 1.8) for x, y in pts]), c, 2.2, .7)
    for x, y in pts: a.gloss(a.oval(x, y, r), (255, 252, 226), c, 1, (90, 50, 10), .6)
THEME = [dict(wall=((60, 8, 26), (22, 2, 14)), body=((226, 40, 52), (110, 6, 28)), trim=(GOLD, GOLD2), name=((255, 252, 230), (255, 196, 60)), edge=(110, 0, 20), sides=(6, 4), panel=((150, 16, 34), (74, 4, 20))),
    dict(wall=((74, 48, 24), (30, 18, 10)), body=((236, 186, 96), (150, 92, 36)), trim=((90, 230, 210), (14, 110, 120)), name=((255, 244, 180), (255, 170, 40)), edge=(80, 30, 6), sides=(6, 5), panel=((176, 116, 52), (96, 54, 22))),
    dict(wall=((20, 14, 60), (6, 4, 24)), body=((120, 76, 220), (44, 20, 120)), trim=((130, 240, 255), (30, 110, 200)), name=((230, 255, 255), (90, 200, 255)), edge=(30, 0, 100), sides=(6, 5), panel=((74, 40, 160), (30, 14, 84))),
    dict(wall=((16, 60, 78), (4, 22, 36)), body=((170, 104, 54), (82, 42, 18)), trim=(GOLD, GOLD2), name=((255, 240, 190), (240, 160, 50)), edge=(60, 20, 0), sides=(6, 5), panel=((124, 70, 32), (64, 32, 12)))]
NAMES = ['LUCKY SEVENS', "PHARAOH'S GOLD", 'COSMIC CASH', "PIRATE'S PLUNDER"]
def wall(a, m, w, h):
    """what's behind the cabinet, in its own style"""
    r = np.random.RandomState(m + 3)
    if m == 0: a.light(join(*[a.poly((w / 2, h * .1), (w / 2 + 900 * math.cos(t), h * .1 + 900 * math.sin(t)), (w / 2 + 900 * math.cos(t + .09), h * .1 + 900 * math.sin(t + .09))) for t in np.arange(0, 6.28, .2)]), (150, 20, 40), .5, .5)
    elif m == 1:
        for y in range(0, h, 23):
            for x in range(-20 * (y // 23 % 2), w, 41): a.light(cut(a.rect(x, y, x + 41, y + 23), a.rect(x + 1, y + 1, x + 40, y + 22)), (24, 12, 4), .3, .9); r.rand() < .25 and a.light(a.rect(x + 1, y + 1, x + 40, y + 22), (150, 104, 56), .5, .25)
    elif m == 2:
        for c in ((60, 40, 160), (120, 30, 120), (20, 80, 150)): a.light(a.oval(r.randint(0, w), r.randint(0, h), 110, 60), c, 34, .6)
        for _ in range(230): x, y = r.randint(0, w), r.randint(0, h); a.flat(a.oval(x, y, r.choice([.5, .7, 1.1])), (int(r.randint(170, 255)), int(r.randint(190, 255)), 255))
    else:
        for y in range(0, h, 26): a.light(a.rect(0, y, w, y + 1.2), (0, 14, 24), .3); [a.light(a.rect(x, y, x + 1, y + 26), (0, 14, 24), .3, .8) for x in range(int(r.randint(0, 90)), w, 130)]
def cabinet(m):
    t = THEME[m]; a = big(640, 368, *t['wall']); wall(a, m, 640, 368)
    a.gloss(a.rect(6, 62, 634, 366, 14), *t['body'], 7, (10, 4, 4), 1.6)                                 # the body
    a.gloss(a.rect(13, 72, 424, 280, 8), *t['trim'], 5, (20, 8, 4), 1)                                      # round the reels
    a.flat(a.rect(20, 77, 420, 275, 3), (0, 0, 0))
    a.gloss(a.rect(426, 72, 442, 280, 5), *t['panel'], 3, (10, 4, 4), 1); a.flat(a.rect(431, 92, 437, 260, 3), (8, 6, 8))      # the slot the lever runs in
    a.gloss(a.rect(444, 72, 628, 280, 8), *t['trim'], 5, (20, 8, 4), 1)
    for y0, y1 in ((79, 113), (119, 225), (231, 273)): a.flat(a.rect(450, y0, 622, y1, 4), (0, 0, 0))
    a.gloss(a.rect(16, 283, 628, 357, 8), *t['trim'], 4, (20, 8, 4), 1); a.flat(a.rect(22, 288, 622, 352, 4), (0, 0, 0))
    a.gloss(a.poly((60, 66), (92, 3), (548, 3), (580, 66)), *t['panel'], 5, (10, 4, 4), 1.6); a.glow(a.rect(120, 14, 520, 56, 20), t['edge'], 12, .4)
    bulbs(a, [(98 + i * 24.6, 8.5) for i in range(19)] + [(76 + i * 24.4, 61) for i in range(21)], 2.3, t['trim'][0])
    size = 38 if len(NAMES[m]) < 14 else 33; a.light(a.text(320, 35, NAMES[m], size, SERIF), t['name'][1], 5, .6); a.gloss(a.text(320, 35, NAMES[m], size, SERIF), *t['name'], 1.8, t['edge'], 2.2, .5)
    put(a, sym(m, t['sides'][0]), 6, 1, 72, 64); put(a, sym(m, t['sides'][1]), 562, 1, 72, 64); return a.im.convert('RGB')
def mini(m, w=100, h=222):
    """a cabinet as it stands on the casino floor, drawn 3 pixels to a unit"""
    t = THEME[m]; a = Art(w, h, 3); a.light(a.oval(w / 2, h - 6, w * .5, 5), (0, 0, 0), 3, .8)
    a.gloss(a.poly((10, 50), (w - 10, 50), (w - 6, 150), (w - 1, 162), (w - 5, h - 6), (5, h - 6), (1, 162), (6, 150)), *t['body'], 6, (8, 4, 6), 1.4)
    a.gloss(a.rect(5, 5, w - 5, 50, 12), *t['panel'], 5, (8, 4, 6), 1.4); bulbs(a, [(12 + i * (w - 24) / 6, 9.5) for i in range(7)] + [(12 + i * (w - 24) / 6, 45) for i in range(7)], 1.7, t['trim'][0])
    for i, q in enumerate(NAMES[m].split()): a.gloss(a.text(w / 2, 20 + i * 15, q, (12.4, 13.2, 13.2, 12.4)[m] if len(q) > 4 else 14.5, SERIF), *t['name'], 1, t['edge'], 1.3, .4)
    a.gloss(a.rect(12, 56, w - 12, 118, 4), *t['trim'], 3, (20, 8, 4), .8)
    for c in range(3):
        x = 16 + c * 23; k = tile(m, None).resize((66, 156)); a.im.paste(k, (round(x * 3), 61 * 3))
        for r in range(3): q = sym(m, ((6, 0, 7), (8, 6, 1), (4, 6, 5))[c][r]).resize((62, 55), Image.LANCZOS); a.im.alpha_composite(q.crop((0, 0, 62, 55)), (round(x * 3) + 2, round((60.5 + r * 17.6) * 3)))
    a.flat(a.rect(20, 124, w - 20, 137, 2), (6, 6, 10), .6); a.light(a.text(w / 2, 130.6, 'INSERT COIN' if m % 2 else 'PLAY ME', 7.6), (120, 255, 150), .25, 1.6)
    a.gloss(a.poly((8, 146), (w - 8, 146), (w - 3, 160), (3, 160)), *t['trim'], 3, (20, 8, 4), .8)
    for i, c in enumerate(((255, 80, 70), (255, 214, 80), (110, 230, 120), (100, 190, 255))): a.gloss(a.oval(22 + i * (w - 44) / 3, 152.6, 5, 3.4), c, None, 1.6, (30, 10, 10), .6)
    a.gloss(a.rect(16, 170, w - 16, h - 14, 5), *t['panel'], 4, (10, 4, 6), .8); put(a, sym(m, 6), w / 2 - 22, 173, 44, 39)
    a.gloss(a.line(3.4, (w - 3, 116), (w - 3, 84)), (220, 226, 240), (110, 116, 140), 1.4, (20, 20, 30), .5); a.gloss(a.oval(w - 5, 82, 4.6), (255, 80, 70), (170, 0, 20), 2, (40, 0, 0), .6); return a.im
def floor():
    a = big(640, 304, (64, 14, 40), (30, 6, 24))
    for i in range(9): x = 40 + i * 70; a.gloss(a.poly((x - 24, 0), (x + 24, 0), (x + 11, 34), (x, 44), (x - 11, 34)), (120, 34, 66), (60, 12, 38), 4, (20, 4, 14), .8); a.gloss(a.poly((x - 7, 0), (x + 7, 0), (x, 26)), GOLD, GOLD2, 1.5, (50, 20, 6), .5)
    a.gloss(a.rect(-10, 226, 650, 234), GOLD, GOLD2, 2, (40, 16, 6), .6)
    fl = np.zeros((70 * 2, 640 * 2, 3), np.float32); yy, xx = np.mgrid[0:140, 0:1280]; z = 1 / (yy + 46.); u = (xx - 640) * z * 9; v = 900 * z; d = np.abs((u + v) % 2 - 1) + np.abs((u - v) % 2 - 1); fl[:] = np.where((d < .62)[..., None], (196, 60, 70), np.where((d < .8)[..., None], (232, 170, 70), (92, 16, 50))); fl *= (.35 + .5 * yy / 140)[..., None]
    a.im.paste(Image.fromarray(np.clip(fl, 0, 255).astype(np.uint8)), (0, 234 * 2))
    # the vault
    a.light(a.oval(54, 285, 50, 7), (0, 0, 0), 3, .7); a.gloss(a.rect(6, 96, 104, 286, 6), (150, 158, 176), (70, 76, 96), 5, (14, 14, 22), 1.4); a.gloss(a.oval(55, 196, 44), (206, 214, 230), (90, 98, 122), 7, (20, 20, 30), 1.4); a.gloss(a.oval(55, 196, 34), (170, 178, 198), (110, 118, 142), 4, (40, 44, 58), 1)
    for i in range(8): q = math.radians(i * 45 + 22); a.gloss(a.oval(55 + 39 * math.cos(q), 196 + 39 * math.sin(q), 3), (240, 244, 255), (110, 116, 140), 1.2, (30, 30, 40), .5)
    for i in range(3): q = math.radians(i * 60 + 15); a.gloss(a.line(4.4, (55 - 24 * math.cos(q), 196 - 24 * math.sin(q)), (55 + 24 * math.cos(q), 196 + 24 * math.sin(q))), GOLD, GOLD2, 1.6, (40, 20, 6), .8)
    a.gloss(a.oval(55, 196, 8), GOLD, GOLD2, 3, (40, 20, 6), .8); a.gloss(a.rect(12, 106, 98, 138, 6), (30, 34, 50), (12, 14, 24), 2, (0, 0, 0), 1); a.light(a.text(55, 122, 'VAULT', 21), (255, 200, 80), 2.5, .8); a.gloss(a.text(55, 122, 'VAULT', 21), (255, 244, 190), (255, 190, 60), 1, (90, 40, 0), .8)
    for m in range(4): put(a, mini(m), 114 + m * 104, 66, 100, 222)
    # today's challenge
    a.light(a.oval(584, 285, 50, 7), (0, 0, 0), 3, .7); a.light(a.oval(584, 170, 60), (255, 210, 90), 26, .4); a.gloss(a.poly((546, 288), (556, 226), (612, 226), (622, 288)), (70, 90, 200), (24, 26, 90), 5, (8, 6, 24), 1.3); a.gloss(a.rect(540, 216, 628, 230, 5), GOLD, GOLD2, 3, (40, 20, 6), 1)
    a.gloss(a.poly(*star(584, 168, 50, 23)), (255, 242, 140), (255, 150, 30), 9, (90, 40, 0), 1.6); a.gloss(a.text(584, 166, 'DAILY', 22), (255, 255, 255), (220, 236, 255), 1.4, (30, 40, 140), 2); a.gloss(a.text(584, 184, 'CHALLENGE', 10.5), (255, 255, 255), (220, 236, 255), .8, (30, 40, 140), 1.6)
    a.light(a.text(584, 252, 'ONE TRY', 13), (255, 240, 170), .2, 1.8); a.light(a.text(584, 268, 'A DAY', 13), (255, 240, 170), .2, 1.8)
    a.light(a.text(320, 44, 'A - N E T   S L O T S', 27, SERIF), (255, 120, 60), 7, .9); a.gloss(a.text(320, 44, 'A - N E T   S L O T S', 27, SERIF), (255, 250, 220), (255, 190, 70), 1.6, (120, 20, 20), 1.6); return a.im.convert('RGB')
def vinnie(a, x, y, k=1.):
    """the shark himself, from the chest up, about 190 x 200 at k = 1"""
    E = (12, 8, 14)
    def tools(dy): return (lambda *q: a.poly(*[(x + u * k, y + (v + dy) * k) for u, v in q]), lambda u, v, r, r2=None: a.oval(x + u * k, y + (v + dy) * k, r * k, (r2 or r) * k), lambda w, *q: a.curve(w * k, *[(x + u * k, y + (v + dy) * k) for u, v in q]))
    P, O, C = tools(0); suit = ((-94, 200), (-86, 138), (-52, 116), (52, 116), (86, 138), (94, 200))
    a.gloss(P((-21, 92), (21, 92), (24, 128), (-24, 128)), (226, 164, 122), (170, 104, 74), 5, E, 1)                    # the neck, behind everything he wears
    a.gloss(P(*suit), (74, 78, 108), (30, 32, 52), 8, E, 1.4)
    for i in range(-8, 9): a.light(both(a.line(1 * k, (x + i * 11 * k, y + 116 * k), (x + i * 12 * k, y + 200 * k)), P(*suit)), (170, 174, 200), .3, .7)
    a.gloss(P((-27, 114), (27, 114), (0, 180)), (255, 255, 255), (206, 206, 220), 3, E, 1)
    a.gloss(P((-8, 124), (8, 124), (12, 162), (0, 178), (-12, 162)), (230, 40, 50), (130, 0, 20), 3, E, .8); a.gloss(P((-9, 119), (9, 119), (6, 131), (-6, 131)), (240, 60, 66), (160, 6, 26), 2.4, E, .8)
    for s_ in (-1, 1): a.gloss(P((s_ * 27, 108), (s_ * 3, 121), (s_ * 17, 134)), (255, 255, 255), (214, 214, 228), 2, E, .8); a.gloss(P((s_ * 52, 114), (s_ * 27, 110), (0, 182), (s_ * 34, 154)), (54, 58, 84), (28, 30, 48), 3, E, 1)
    P, O, C = tools(-6)
    for s_ in (-1, 1): a.gloss(O(40 * s_, 77, 8, 12), (240, 180, 136), (190, 116, 80), 4, E, 1); a.light(O(41 * s_, 78, 3.4, 6), (150, 80, 56), 1, .7)
    a.gloss(join(O(0, 70, 40, 40), O(0, 90, 31, 28)), (246, 190, 146), (200, 130, 92), 10, E, 1.3)
    a.gloss(C(8, (-19, 101), (0, 114), (19, 101)), (74, 22, 26), (40, 8, 14), 1, E, .5, 0); a.flat(C(4, (-17, 101.6), (0, 112), (17, 101.6)), (255, 255, 250))
    for s_ in (-1, 1): a.gloss(P((0, 89), (s_ * 9, 87), (s_ * 19, 91), (s_ * 27, 100), (s_ * 15, 99), (s_ * 5, 98), (0, 96)), (70, 48, 42), (26, 14, 14), 2.4, E, .6)
    a.gloss(O(0, 81, 9.5, 8.5), (252, 188, 146), (208, 128, 92), 4, E, .8)
    for s_ in (-1, 1): a.gloss(both(O(18 * s_, 64, 16, 14), a.rect(-99, y + 52 * k, 9999, y + 90 * k)), (60, 64, 90), (6, 6, 12), 3, (0, 0, 0), 1); a.light(a.line(2.4 * k, (x + (18 * s_ - 5) * k, y + 65 * k), (x + (18 * s_ + 3) * k, y + 57 * k)), (200, 220, 255), .6, .8)
    a.gloss(a.line(3.4 * k, (x - 41 * k, y + 54 * k), (x + 41 * k, y + 54 * k)), (40, 40, 56), None, 1, E, .4)
    a.gloss(P((-39, 46), (-35, 4), (-15, 0), (0, 7), (15, 0), (35, 4), (39, 46)), (92, 96, 132), (38, 40, 64), 7, E, 1.3); a.gloss(P((-39, 34), (39, 34), (40, 48), (-40, 48)), (220, 40, 54), (130, 6, 24), 2, E, .6); a.gloss(O(0, 49, 62, 9), (100, 104, 142), (44, 46, 72), 4, E, 1.3)
def bill(a, x, y, w=30, h=13): a.gloss(a.rect(x, y, x + w, y + h, 1.5), (150, 226, 140), (70, 150, 80), 1.5, (16, 50, 24), .7); a.gloss(a.oval(x + w / 2, y + h / 2, h * .3), (220, 250, 200), (120, 190, 120), 1, (30, 90, 40), .3)
def vault():
    a = big(640, 208, (40, 44, 62), (18, 20, 32))
    for y in range(0, 208, 26): a.light(a.rect(0, y, 330, y + 1.4), (10, 10, 18), .4); [a.light(a.rect(x + (y // 26 % 2) * 26, y, x + 1.4 + (y // 26 % 2) * 26, y + 26), (10, 10, 18), .4, .9) for x in range(0, 320, 52)]
    a.flat(a.oval(196, 104, 96), (8, 8, 14)); a.gloss(cut(a.oval(196, 104, 100), a.oval(196, 104, 84)), (200, 208, 226), (84, 92, 116), 5, (12, 12, 20), 1.4); a.light(a.oval(196, 120, 66, 60), (255, 190, 70), 16, .55); hole = a.oval(196, 104, 84)
    b = Art(640, 208, 2)
    for r, (n, y) in enumerate(((7, 160), (6, 146), (5, 132), (3, 118))):
        for i in range(n): x = 196 + (i - n / 2) * 25; b.gloss(b.poly((x + 3, y), (x + 22, y), (x + 25, y + 14), (x, y + 14)), (255, 230, 120), (196, 116, 20), 2.4, (70, 34, 4), .7)
    for i, (x, y) in enumerate(((112, 160), (112, 150), (252, 150), (254, 138))): bill(b, x + 4, y, 34, 12)
    b.im.putalpha(ImageChops.darker(b.im.getchannel('A'), hole)); a.im.alpha_composite(b.im)
    a.gloss(a.oval(52, 104, 34, 92), (190, 198, 216), (80, 88, 112), 8, (12, 12, 20), 1.4); a.gloss(a.oval(46, 104, 22, 70), (150, 158, 180), (90, 98, 122), 4, (40, 44, 58), 1)
    for i in range(3): q = math.radians(i * 60 + 10); a.gloss(a.line(4.4, (46 - 13 * math.cos(q), 104 - 30 * math.sin(q)), (46 + 13 * math.cos(q), 104 + 30 * math.sin(q))), GOLD, GOLD2, 1.6, (40, 20, 6), .8)
    a.gloss(a.oval(46, 104, 5, 9), GOLD, GOLD2, 2.4, (40, 20, 6), .8)
    a.gloss(a.rect(330, -8, 650, 220), (112, 60, 40), (58, 26, 20), 3, (16, 8, 8), 1.4)                        # Vinnie's office: panels, a window with blinds, a lamp
    for x in (346, 440, 534): a.gloss(cut(a.rect(x, 12, x + 84, 150, 3), a.rect(x + 5, 17, x + 79, 145, 2)), (134, 76, 50), (76, 38, 26), 2, (30, 12, 10), .5)
    a.gloss(a.rect(352, 20, 424, 96, 2), (30, 40, 80), (90, 60, 90), 1, (20, 10, 10), 1, 0); a.gloss(a.oval(404, 42, 9), (255, 250, 220), (230, 220, 180), 3, ew=0)
    for i in range(10): a.light(a.rect(352, 21 + i * 7.6, 424, 24.5 + i * 7.6), (20, 14, 18), .3, .9)
    vinnie(a, 498, 8); a.gloss(a.rect(332, 176, 640, 214, 3), (150, 84, 50), (70, 34, 22), 4, (20, 8, 6), 1.4)
    for i, (x, y) in enumerate(((352, 168), (355, 160), (351, 152), (394, 168), (392, 160))): bill(a, x, y, 38, 13)
    a.gloss(a.rect(560, 158, 632, 178, 3), (40, 44, 64), (16, 18, 30), 2, (0, 0, 0), 1); a.light(a.text(596, 168.6, 'VINNIE', 13), (255, 226, 130), .2, 1.8); return a.im.convert('RGB')
def street():
    a = big(640, 208, (16, 18, 46), (40, 34, 66)); r = np.random.RandomState(2)
    for _ in range(60): a.flat(a.oval(r.randint(0, 640), r.randint(0, 80), .6), (220, 226, 255))
    a.gloss(a.oval(96, 40, 20), (255, 252, 226), (220, 214, 180), 7, ew=0); a.light(a.oval(96, 40, 30), (200, 200, 230), 12, .4)
    for x, w, h in ((0, 70, 90), (74, 60, 64), (140, 80, 104)):
        a.gloss(a.rect(x, h, x + w, 180), (38, 40, 70), (24, 24, 48), 2, (8, 8, 20), 1, 0)
        for i in range(int(w // 14)):
            for j in range(int((170 - h) // 18)): r.rand() < .45 and a.flat(a.rect(x + 5 + i * 14, h + 8 + j * 18, x + 12 + i * 14, h + 18 + j * 18), (255, 214, 110))
    a.gloss(a.rect(224, -6, 648, 178), (134, 60, 50), (84, 34, 34), 1, (14, 6, 12), 1.2, 0)
    for y in range(0, 178, 12): a.light(a.rect(224, y, 640, y + 1.1), (50, 20, 24), .2); [a.light(a.rect(x + (y // 12 % 2) * 14, y, x + 1.1 + (y // 12 % 2) * 14, y + 12), (50, 20, 24), .2) for x in range(226, 640, 28)]
    a.gloss(a.rect(470, 18, 632, 74, 6), (40, 14, 50), (20, 6, 30), 3, (0, 0, 0), 1.2); a.light(a.text(551, 36, 'A-NET CASINO', 17), (255, 90, 160), 3, 1.); a.light(a.text(551, 36, 'A-NET CASINO', 17), (255, 230, 240), .2, 1.6); a.light(a.text(551, 58, 'EXIT', 15), (90, 220, 255), 3, 1.); a.light(a.text(551, 58, 'EXIT', 15), (230, 250, 255), .2, 1.6)
    a.gloss(a.rect(506, 88, 596, 178, 3), (60, 64, 88), (30, 32, 50), 3, (6, 6, 12), 1.2); a.gloss(a.oval(583, 134, 3.4), GOLD, GOLD2, 1.5)
    a.gloss(a.rect(-8, 176, 648, 216), (78, 80, 104), (40, 42, 62), 2, (10, 10, 20), 1, 0); a.light(a.oval(330, 192, 130, 14), (255, 230, 150), 7, .45); a.light(a.poly((262, 30), (282, 30), (470, 192), (190, 192)), (255, 236, 160), 8, .2)
    a.gloss(a.line(5, (252, 200), (252, 26), (272, 18)), (70, 76, 96), (34, 38, 54), 2, (6, 6, 12), 1); a.gloss(a.poly((260, 24), (284, 24), (290, 34), (254, 34)), (90, 96, 120), (50, 54, 74), 2, (6, 6, 12), .8); a.light(a.oval(272, 36, 12, 5), (255, 246, 190), 3)
    # the mugger: striped shirt, cap, mask, and your money
    X, Y = 372, 0; E = (8, 6, 12); body = a.poly((X - 50, 208), (X - 44, 122), (X - 18, 108), (X + 18, 108), (X + 44, 122), (X + 50, 208)); a.gloss(body, (244, 244, 250), (190, 190, 206), 8, E, 1.4)
    for i in range(5): a.gloss(both(a.rect(0, 118 + i * 20, 640, 128 + i * 20), body), (50, 50, 70), (24, 24, 40), 2, ew=0, shine=0)
    a.gloss(a.line(19, (X + 40, 134), (X + 76, 152), (X + 72, 112)), (240, 240, 248), (170, 170, 190), 6, E, 1.2); a.gloss(a.oval(X + 73, 101, 11), (246, 190, 146), (196, 126, 88), 4, E, 1.1)
    a.gloss(join(a.oval(X + 98, 74, 34, 31), a.poly((X + 72, 98), (X + 86, 44), (X + 104, 44), (X + 108, 60))), (222, 190, 130), (140, 100, 54), 9, E, 1.4); a.gloss(a.line(3.4, (X + 82, 52), (X + 108, 52)), (150, 90, 40), None, 1.4, E, .6); a.gloss(a.text(X + 100, 80, '$', 36), (70, 180, 90), (20, 100, 50), 1.6, (20, 50, 20), 1); bill(a, X + 80, 32, 30, 12); bill(a, X + 62, 176, 30, 12); bill(a, X - 96, 186, 30, 12)
    a.gloss(a.oval(X, 74, 31, 36), (246, 190, 146), (190, 120, 84), 9, E, 1.3); a.gloss(both(a.oval(X, 68, 32, 13), a.rect(X - 40, 56, X + 40, 82)), (40, 40, 56), (10, 10, 18), 3, E, .6, .4)
    for s_ in (-1, 1): a.flat(a.oval(X + 13 * s_, 68, 7, 5.4), (255, 255, 255)); a.flat(a.oval(X + 13 * s_ + 2.4, 68.6, 2.8), (10, 10, 16))
    a.gloss(a.oval(X + 2, 81, 6, 5), (250, 184, 142), (206, 126, 90), 3, E, .7); a.gloss(a.curve(4, (X - 14, 94), (X, 104), (X + 16, 90)), (90, 30, 34), None, 1, E, .4)
    a.gloss(join(both(a.oval(X, 50, 34, 34), a.rect(0, 0, 640, 48)), a.oval(X, 16, 6)), (60, 64, 96), (24, 26, 46), 7, E, 1.3); a.gloss(a.rect(X - 35, 42, X + 35, 55, 5), (76, 80, 116), (34, 36, 60), 3, E, 1); return a.im.convert('RGB')
# ---------------------------------------------------------------- moving parts, each on its own canvas
def ring(w, h, r, t=3, c=(255, 240, 120), e=(255, 110, 20)): a = Art(w, h, 4); a.gloss(cut(a.rect(1, 1, w - 1, h - 1, r), a.rect(1 + t, 1 + t, w - 1 - t, h - 1 - t, max(1, r - t))), c, e, 1.4, (60, 10, 0), .8); return a.im
def silhouette(im, w, h, x, y):
    """a bright line round a shape on the floor; im: the shape, drawn w x h"""
    a = Image.new('L', (w * 4, h * 4)); a.paste(im.getchannel('A').resize((x[1] * 4, y[1] * 4)).point(lambda v: 255 * (v > 200)), (x[0] * 4, y[0] * 4)); o = a
    for _ in range(3): o = o.filter(ImageFilter.MaxFilter(9))
    m = cut(o, a.filter(ImageFilter.MaxFilter(3))); r = Image.new('RGBA', a.size, (255, 236, 90, 0)); r.putalpha(m); return r
def knob(): a = Art(24, 24); a.gloss(a.oval(12, 12, 9.4), (255, 84, 70), (160, 0, 20), 6, (40, 0, 0), 1.2); a.light(a.oval(9, 8, 2.6, 2), (255, 240, 236), .6); return a.im
def coin(k):
    a = Art(24, 24); w = (10, 6.4, 2.2)[k]; a.gloss(a.oval(12, 12, w, 10), (255, 236, 130), (214, 130, 20), 3, (90, 44, 0), 1)
    if k < 2: a.gloss(a.oval(12, 12, w * .7, 7), (255, 214, 90), (230, 150, 30), 1.4, (170, 90, 10), .5); a.light(both(a.text(12, 12.4, '$', 12), a.oval(12, 12, w * .62, 7)), (140, 70, 0), .1)
    return a.im
def door(k):
    a = Art(96, 60, 5); a.gloss(a.rect(3, 2, 93, 59, 4), (196, 150, 90), (110, 72, 36), 3, SAND, .8)
    if k == 0:
        a.gloss(a.rect(12, 8, 84, 59, 3), (150, 104, 56), (90, 56, 28), 2, SAND, .8); a.gloss(a.poly((36, 12), (60, 12), (64, 24), (58, 57), (38, 57), (32, 24)), GOLD, GOLD2, 5, SAND, 1); a.gloss(a.oval(48, 21, 7, 8), (255, 226, 130), (214, 140, 50), 3, SAND, .7)
        for y in range(33, 56, 5): a.gloss(a.rect(38, y, 58, y + 2.4), (50, 110, 220), (20, 50, 150), .8, SAND, .2)
        for x in (45.4, 50.6): a.flat(a.oval(x, 20.5, 1.2), (20, 16, 40))
        for x in (20, 72): a.gloss(a.text(x, 32, ('☥', '☥')[x > 40], 24), (90, 230, 190), (10, 120, 100), 1, SAND, .7)
    elif k == 1:
        a.gloss(a.rect(12, 8, 84, 59, 3), (30, 18, 10), (60, 36, 16), 2, SAND, .8); a.light(a.oval(48, 44, 26, 12), (255, 200, 70), 6, .8)
        for r_, (n, y) in enumerate(((6, 53), (5, 46), (3, 39))):
            for i in range(n): a.gloss(a.oval(48 + (i - (n - 1) / 2) * 10.5, y, 6, 3.6), GOLD, GOLD2, 1.6, (90, 44, 0), .7)
        for x, y, c in ((30, 40, (255, 80, 80)), (66, 41, (90, 230, 255)), (48, 31, (110, 255, 140))): a.gloss(a.oval(x, y, 4), c, None, 1.6, SAND, .7)
    else:
        a.gloss(a.rect(12, 8, 84, 59, 3), (20, 26, 22), (10, 14, 12), 2, SAND, .8); a.light(a.oval(48, 34, 24, 26), (90, 220, 120), 7, .4); b = join(a.oval(48, 25, 12, 14), a.poly((34, 40), (62, 40), (68, 59), (28, 59))); a.gloss(b, (240, 232, 206), (170, 156, 120), 5, SAND, 1)
        for i in range(9): a.light(both(a.line(1.2, (24, 12 + i * 5.6), (72, 9 + i * 5.6 + (i % 2) * 5)), b), (120, 104, 74), .2, .9)
        a.gloss(a.rect(36.5, 20, 59.5, 28, 3), (40, 34, 24), (14, 12, 8), 1.4, SAND, .3)
        for x in (43, 53): a.light(a.oval(x, 24, 2.7), (255, 90, 40), 1.2, 1.); a.flat(a.oval(x, 24, 1.8), (255, 240, 120))
        for s_ in (-1, 1): a.gloss(a.line(6, (48 + s_ * 16, 46), (48 + s_ * 31, 34)), (236, 226, 196), (170, 156, 120), 2, SAND, .8)
    return a.im
WHEEL = [5, 15, 8, 30, 10, 20, 5, 50, 8, 15, 10, 100]                 # as in tools/make_strips.py
def wheel():
    a = Art(192, 192, 4); a.gloss(a.oval(96, 96, 94), (214, 146, 76), (110, 58, 24), 5, SEA, 1); a.gloss(a.oval(96, 96, 80), GOLD, GOLD2, 2, SEA, .6); cs = ((226, 50, 50), (250, 236, 200), (30, 110, 190))
    for i, v in enumerate(WHEEL):
        t0, t1 = math.radians(i * 30 - 105), math.radians(i * 30 - 75); w = both(a.oval(96, 96, 77), a.poly((96, 96), (96 + 140 * math.cos(t0), 96 + 140 * math.sin(t0)), (96 + 140 * math.cos(t1), 96 + 140 * math.sin(t1)))); c = (255, 206, 60) if v >= 50 else cs[i % 3]; a.gloss(w, c, tuple(int(q * .8) for q in c), 2, (60, 30, 10), .5, .3)
        t = (t0 + t1) / 2; a.gloss(a.text(96 + 60 * math.cos(t), 96 + 60 * math.sin(t), str(v), 20 if v < 100 else 17), (255, 255, 255), (255, 244, 210), .8, (40, 14, 6), 1.5)
    a.gloss(a.oval(96, 96, 25), GOLD, GOLD2, 5, SEA, 1); b = sym(PIRATE_, 6).resize((44 * 4, 39 * 4), Image.LANCZOS); a.im.alpha_composite(b, (74 * 4, 77 * 4)); return a.im
PIRATE_ = 3
def ball(): a = Art(16, 16); a.gloss(a.oval(8, 8, 6.4), (255, 255, 255), (170, 190, 230), 4, (10, 10, 20), 1); return a.im
def lights(y, n, x0, dx, k):
    """every other bulb of a row, burning"""
    w = 520; a = Art(w, 14, 3)
    for i in range(k, n, 2): x = x0 + i * dx - 60; a.gloss(a.oval(x, 7, 5), (255, 255, 255), (255, 246, 190), 2, (255, 190, 60), 1, 0)
    return a.im
def guest(k):
    """you, from behind, on the way to a machine"""
    a = Art(32, 64); E = (12, 8, 14); st = (0, 4, -4)[k]
    for s_ in (-1, 1): d = st * s_; a.gloss(a.line(6.6, (16 + s_ * 4, 40), (16 + s_ * 4 + d * .4, 57 - abs(d) * (s_ * st > 0) * .7)), (60, 70, 120), (26, 30, 64), 2, E, .8); a.gloss(a.oval(16 + s_ * 4 + d * .4, 60 - abs(d) * (s_ * st > 0) * .7, 4.2, 2.6), (110, 60, 34), (50, 26, 16), 1, E, .7)
    for s_ in (-1, 1): a.gloss(a.line(5, (16 + s_ * 8.6, 25), (16 + s_ * 10.6 - st * .3, 39 + st * s_ * .5)), (60, 190, 210), (16, 96, 130), 2, E, .8)
    a.gloss(join(a.rect(7.6, 21, 24.4, 43, 5)), (70, 210, 226), (18, 104, 140), 4, E, 1); a.gloss(a.oval(16, 12.6, 8, 8.6), (246, 190, 146), (196, 126, 88), 3, E, 1); a.gloss(both(a.oval(16, 11, 8.6, 9), a.rect(0, 0, 32, 15)), (120, 70, 34), (66, 34, 16), 4, E, .8); a.gloss(both(a.oval(16, 9, 9, 8), a.rect(0, 0, 32, 9)), (240, 60, 60), (160, 10, 30), 3, E, .8); return a.im

# ---------------------------------------------------------------- the small versions: one letter a half block
PAL = dict(k=((0, 0, 0), 16, 0), w=((255, 255, 255), 231, 15), s=((190, 192, 206), 251, 7), g=((104, 108, 126), 242, 8), r=((232, 40, 44), 196, 12), R=((140, 10, 30), 88, 4), o=((255, 140, 40), 208, 12), y=((255, 218, 84), 221, 14), Y=((196, 122, 24), 172, 6),
    e=((84, 214, 80), 77, 10), E=((24, 116, 44), 28, 2), c=((112, 222, 255), 117, 11), C=((20, 110, 140), 30, 3), b=((60, 124, 244), 33, 9), B=((22, 44, 136), 19, 1), p=((184, 96, 244), 135, 13), P=((84, 26, 144), 54, 5), n=((240, 190, 146), 223, 7), t=((136, 78, 36), 130, 6), T=((66, 38, 22), 235, 0),
    u=((60, 10, 34), 52, 0), U=((34, 6, 22), 233, 0), v=((40, 44, 62), 237, 8), V=((18, 20, 36), 234, 0), i=((30, 24, 74), 17, 1), m=((252, 246, 230), 230, 7), q=((82, 55, 33), 236, 0), x=((24, 27, 72), 17, 1), z=((22, 70, 90), 23, 1))
TB = 'kkkk'                                                                   # behind the small symbols: plain black, so only the symbol shows
LITTLE = [['...eEEE..|..e.e.E..|.e...e...|.rr..e...|rwrr.rr..|rrrRrwrr.|.rRRrrrR.|......RR.', '......E..|...yyyE..|..ywyyyy.|.ywyyyyyo|.yyyyyyyo|.yyyyyyoo|..yyyyoo.|...ooo...', '....tEE..|....tE...|..pppPP..|.pwppPPP.|.pppPpPP.|.pppPpPP.|.ppPPPPP.|...PPPP..', '....tE...|...EtEE..|.eEeEeEe.|.EeEeEeE.|..eEeEe..|..EeEeE..|...eEe...|....E....', '....Y....|...yyY...|..ywyyY..|..ywyyY..|..yyyyY..|.yyyyyYY.|YYYYYYYYY|....o....', '.........|.wsssssg.|.........|.wsssssg.|.........|.wsssssg.|.........|.........', '.yyyyyyyy|.yrrrrrry|.yyyyyrry|....yrry.|...yrry..|...yrry..|...yRRy..|...yyyy..', 'o..ooo..o|.oyyyyyo.|oyyyyyyyo|ooooooooo|ooooooooo|oyyyyyyyo|.oyyyyyo.|o..ooo..o', '....y....|...yyy...|yyyyyyyyy|.yyyyyyy.|.yyyyyyy.|.yyYyYyy.|.yY...Yy.|.........'],
    ['...n.n...|...nnn...|..Ynnn Y.|..bcbbB..|..yyyyY..|..bcbbB..|...yyY...|...bbB...', '...eee...|..e...C..|..e...C..|...eeC...|.eeeeeeC.|....eC...|....eC...|...eeCC..', '.bbbbbbb.|b.......b|..wwwww..|.wwbkbww.|..wwwww..|...b..b..|..b....bb|.bb......', 'y...o...y|.y.yyy.y.|..cbbbb..|yycbkbbyy|..cbkbb..|yycbkbbyy|..cbkbb..|.y.bbb.y.', '..g...g..|..ggggg..|..gygyg..|...ggg...|...yyy.g.|..gggggg.|..gggg.g.|..ggggg..', '..g..g...|..gg.gg..|..ggggg..|.gygggg..|ggggbyb..|k...byb..|...ybybY.|..yyYYYY.', '..yyyyy..|.ybybyby.|.yynnnyy.|ybnknknby|yynnnnnyy|ybynrnyby|yyyynyyyy|yby.b.yby', 'y..yyy..y|.yooooo Y|yoooooooy|ooooooooo|ooooooooo|yoooooooy|.yoooooy.|y..yyy..y', '......ww.|....yYww.|...yyYY..|..yyyYYY.|.yyyyYYYY|yyyyyYYYY|yyyyyYYYY|.........'],
    ['....w....|...wcc...|..cwccb..|..cwccb.c|c.cwccbcb|ccccccbcb|.bcccbbb.|..bcbbb..', '..eeeee..|.ewwweeE.|ewwEEEeeE|eweEEEeEE|eeeEEEeEE|eeeeeeeEE|.eeEEEEE.|..EEEEE..', '..wwsss..|.wwswssg.|wwgswwssg|wswwssgsg|wwwsgwssg|swgswssgg|.sswsggg.|..sgggg..', '...ooo...|..onooor.|..ooooor.|yy.rrrryy|.yyyyyyy.|..ooorr..|..rrrrR..|...rRR...', '....r....|...rrr...|...wws...|...bcb...|...wws...|..rwwsr..|.rrwwsrr.|...yoy...', '...ccc...|..cwccb..|.ccccccb.|.sssssgg.|syssyssyg|.ggggggg.|...eee...|..eeeee..', '..eeeee..|.eweeeeE.|.eeeeeeE.|ekkkekkkE|.ekkekkE.|..eeeeE..|..eEEeE..|...eee...', 'p...c...p|.ppcccpp.|.pPPPPPp.|cPPPPPPPc|cPPPPPPPc|.pPPPPPp.|.ppcccpp.|p...c...p', '.......cw|.....bcw.|..y.bcw..|.yyycw...|yywwyy...|.ywwyy...|yyyyyyy..|.y..y....'],
    ['..tttttt.|.ssssssss|.tntttttT|.tntttttT|.tnttkttT|.ssssssss|.tntttttT|..tttttT.', '...sss...|...s.g...|....s....|..sssss..|....g....|s...g...s|sg..g..gs|.sgggggs.', '....y....|..yyyyy..|.ymmmmmY.|ymmmmrmmY|ymmmrmmmY|ymmbmmmmY|.ymmmmmY.|..YYYYY..', '.......ws|......wss|.....wss.|....wss..|.y.wss...|.yyss....|..tyy....|.t..yy...', 't...t...t|.t.ttt.t.|..t.t.t..|.t..t..t.|tttyyyttt|.t..t..t.|..tttt t.|t...t...t', '....k....|.ww.wwwk.|.wwswwws.|.wwswwws.|ttt.tt.tt|yyyyyyyyy|.tktktkt.|..TTTTTT.', '..rrrrr..|.rrrwrrr.|yRRRRRRRy|..wwwww..|..kkwkk..|w.wwkww.w|.wwswsww.|w..www..w', '..yyyyy..|.yyyyyyY.|yyyyyyyyY|yyyyyyyyY|yyyyyyyyY|yyyyyyyyY|.yyyyyYY.|..YYYYY..', '.tttttttt|.t......t|.yryeycy.|ttttttttt|ttttttttt|ttttttttt|tyttttyt.|TTTTTTTTT']]
def pixels(g, bg): return np.array([[PAL[bg if c in '. ' else c][0] for c in r] for r in g.split('|')], np.uint8)
def nearest(a, keys=None):
    """a small picture in the hand-picked colors"""
    P = np.array([v[0] for v in PAL.values()], float); q = a.reshape(-1, 3).astype(float); l = lambda c: np.stack([c.mean(-1) * 1.4, (c[..., 0] - c[..., 2]) * .8, (c[..., 1] - (c[..., 0] + c[..., 2]) / 2) * .8], -1); return P[np.argmin(((l(q)[:, None] - l(P)[None]) ** 2).sum(-1), 1)].astype(np.uint8).reshape(a.shape)
def shrink(im, w, h): return np.array(im.convert('RGB').resize((w, h), Image.BOX))
FONT35 = dict(A='###|#.#|###|#.#|#.#', B='##.|#.#|##.|#.#|##.', C='###|#..|#..|#..|###', D='##.|#.#|#.#|#.#|##.', E='###|#..|##.|#..|###', G='###|#..|#.#|#.#|###', H='#.#|#.#|###|#.#|#.#', I='###|.#.|.#.|.#.|###', K='#.#|#.#|##.|#.#|#.#', L='#..|#..|#..|#..|###', M='#.#|###|###|#.#|#.#', N='##.|#.#|#.#|#.#|#.#', O='###|#.#|#.#|#.#|###', P='###|#.#|###|#..|#..', R='###|#.#|##.|#.#|#.#', S='###|#..|###|..#|###', T='###|.#.|.#.|.#.|.#.', U='#.#|#.#|#.#|#.#|###', V='#.#|#.#|#.#|#.#|.#.', Y='#.#|#.#|.#.|.#.|.#.')
FONT35["'"] = '#|#|.|.|.'; FONT35[' '] = '..|..|..|..|..'
# body, its dark side, the sign, letters (five rows), frame light and dark
SMALL = [dict(body='r', side='R', sign='R', ink='wwyyy', trim='y', dim='Y', word='y'), dict(body='Y', side='t', sign='B', ink='wyyyo', trim='y', dim='Y', word='y'), dict(body='p', side='P', sign='B', ink='wwccc', trim='c', dim='C', word='c'), dict(body='C', side='z', sign='T', ink='wyyyo', trim='y', dim='Y', word='y')]
class Px:
    """letters of PAL on a grid of half blocks"""
    def __init__(self, w, h, c='k'): self.g = [[c] * w for _ in range(h)]; self.w, self.h = w, h
    def box(self, x0, y0, x1, y1, c):
        for y in range(max(0, y0), min(self.h, y1 + 1)):
            for x in range(max(0, x0), min(self.w, x1 + 1)): self.g[y][x] = c
    def frame(self, x0, y0, x1, y1, c, d): self.box(x0, y0, x1, y0, c); self.box(x0, y0, x0, y1, c); self.box(x0, y1, x1, y1, d); self.box(x1, y0 + 1, x1, y1, d)
    def put(self, x, y, g):
        for j, r in enumerate(g.split('|')):
            for i, c in enumerate(r):
                if c not in '. ' and 0 <= x + i < self.w and 0 <= y + j < self.h: self.g[y + j][x + i] = c
    def word(self, t, y, ink):
        x = (self.w - sum(len(FONT35[q].split('|')[0]) + 1 for q in t) + 1) // 2
        for q in t: g = FONT35[q].split('|'); self.put(x, y, '|'.join(''.join(ink[j] if v == '#' else '.' for v in r) for j, r in enumerate(g))); x += len(g[0]) + 1
    def flat(self): return np.array([[PAL[c][0] for c in r] for r in self.g], np.uint8)
    def lit(self, keep='kwyrecbog'):
        """24-bit: the same with some light from above, on the big surfaces"""
        a = self.flat().astype(float); y = np.linspace(1.18, .8, self.h)[:, None]; k = np.array([[c in keep for c in r] for r in self.g]); return np.clip(np.where(k[..., None], a, a * y[..., None]), 0, 255).astype(np.uint8)
def small_cabinet(m):
    t = SMALL[m]; p = Px(80, 46, t['body']); p.box(0, 0, 79, 7, 'k')
    p.box(10, 0, 69, 7, t['sign'])
    for x in range(10, 70): p.g[0][x] = p.g[7][x] = (t['trim'], t['dim'])[x // 2 % 2]                              # the bulbs
    p.word(NAMES[m], 2 - (len(NAMES[m]) > 15) * 0, t['ink']); p.box(0, 8, 79, 8, t['trim']); p.box(0, 9, 0, 44, t['side']); p.box(79, 9, 79, 45, t['side']); p.box(0, 45, 79, 45, t['side'])
    p.box(3, 10, 51, 33, 'k'); p.frame(2, 9, 52, 34, t['trim'], t['dim']); p.box(53, 9, 55, 34, t['side']); p.box(54, 11, 54, 32, 'k')
    for y0, y1 in ((9, 14), (15, 28), (29, 34)): p.box(57, y0 + 1, 76, y1 - 1, 'k'); p.frame(56, y0, 77, y1, t['trim'], t['dim'])
    p.box(3, 36, 76, 43, 'k'); p.frame(2, 35, 77, 44, t['trim'], t['dim'])
    for x, i in ((0, THEME[m]['sides'][0]), (71, THEME[m]['sides'][1])): p.box(x, 0, x + 8, 7, TB[m]); p.put(x, 0, LITTLE[m][i])
    return p
EMBLEM = ['rrrrrr|....rr|...rr.|..rr..|..rr..', '.yyyy.|ybnnby|ynnnny|ybrrby|yb..by', '.eeee.|eeeeee|ekeeke|.eeee.|..ee..', '.kkkk.|kkrrkk|.wwww.|.kwwk.|..ww..']
def small_floor():
    """the casino floor, 80 x 38"""
    p = Px(80, 38, 'u')
    for x in range(80): p.box(x, 0, x, 0 if 14 <= x < 66 else 1 + (x % 10 in (3, 4, 5, 6)) + (x % 10 in (4, 5)), 'R'); (x % 10 in (4, 5)) and p.box(x, 0, x, 0 if 14 <= x < 66 else 1, 'y')
    p.box(0, 29, 79, 29, 'Y')
    for y in range(30, 38):
        for x in range(80): p.g[y][x] = 'R' if (x // 3 + y // 2) % 2 else 'U'
    p.word('A NET SLOTS', 2, 'wyyyo')
    p.box(1, 12, 12, 36, 'g'); p.box(1, 12, 12, 12, 's'); p.box(1, 12, 1, 36, 's'); p.box(12, 13, 12, 36, 'v'); p.box(2, 13, 11, 16, 'k')                  # the vault
    p.put(2, 19, '...ssss...|..sggggs..|.sg.yy.gs.|sg..yy..gs|sgyyyyyygs|sgyyyyyygs|sg..yy..gs|.sg.yy.gs.|..sggggs..|...ssss...'.replace('.g', 'gg')); p.box(2, 35, 11, 35, 'v')
    for m in range(4):
        t = SMALL[m]; x = 14 + 13 * m; p.box(x, 8, x + 11, 36, t['body']); p.box(x, 8, x, 36, t['trim'] if 0 else t['side']); p.box(x + 11, 8, x + 11, 36, t['side'])
        p.box(x, 8, x + 11, 15, t['sign'])
        for i in range(12): p.g[8][x + i] = p.g[15][x + i] = ('w', t['trim'])[i % 2]
        p.box(x + 1, 17, x + 10, 27, 'k'); p.frame(x + 1, 16, x + 10, 26, t['trim'], t['dim']); p.box(x + 2, 17, x + 9, 25, 'g')
        cs = ('rry yre err'.split(), 'yby cyc bby'.split(), 'eec cpe pec'.split(), 'wyw rcy yww'.split())[m]; bg = 'msis'[m] if m != 1 else 'T'; bg = 'k'
        for c in range(3):
            q = x + 2 + c * 3; p.box(q, 17, q + 1, 25, bg)
            for r in range(3): p.box(q, 17 + r * 3, q + 1, 18 + r * 3, cs[c][r])
        p.box(x, 27, x + 11, 28, t['trim']); p.box(x, 28, x + 11, 28, t['dim'])
        for i, c in enumerate('robe'): p.box(x + 1 + i * 3, 27, x + 1 + i * 3, 27, c)
        p.box(x + 2, 30, x + 9, 35, {0: 'R', 1: 'B', 2: 'P', 3: 'z'}[m]); p.put(x + 3, 30, EMBLEM[m]); p.box(x, 36, x + 11, 36, 'k'); p.box(x + 12, 19, x + 12, 24, 's'); p.box(x + 12, 18, x + 12, 19, 'r')
    p.put(67, 12, '.....yy.....|.....yy.....|....yyyy....|yyyyywwyyyyy|.yyyywwyyyy.|..yyyyyyyy..|...yyyyyy...|..yyyyyyyy..|..yyyYYyyy..|.yyyY..Yyyy.|.yY......Yy.'); p.box(66, 25, 79, 26, 'y'); p.box(66, 26, 79, 26, 'Y'); p.box(67, 27, 78, 35, 'B'); p.box(67, 27, 67, 35, 'b'); p.box(67, 36, 78, 36, 'k')
    return p
def disc(p, cx, cy, rx, ry, c):
    for y in range(p.h):
        for x in range(p.w):
            if ((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2 <= 1: p.g[y][x] = c
VINNIE = ('.......gggg..gggg.......|......gssgggggsggg......|......gsggggggggvg......|......gggggggggvvg......|......rrrrrrrrrrRR......|..ggssssssssssggggggvv..|.vvvvvvvvvvvvvvvvvvvvvv.|'
          '......nnnnnnnnnnnn......|.....nkkkkknnkkkkkn.....|.....nkwkkkkkkwkkkn.....|......nkkknnnnkkkn......|......nnnnnooonnnn......|......nnnttttttnnn......|......ntttttttttt n.....|......nntwwwwwwtnn......|.......nnwwwwwwnn.......|........nnnnnnnn........|'
          '......vwwnnnnnnwwv......|...vvvgvwwwrrwwwvgvvv...|..vvgvvgvvwwrrwwvvgvvgv.|.vvvgvvgvvvwrrwvvvgvvgvv|.vvvgvvggvvvrrvvvggvvgvv').replace('ttt n', 'ttnn')
def small_vault():
    """the safe on the left, Vinnie's office on the right: 80 x 26"""
    p = Px(80, 26, 'v')
    for y in range(26):
        for x in range(41):
            if y % 5 == 4 or (x + y // 5 % 2 * 5) % 10 == 9: p.g[y][x] = 'V'
    disc(p, 6.5, 12.5, 4.6, 11.6, 'g'); disc(p, 6, 12, 3.8, 10.6, 's'); disc(p, 6.5, 12.5, 2.9, 9, 'g'); p.put(4, 9, '..y..|y.y.y|.yyy.|yyYyy|.yyy.|y.y.y|..y..')
    disc(p, 24.5, 12.5, 12.9, 12.9, 'g'); disc(p, 24.2, 12.2, 12.3, 12.3, 's'); disc(p, 24.5, 12.5, 10.6, 10.6, 'k')
    for r, n in enumerate((2, 3, 4, 4)):
        for i in range(n): x = 25 - n * 2 + i * 4 + (r == 3) * 0; p.box(x - 0, 13 + r * 2, x + 2, 13 + r * 2, 'y'); p.box(x, 14 + r * 2, x + 2, 14 + r * 2, 'Y')
    p.put(17, 19, 'ee|EE'); p.put(33, 17, 'e|E')
    p.box(41, 0, 41, 25, 'k'); p.box(42, 0, 79, 21, 'q'); p.box(42, 0, 79, 0, 't')
    for x in (42, 53, 68, 79): p.box(x, 0, x, 21, 't')
    p.box(44, 3, 51, 13, 'k'); p.frame(44, 3, 51, 13, 't', 't'); p.box(45, 4, 50, 12, 'x')
    for y in (6, 9, 12): p.box(45, y, 50, y, 'V')
    p.put(48, 4, 'yy|yy'); p.put(49, 0, VINNIE)
    p.box(42, 22, 79, 22, 'o'); p.box(42, 23, 79, 23, 't'); p.box(42, 24, 79, 25, 'q'); p.put(43, 19, '..eeee..|..EwwE..|eeeeeeee|EwwEEwwE'); p.box(72, 20, 78, 22, 'k'); p.box(73, 21, 77, 21, 'y')
    return p
MUGGER = ('.....kkkkkk.....|....kggggggk....|...kggggggggk...|...kkkkkkkkkk...|...nnnnnnnnnn...|...kkkkkkkkkk...|...kwwkkkkwwk...|...kkkkkkkkkk...|...nnnnoonnnn...|...nnnnnnnnnn...|....nnkkkknn....|.....nnnnnn.....|'
          '..wwwwwwwwwwww..|.kkkkkkkkkkkkkk.|wwwwwwwwwwwwwwww|kkkkkkkkkkkkkkkk|ww.wwwwwwwwww.ww|kk.kkkkkkkkkk.kk|ww.wwwwwwwwww.ww|nn.kkkkkkkkkk...|...wwwwwwwwww...|...kkkkkkkkkk...')
def small_street():
    """behind the casino, late: 80 x 26"""
    p = Px(80, 26, 'x')
    for i, (x, y) in enumerate(((2, 2), (7, 6), (20, 3), (25, 8), (3, 10))): p.g[y][x] = 'sw'[i % 2]
    disc(p, 13.5, 4.5, 3.6, 3.6, 'm'); p.put(12, 3, 's.|..|.s')
    for x, y, w in ((0, 13, 6), (6, 10, 5), (11, 15, 6), (17, 11, 5), (22, 14, 6)):
        p.box(x, y, x + w - 1, 22, 'k')
        for v in range(y + 1, 22, 2):
            for u in range(x + 1, x + w - 1, 2):
                if (u * 7 + v * 5 + u * v) % 3 == 0: p.g[v][u] = 'y'
    p.box(28, 0, 79, 22, 'R')
    for y in range(0, 23):
        for x in range(28, 80):
            if y % 3 == 2 or (x + y // 3 % 2 * 3) % 6 == 5: p.g[y][x] = 'u'
    p.box(32, 3, 32, 22, 'g'); p.box(32, 2, 36, 2, 'g'); p.box(35, 3, 38, 3, 'y'); p.box(36, 4, 37, 4, 'w')
    p.box(60, 1, 78, 9, 'k'); p.frame(60, 1, 78, 9, 'p', 'P'); q = Px(16, 5, 'k'); q.word('SLOT', 0, 'wpppp'); p.put(62, 3, '|'.join(''.join(r) for r in q.g))
    p.box(64, 12, 74, 22, 'g'); p.box(65, 13, 73, 22, 'v'); p.box(72, 17, 72, 18, 'y')
    p.box(0, 23, 79, 23, 's'); p.box(0, 24, 79, 25, 'g'); p.put(39, 4, MUGGER)
    p.box(55, 14, 56, 17, 'w'); p.box(55, 15, 56, 15, 'k'); p.box(55, 17, 56, 17, 'k'); p.box(55, 12, 56, 13, 'n'); p.put(52, 4, '...ee...|...YY...|..yyyy..|.yyEEyy.|yyyEyyyy|yyyyEyyy|.yyEEyy.|..YYYY..')
    p.put(25, 24, 'eee|EwE'); p.put(60, 24, 'eee|EwE')
    return p
def small_wheel():
    g = Px(24, 24, '.')
    for y in range(24):
        for x in range(24):
            dx, dy = x - 11.5, y - 11.5; r = math.hypot(dx, dy); i = int(((math.degrees(math.atan2(dy, dx)) + 105) % 360) // 30)
            if r < 12: g.g[y][x] = 't' if r > 10 else 'Y' if r > 9.4 else 'y' if r < 2.6 else 'y' if WHEEL[i] >= 50 else 'rmb'[i % 3]
    return '|'.join(''.join(r) for r in g.g)
def size(im, cell, w, h): return im.resize((max(1, round(w * cell[0] / 8)), max(1, round(h * cell[1] / 16))), Image.LANCZOS)
def bt709(a): v = a.astype(np.float32) / 255; l = np.where(v <= .04045, v / 12.92, ((v + .055) / 1.055) ** 2.4); return np.clip(np.where(l < .018, 4.5 * l, 1.099 * np.power(np.maximum(l, 1e-6), .45) - .099) * 255 + .5, 0, 255).astype(np.uint8)
def few(rgb): return np.asarray(Image.fromarray(rgb).quantize(256, Image.MEDIANCUT, dither=Image.NONE).convert('RGB'))         # an uncompressed picture in 256 colors: a third of the size here
def ppm(rgb): return b'P6\n%d %d\n255\n' % (rgb.shape[1], rgb.shape[0]) + bt709(few(rgb)).tobytes()
def cjxl(rgb, d):
    with tempfile.TemporaryDirectory() as t: p = pathlib.Path(t); Image.fromarray(rgb).save(p / 'a.png'); subprocess.run(['cjxl', str(p / 'a.png'), str(p / 'a.jxl'), '-d', str(d), '-e', '7', '--num_threads=2'], check=True, capture_output=True); return (p / 'a.jxl').read_bytes()
def deflate(b): c = zlib.compressobj(9, zlib.DEFLATED, -15, 9); return c.compress(b) + c.flush()
def cstr(b):
    out = []
    for i in range(0, len(b), 100):
        t = []; r = b[i:i + 100]
        for j, c in enumerate(r): digit = j + 1 < len(r) and 48 <= r[j + 1] < 56; t.append(chr(c) if 32 <= c < 127 and c not in (34, 92, 63) else '\\%03o' % c if digit else '\\%o' % c)
        out.append('"' + ''.join(t) + '"')
    return '\n'.join(out)
def hoop(w, h): a = np.full((h, w, 3), PAL['y'][0], np.uint8); m = np.ones((h, w), bool); m[1:-1, 1:-1] = False; return (a, m), (a, m)
def main():
    png = pathlib.Path(sys.argv[sys.argv.index('--png') + 1]) if '--png' in sys.argv else None
    if png: png.mkdir(parents=True, exist_ok=True)
    tiles = [[tile(m, f) for f in SYM[m]] for m in range(4)]; jp = tile(0, jackpot); names = []                       # (id, picture, units, small, small flat)
    def add(n, im, w, h, lo=None, fl=None):
        if lo is None:
            c = np.asarray(im.convert('RGBA').resize((max(1, round(w / 8)), max(1, round(h / 8))), Image.BOX)).astype(float); pick = (n or '').startswith('PICK'); al = c[..., 3] >= (36 if pick else 110); lo = c[..., :3].astype(np.uint8); lo[:] = PAL['y'][0] if pick else lo; fl = nearest(lo); lo = (lo, al); fl = (fl, al)
        names.append((n, im.convert('RGBA'), w, h, lo, fl))
    full = lambda a: (a, np.ones(a.shape[:2], bool))
    for m in range(4):
        for i in range(9): p = pixels(LITTLE[m][i], TB[m]); add('SYMBOLS' if not m and not i else None, tiles[m][i], SW, SH, full(p), full(p))
    for m in range(4):
        order = ((6, 1, 4), (6, 0, 3), (4, 2, 6), (6, 2, 0))[m]; st = np.vstack([pixels(LITTLE[m][i], TB[m]) for i in order]).astype(float); sm = (st + np.roll(st, 1, 0) + np.roll(st, -1, 0) + np.roll(st, 2, 0) + np.roll(st, -2, 0)) / 5
        for i, t in enumerate(blur([tiles[m][j] for j in order])): add('BLUR' if not m and not i else None, t, SW, SH, full(sm[i * 8:i * 8 + 8].astype(np.uint8)), full(st[i * 8:i * 8 + 8].astype(np.uint8)))
    j = pixels('yyyyyyyyy|yRRRRRRRy|yRRRRRRRy|yRRRRRRRy|yRRRRRRRy|yRRRRRRRy|yRRRRRRRy|yyyyyyyyy', 'm'); add('JACKPOT', jp, SW, SH, full(j), full(j))
    r = np.zeros((8, 9, 3), np.uint8); r[:] = PAL['w'][0]; al = np.zeros((8, 9), bool); al[0] = al[-1] = True; al[:, 0] = al[:, -1] = True; add('FRAME', ring(SW, SH, 9, 4), SW, SH, (r, al), (r, al)); r2 = r.copy(); r2[:] = PAL['o'][0]; add(None, ring(SW, SH, 9, 4, (255, 120, 90), (230, 10, 40)), SW, SH, (r2, al), (r2, al))
    add('HELD', ring(SW, SH, 9, 3, (150, 240, 255), (40, 120, 255)), SW, SH, (np.full_like(r, PAL['c'][0]), al), (np.full_like(r, PAL['c'][0]), al))
    k = pixels('rrr|rwr|RrR', 'm'); add('KNOB', knob(), 24, 24, (k, np.ones((3, 3), bool)), (k, np.ones((3, 3), bool)))
    for q, g in enumerate(('.y.|ywy|.Y.', '.y.|.w.|.Y.', '.y.|.y.|.Y.')): p = pixels(g, 'k'); al = np.array([[c != '.' for c in w] for w in g.split('|')]); add('COIN' if not q else None, coin(q), 24, 24, (p, al), (p, al))
    for q, g in enumerate(('tttttttttttt|tTTyyyyyyTTt|tTeynkknyeTt|tTeyynnyyeTt|tTTybbbbyTTt|tTTyyyyyyTTt|tTTybbbbyTTt|tTTTyyyyTTTt', 'tttttttttttt|tkkkkkkkkkkt|tkkkkkkkkkkt|tkkkrykckkkt|tkkyyyyyykkt|tkyyYyyYyykt|tkyyyyyyyykt|tkkkkkkkkkkt', 'tttttttttttt|tkkkwwwwkkkt|tkkkwsswkkkt|tkkkrkkrkkkt|tkwkwsswkwkt|tkswwwwwwskt|tkkkswwskkkt|tkkkwsswkkkt')):
        p = pixels(g, 'k'); add('DOOR' if not q else None, door(q), 96, 60, full(p), full(p))
    g = small_wheel(); p = pixels(g, 'k'); al = np.array([[c != '.' for c in w] for w in g.split('|')]); add('WHEEL', wheel(), 192, 192, (p, al), (p, al)); b = pixels('ww|ws', 'm'); add('BALL', ball(), 16, 16, (b, np.ones((2, 2), bool)), (b, np.ones((2, 2), bool)))
    for q in range(2): add('LIT_TOP' if not q else None, lights(8.5, 19, 98, 24.6, q), 520, 14)
    for q in range(2): add('LIT_LOW' if not q else None, lights(61, 21, 76, 24.4, q), 520, 14)
    mi = mini(0); add('PICK_MACHINE', silhouette(mi, 112, 236, (6, 100), (6, 222)), 112, 236, *hoop(14, 31))
    v = Image.new('RGBA', (99 * 4, 191 * 4)); ImageDraw.Draw(v).rounded_rectangle((0, 0, 99 * 4 - 1, 191 * 4 - 1), 24, fill=(0, 0, 0, 255)); add('PICK_VAULT', silhouette(v, 112, 204, (6, 99), (6, 191)), 112, 204, *hoop(14, 27))
    a = Art(100, 178, 4); d = join(a.poly(*star(50, 54, 50, 23)), a.rect(6, 102, 94, 116, 5), a.poly((12, 174), (22, 112), (78, 112), (88, 174))); a.flat(d, (0, 0, 0)); add('PICK_DAILY', silhouette(a.im, 112, 190, (6, 100), (6, 178)), 112, 190, *hoop(15, 27))
    for q, g in enumerate(('.rr.|.tt.|.nn.|cccc|cccc|.cc.|.bb.|.BB.', '.rr.|.tt.|.nn.|cccc|cccc|.cc.|.bB.|.B..', '.rr.|.tt.|.nn.|cccc|cccc|.cc.|.Bb.|..B.')): p = pixels(g, 'k'); al = np.array([[c != '.' for c in w] for w in g.split('|')]); add('GUEST' if not q else None, guest(q), 32, 64, (p, al), (p, al))
    PICS = [(n, cabinet(m), 368) for m, n in enumerate(('SEVENS', 'PHARAOH', 'COSMIC', 'PIRATE'))] + [('FLOOR', floor(), 304), ('VAULT', vault(), 208), ('STREET', street(), 208)]; small = {}
    for n, im, h in PICS: small[n] = [shrink(im, 80, h // 8), None]; small[n][1] = nearest(small[n][0])
    for m, n in enumerate(('SEVENS', 'PHARAOH', 'COSMIC', 'PIRATE')): p = small_cabinet(m); small[n] = [p.lit(), p.flat()]
    for n, f in (('VAULT', small_vault), ('STREET', small_street)): p = f(); small[n] = [p.lit(), p.flat()]
    p = small_floor(); f = p.flat(); q = p.lit(); q[8:16] = f[8:16]; q[27:37, 67:79] = f[27:37, 67:79]; small['FLOOR'] = [q, f]              # the signs stay one color: the names go on them as text
    if png:
        for n, im, h in PICS: im.save(png / (n.lower() + '.png'))
        o = Image.new('RGB', (1300, 1140), (60, 60, 60)); y = 0
        for i, n in enumerate(small):
            for f in (0, 1): s_ = Image.fromarray(small[n][f]); o.paste(s_.resize((320, s_.height * 4), Image.NEAREST), ((i % 2) * 650 + f * 325, (i // 2) * 190))
        x = 0
        for n, im, w, h, lo, fl in names:
            for f, q in enumerate((lo, fl)): c = np.where(q[1][..., None], q[0], 60).astype(np.uint8); o.paste(Image.fromarray(c).resize((c.shape[1] * 4, c.shape[0] * 4), Image.NEAREST), (x % 1270, 770 + f * 180 + x // 1270 * 44))
            x += lo[0].shape[1] * 4 + 5
        o.save(png / 'small.png')
        if '--look' in sys.argv:
            s_ = Image.new('RGB', (1200, 560), (70, 20, 60)); x = y = 0
            for n, im, w, h, lo, fl in names[36:]:
                if x + w * 1.5 > 1200: x = 0; y += 100
                q = im.resize((int(w * 1.5), int(h * 1.5)), Image.LANCZOS); s_.paste(q, (x, y), q); x += int(w * 1.5) + 6
            s_.save(png / 'parts.png'); return
    out = ['/* ANetSlots -- the art.  Generated by tools/make_art.py: do not edit. */', '#include "hd.h"', '']; table = []; ptable = []; tag = lambda b: hashlib.sha256(b).hexdigest()[:10]
    for cell in CELLS:
        SHEET_W = 72 * cell[0]
        L = [np.asarray(size(im, cell, w, h)) for n, im, w, h, lo, fl in names]; order = sorted(range(len(L)), key=lambda i: (-L[i].shape[0], i)); rect = [None] * len(L); x = y = rh = 0
        for i in order:
            h, w = L[i].shape[:2]
            if x + w > SHEET_W: x = 0; y += rh; rh = 0
            rect[i] = (x, y, w, h); x += w; rh = max(rh, h)
        H = y + rh; rgb = np.zeros((H, SHEET_W, 3), np.uint8); mask = np.zeros((H, SHEET_W), bool)
        for i, a in enumerate(L):
            x, y, w, h = rect[i]; rgb[y:y + h, x:x + w] = np.where(a[..., 3:] > 0, a[..., :3], 0); mask[y:y + h, x:x + w] = a[..., 3] >= 128
        k = '%dX%d' % cell; P = ppm(rgb); z = deflate(P); J = cjxl(rgb, .8); B = b'P4\n%d %d\n' % (SHEET_W, H) + np.packbits(mask, 1).tobytes(); out.append('static const HdRect RECT%s[HD_COUNT] = {\n%s\n};' % (k, ',\n'.join('    { %d, %d, %d, %d }' % r for r in rect)))
        for n, v in (('PPMZ', z), ('PBM', B), ('JXL', J)): out.append('static const unsigned char %s%s[] =\n%s;' % (n, k, cstr(v)))
        table.append('    { %d, %d, RECT%s, "anetslots-%s.ppm", "anetslots-%s.pbm", "anetslots-%s.jxl", PPMZ%s, PBM%s, JXL%s, %d, %d, %d, %d }' % (*cell, k, tag(P), tag(B), tag(J), k, k, k, len(z), len(P), len(B), len(J))); row = []
        for n, im, h in PICS:
            pic = np.asarray(size(im, cell, 640, h)); j = cjxl(pic, 1.0); q = ppm(pic); z2 = deflate(q); out.append('static const unsigned char P%s%s[] =\n%s;\nstatic const unsigned char J%s%s[] =\n%s;' % (n, k, cstr(z2), n, k, cstr(j))); row.append('{ "anetslots-%s.ppm", "anetslots-%s.jxl", P%s%s, J%s%s, %d, %d, %d, %d, %d }' % (tag(q), tag(j), n, k, n, k, len(z2), len(q), len(j), pic.shape[1], pic.shape[0]))
        ptable.append('    { ' + ',\n      '.join(row) + ' }'); print('%s: sheet %dx%d PPM %d (packed %d) JXL %d; pictures packed %s JXL %s' % (k, SHEET_W, H, len(P), len(z), len(J), [r.split(', ')[-5] for r in row], [r.split(', ')[-3] for r in row]), flush=True)
    def lo(name, a, al=None): v = [0 if al is not None and not al[i // a.shape[1], i % a.shape[1]] else 0x1000000 | int(c[0]) << 16 | int(c[1]) << 8 | int(c[2]) for i, c in enumerate(a.reshape(-1, 3))]; out.extend(['static const unsigned %s[] = {' % name] + [','.join(map(str, v[i:i + 16])) + ',' for i in range(0, len(v), 16)] + ['};'])
    rows = []
    for i, (n, im, w, h, a, f) in enumerate(names): lo('LO%d' % i, *a); lo('FL%d' % i, *f); rows.append('    { %d, %d, LO%d, FL%d }' % (a[0].shape[1], a[0].shape[0], i, i))
    out += ['const LoArt g_lo[HD_COUNT] = {', ',\n'.join(rows), '};']; rows = []
    for n in small: lo('LO_' + n, small[n][0]); lo('FLAT_' + n, small[n][1]); rows.append('    { 80, %d, LO_%s, FLAT_%s }' % (small[n][0].shape[0], n, n))
    out += ['const LoArt g_lo_picture[PIC_COUNT] = {', ',\n'.join(rows), '};', 'const Twin g_twin[TWINS] = {', ',\n'.join('    { %d, %d, %d }' % (0x1000000 | c[0] << 16 | c[1] << 8 | c[2], x, d) for c, x, d in PAL.values()), '};', 'const HdSheet g_hd_sheets[HD_SHEETS] = {', ',\n'.join(table), '};', 'const HdPicture g_hd_picture[HD_SHEETS][PIC_COUNT] = {', ',\n'.join(ptable), '};', 'const HdSheet *g_hds = &g_hd_sheets[0];', '']; (ROOT / 'src/hd_data.c').write_text('\n'.join(out))
    (ROOT / 'src/hd.h').write_text('\n'.join(['/* ANetSlots -- the art (src/hd_data.c).  Generated by tools/make_art.py: do not edit. */', '#ifndef AS_HD_H', '#define AS_HD_H', '', 'typedef struct { short x, y, w, h; } HdRect;', '',
        '/* Several in a row: SYMBOLS nine for each machine; BLUR three for each machine, one', ' * above the other; FRAME two; COIN three; DOOR shut, treasure, mummy; LIT_* two; GUEST', ' * standing and two steps. */', 'enum {'] + ['    HD_%s = %d,' % (n[0], i) for i, n in enumerate(names) if n[0]] + ['    HD_COUNT = %d' % len(names), '};', 'enum { %s, PIC_COUNT };' % ', '.join('PIC_' + p[0] for p in PICS), '#define SYM_W 72                               /* units: 1/8 of a column, 1/16 of a row */', '#define SYM_H 64', '',
        '/* one sheet for each size of SyncTERM character cell */', 'typedef struct {', '    int cw, ch;                                    /* the cell in pixels */', '    const HdRect *rect;                            /* [HD_COUNT] */', '    const char *ppm_file, *pbm_file, *jxl_file;    /* the names in the cache */', '    const unsigned char *ppmz, *pbm, *jxl;         /* ppmz: deflated */', '    unsigned ppmz_size, ppm_size, pbm_size, jxl_size;', '} HdSheet;',
        'typedef struct { const char *ppm_file, *jxl_file; const unsigned char *ppmz, *jxl; unsigned ppmz_size, ppm_size, jxl_size; int w, h; } HdPicture;', 'typedef struct { int w, h; const unsigned *px, *flat; } LoArt;       /* half-block pixels: a Color, 0 see-through; flat: for 256 and 16 colors */', 'typedef struct { unsigned rgb; unsigned char x256, dos; } Twin;       /* hand-picked colors */', '#define TWINS %d' % len(PAL), 'extern const Twin g_twin[TWINS];', '#define HD_SHEETS %d' % len(CELLS), 'extern const HdSheet g_hd_sheets[HD_SHEETS];', 'extern const HdPicture g_hd_picture[HD_SHEETS][PIC_COUNT];', 'extern const HdSheet *g_hds;                           /* the one in use (caps.c) */', 'extern const LoArt g_lo[HD_COUNT], g_lo_picture[PIC_COUNT];', '#endif', '']))
if __name__ == '__main__': main()
