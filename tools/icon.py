#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Draws the icon of the tile: a V that leaves its earlier pictures behind,
the 0 of v0id as a black hole between its arms, and FPS. Original drawing."""
import sys
import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter
S = 2048; k = S / 512
def mask(polys):
    m = Image.new('L', (S, S)); d = ImageDraw.Draw(m)
    for p in polys: d.polygon([(x * k, y * k) for x, y in p], fill=255)
    return m
def blur(m, r): return m.filter(ImageFilter.GaussianBlur(r * k))
def ramp(a, b, dx=1.0, dy=0.0, lo=0, hi=512):
    y, x = np.mgrid[0:S, 0:S] / k; t = np.clip((x * dx + y * dy - lo) / (hi - lo), 0, 1)[..., None]
    return Image.fromarray((np.array(a) * (1 - t) + np.array(b) * t).astype('uint8'), 'RGB')
def dim(m, f): return m.point(lambda v: int(v * f))
MINT, CYAN, VIOLET = (92, 255, 178), (70, 190, 255), (134, 84, 255)
y, x = np.mgrid[0:S, 0:S] / k
glow = np.exp(-(((x - 262) / 190) ** 2 + ((y - 190) / 170) ** 2))[..., None]
im = Image.fromarray((np.array((7, 7, 16)) + glow * np.array((38, 22, 84))).clip(0, 255).astype('uint8'), 'RGB')
def vee(dx): return [[(74 + dx, 62), (150 + dx, 62), (262 + dx, 268), (262 + dx, 352)], [(450 + dx, 62), (374 + dx, 62), (262 + dx, 268), (262 + dx, 352)]]
left, right = mask([vee(0)[0]]), mask([vee(0)[1]]); v = ImageChops.lighter(left, right)
colour = ramp(VIOLET, MINT, 1, 0, 90, 430)
for i, f in ((3, .13), (2, .24), (1, .42)): im.paste(ramp(VIOLET, CYAN, 1, 0, 40, 420), (0, 0), dim(ImageChops.subtract(mask(vee(-i * 17)), v), f))
im.paste(colour, (0, 0), dim(blur(v, 16), .55)); im.paste(colour, (0, 0), v)
im.paste((8, 8, 20), (0, 0), dim(ImageChops.multiply(left, ramp((0, 0, 0), (255, 255, 255), 1, .2, 150, 330).convert('L')), .42))
# the black hole
c, r = (262, 128), 58
def disc(rad): return mask([[(c[0] + rad * np.cos(a), c[1] + rad * np.sin(a)) for a in np.linspace(0, 2 * np.pi, 361)]])
im.paste((7, 7, 16), (0, 0), disc(r + 13)); ring = ImageChops.subtract(disc(r), disc(r - 15))
im.paste((255, 196, 110), (0, 0), dim(ImageChops.subtract(blur(ring, 9), disc(r - 15)), .8)); im.paste(ramp((255, 246, 214), (255, 150, 74), .5, 1, 190, 330), (0, 0), ring)
im.paste((2, 2, 6), (0, 0), disc(r - 15))
# FPS, leaning forward
def lean(p, ox): return [(ox + a - (b - 392) * .2, b) for a, b in p]
F = [[(0, 374), (92, 374), (92, 396), (26, 396), (26, 412), (82, 412), (82, 433), (26, 433), (26, 470), (0, 470)]]
P = [[(0, 374), (70, 374), (92, 392), (92, 424), (70, 442), (26, 442), (26, 470), (0, 470)]]; hole = [[(26, 395), (62, 395), (67, 400), (67, 416), (62, 421), (26, 421)]]
Z = [[(18, 374), (94, 374), (94, 396), (26, 396), (26, 411), (76, 411), (94, 427), (94, 453), (76, 470), (0, 470), (0, 448), (68, 448), (68, 432), (18, 432), (0, 416), (0, 390)]]
ox = (100, 212, 324)
t = ImageChops.lighter(ImageChops.lighter(mask([lean(q, ox[0]) for q in F]), ImageChops.subtract(mask([lean(q, ox[1]) for q in P]), mask([lean(q, ox[1]) for q in hole]))), mask([lean(q, ox[2]) for q in Z]))
im.paste((7, 7, 16), (0, 0), dim(blur(t, 7), .9)); im.paste((255, 255, 255), (0, 0), t)
im.resize((512, 512), Image.LANCZOS).save(sys.argv[1], optimize=True)
