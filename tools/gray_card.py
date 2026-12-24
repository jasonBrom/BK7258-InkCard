"""Generate the InkCard 480 x 800 grayscale diagnostic, no fonts or images needed.

The ramp and rings are sampled in 8-bit luminance. The calibration strips
are exact 4-bit values. Only the photo encoding and its CRC are on disk.
"""
from pathlib import Path
import argparse
import struct
import zlib

W, H = 480, 800
CENTRES = ((24, 24), (456, 24), (456, 776), (24, 776))
DIGITS = ("111101101101111", "010110010010111", "111001111100111",
          "111001111001111", "101101111001001", "111100111001111",
          "111100111101111", "111001010010010", "111101111101111",
          "111101111001111")


def chart(*, supersample=True):
    sheet = bytearray([255]) * (W * H)

    def box(x, y, width, height, v):
        assert 0 <= x <= W - width and 0 <= y <= H - height
        row = bytes([v]) * width
        for py in range(y, y + height):
            start = py * W + x
            sheet[start:start+width] = row

    def label(x, y, n):
        for pos, digit in enumerate(f'{n:02d}'):
            for i, pixel in enumerate(DIGITS[int(digit)]):
                if pixel == '1':
                    box(x - 7 + 8*pos + 2*(i % 3), y + 2*(i // 3), 2, 2, 0)

    # Registration targets. The four centres determine the perspective
    # transform used by the optional, local browser measurement.
    for cx, cy in CENTRES:
        for dy in range(-11, 12):
            for dx in range(-11, 12):
                r = dx*dx + dy*dy
                if r <= 12 or 49 <= r <= 121:
                    sheet[(cy+dy)*W + cx+dx] = 0
    for i in range(4):
        box(24+108*i, 50, 108, 108, i*85)
        label(78+108*i, 23, i*5)
    # 16 targets in both directions, separated by black/white references.
    for i in range(16):
        x = 24 + 27*i
        box(x, 190, 27, 76, i*17)
        box(x, 312, 27, 76, (15-i)*17)
        label(x+13, 171, i)
        label(x+13, 396, 15-i)
    box(24, 275, 432, 11, 0)
    for i in range(432):
        box(24+i, 426, 1, 72, (i*255+215)//431)

    # Paired polarities. Coordinates are expressed in quarters of a
    # pixel, so the same geometry can be sampled once or four times.
    offsets = (-1, 1) if supersample else (0,)
    arcs = [(4*r-thick*2, 4*r+thick*2) for r, thick in
            [(15, 4), (32, 3), (51, 2), (70, 1), (88, 1)]]

    def ink(dx, dy):
        radius = dx*dx+dy*dy
        if any(a*a <= radius < b*b for a, b in arcs):
            return True
        if radius < 15*15:
            return True
        return (radius < 386*386 and
                (abs(3*dy-dx) < 6 or abs(dy+dx) < 3 or abs(5*dx-dy) < 10))

    for y in range(216):
        for x in range(216):
            dx, dy = 4*x-430, 4*y-430
            count = sum(ink(dx+i, dy+j) for i in offsets for j in offsets)
            m = len(offsets)**2
            v = (255*count + m//2)//m
            index = (y+518)*W+24+x
            sheet[index] = 255-v
            sheet[index+216] = v
    for i, width in enumerate((1, 2, 3, 4)):
        for j in range(5):
            box(60+96*i, 751+6*j, 72, width, 0)
    return sheet


def encode(sheet):
    if len(sheet) != W*H:
        raise ValueError('expected 480 x 800')
    # Same serpentine sub-step carry as the BKG4 encoder. At multiples
    # of 17, each gray patch is independent of the preceding luminance.
    packed = bytearray(4 + W*H//2)
    packed[0] = 1
    for y in range(H):
        carry = ((((y+1)*0x9e3779b9 & 0xffffffff) >> 16)*17) >> 16
        for x in range(W-1, -1, -1) if y & 1 else range(W):
            i = y*W+x
            v = sheet[i]
            q, carry = divmod(v + carry, 17)
            if 119 < v < 136:
                q = (v+8)//17
            packed[4+i//2] |= q << (0 if x & 1 else 4)
    return struct.pack('<4sHHI', b'BKG4', W, H, zlib.crc32(packed)) + packed


def make_card():
    return encode(chart())


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('file', type=Path)
    path = parser.parse_args().file
    with path.open('xb') as f:
        f.write(make_card())
