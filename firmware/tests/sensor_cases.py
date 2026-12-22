"""Deterministic register fixtures, independent of any user's sensor trace."""
from struct import pack, unpack


def trace():
    rows = []
    for i in range(248):
        flags = 0xA0 if i in (0, 6, 7) else 0xB0
        adc, span = (320 if (i ^ (i // 4)) & 1 else 740), 10
        if 1 <= i <= 5:
            adc, span = 1023, 13
        elif 156 <= i < 172:
            adc = 460 + 70 * (i % 4) + (i // 4 - 39)
        elif 232 <= i <= 234:
            adc = 509
        resistance = (262144 >> span) * 1e6 / (4096 + 3 * (adc - 512))
        ohms = int(unpack("f", pack("f", resistance))[0])
        lsb = ((adc & 3) << 6) | (flags & 48) | span
        rows.append(f"{i+1} {flags} {adc >> 2} {lsb} {ohms} 2228 5774 101696\n")
    return "".join(rows)
