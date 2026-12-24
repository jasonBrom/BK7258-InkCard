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
assert d["battery_period"] is None
raw[46:48] = bytes([1, 2])
struct.pack_into("<10QI", raw, 48, 60000, 30000, 320000, 45000, 45000, 20000,
                 130000, 90000, 8800, 601000, 11)
period = parse(raw)["battery_period"]
assert period["total_ms"] == 650000 and not period["ongoing"]
assert period["drive_ms"] == 8800 and period["activations"] == 11
assert period["mode_ms"]["tracking"] == 45000
raw[47] = 1
struct.pack_into("<Q", raw, 96, 2**32+130000)
assert parse(raw)["battery_period"]["total_ms"] == 2**32+650000
for pos in [*range(8),47,111,119,127]:
    damaged = raw.copy()
    damaged[pos] ^= 128
    try:
        parse(damaged)
    except ValueError:
        continue
    raise AssertionError(pos)
print("PASS D17 counters, malformed header, large wait and uptime wrap")
