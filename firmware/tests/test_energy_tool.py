"""D17 diagnostic ABI, independent of USB and personal pairing data."""
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from ink_energy import parse

raw = bytearray(192)
struct.pack_into("<8B5IQII", raw, 0, 68, 0, 17, 1, 1, 2, 1, 1, 20, 3, 12,
                 19000, 30000, 2**32 + 42, 15900, 12)
d = parse(raw)
assert d["mode"] == "长时阅读" and d["voted_ms"] == 2**32 + 42 and d["longest_ms"] == 30000
assert d["monitor_suspended"] and not d["usb_present"] and d["uptime_ms_32"] == 15900
for pos in range(8):
    damaged = raw.copy()
    damaged[pos] ^= 128
    try:
        parse(damaged)
    except ValueError:
        continue
    raise AssertionError(pos)
print("PASS D17 counters, malformed header, large wait and uptime wrap")
