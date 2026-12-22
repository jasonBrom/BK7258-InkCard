"""Render one reproducible grayscale test chart. Requires Pillow.

Use the sky to compare dither texture, the mountains for tone separation,
the wire and crossbars for fine detail, and the black trees for silhouette.
"""
from math import sin, pi
from pathlib import Path
from random import Random

from PIL import Image, ImageDraw

rng = Random(42)
W, H, S = 560, 840, 3
img = Image.new("L", (W*S, H*S), 255)
draw = ImageDraw.Draw(img)


def scale(pts):
    return [(round(x*S), round(y*S)) for x, y in pts]


def poly(pts, c):
    draw.polygon(scale(pts), c)


def line(pts, c, thick=1):
    draw.line(scale(pts), c, max(1, round(S*thick)), joint="curve")


def mountain(pts, rough):
    if len(pts) > 2:
        return sum((mountain(pts[i:i+2], rough)[:-1] for i in range(len(pts)-1)), [])+[pts[-1]]
    (x, y), (u, v) = pts
    if u-x < 2:
        return pts
    m = ((x+u)/2, (v+y)/2 + rng.uniform(-1, 1)*rough*(u-x)**.74)
    return mountain([pts[0], m], rough)[:-1] + mountain([m, pts[1]], rough)


def pine(x, y, h, c):
    line([(x, y-h), (x, y+3)], c, max(.6, h*.025))
    for j in range(1, 16):
        r = .06*j
        t = y-h+r*h
        for k in (-1, 1):
            p = x+k*h*(r+.16)*rng.uniform(.09, .18)
            poly([(x, t-.16*h), (p, t+.028*h), ((x+p)/2, t), (x, t+.02*h)], c)


for y in range(H):
    line([(0, y), (W, y)], round(88+139*min(y/440, 1)))
draw.ellipse(scale([(168, 64), (499, 395)]), 255)
for x, y, k in [(230, 130, 13), (281, 105, 10), (299, 142, 8), (131, 171, 6)]:
    line([(x-k,y-3), (x-.3*k,y-2), (x,y+1), (x+.4*k,y-4), (x+k,y-5)], 30, 2)
for y, col in [(194, 225), (243, 247), (332, 218), (422, 222)]:
    x = rng.randrange(-100, 275)
    for j in range(12):
        a, b = x+rng.randrange(-60, 90), y+rng.randrange(-5, 5)
        line([(a, b), (a+rng.randrange(40, 230), b)], col, rng.random()*3)

ridges = [
    ([(0,247), (81,275), (190,216), (320,342), (432,237), (560,286)], 181),
    ([(0,359), (174,414), (347,251), (381,278), (485,194), (560,298)], 107),
    ([(0,281), (93,336), (206,494), (393,388), (560,413)], 74),
    ([(0,412), (110,488), (265,575), (421,493), (560,449)], 154),
    ([(0,478), (205,651), (379,680), (560,576)], 92),
    ([(0,681), (126,714), (264,672), (424,590), (560,467)], 43),
    ([(0,594), (91,649), (200,750), (413,824), (560,703)], 9),
]
for j, (pts, c) in enumerate(ridges):
    linework = mountain(pts, 1.22 if j < 3 else .46)
    poly([*linework,(W,H),(0,H)],c)
    if j < 3:
        for x, y in linework:
            length = rng.randrange(3, 30)*(1+sin(pi*x/97)) + 3
            dx = -rng.uniform(.45, 1.12)*length
            poly([(x, y), (x+4,y+3), (x+dx, y+length)], min(252, c+101))
    if j >= 4:
        for x,y in linework[::3]:
            pine(x,y+5,rng.uniform(.25,1)*(9,24,56)[j-4]+4,c)

# An unattended ropeway crossing the valley.
def wire(x):
    return 254 + .55*x - .00048*x*x


for dy in (-7, 0):
    line([(x, wire(x)+dy) for x in range(W)] , 4, 2)
for x in (159, 474):
    y = wire(x)
    line([(x-14,y-3),(x+14,y+5)],3,7)
    line([(x+4,y),(x+6,y+21),(x-12,y+33)],3,5)
    line([(x-23,y+30),(x+23,y+30)],3,5)
    poly([(x-32,y+33),(x+32,y+33),(x+38,y+66),(x+31,y+94),
          (x-31,y+94),(x-38,y+66)],8)
    for a in (-27, -7, 13):
        poly([(x+a,y+39),(x+a+15,y+39),(x+a+15,y+61),(x+a,y+61)],249)
    line([(x-32,y+73),(x+32,y+73)],233,3)
    line([(x-27,y+94),(x+27,y+94)],0,8)
for x,y,h in [(8,659,234), (65,694,187), (110,690,140), (489,816,199), (545,810,274)]:
    pine(x,y,h,6)

if __name__=="__main__":
    img.resize((W,H), Image.Resampling.LANCZOS).save(Path(__file__).with_name("ridgeline.png"),optimize=True)
