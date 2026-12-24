# /// script
# requires-python = ">=3.11"
# dependencies = ["cryptography>=42", "pyserial==3.5"]
# ///
"""Simulate serial timeouts without a board or any pairing data."""
from pathlib import Path
import sys
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from jukebox import Failure, usb_read


class Console:
    def __init__(self, pieces):
        self.pieces = iter(pieces)

    def read_until(self, end, size):
        assert end == b"\n" and size == 512
        part = next(self.pieces, b"")
        assert len(part) <= size and b"\n" not in part[:-1]
        return part


def reject(pieces):
    try:
        with patch("jukebox.time.monotonic", side_effect=range(25)):
            usb_read(Console(pieces), b"H", 69, timeout=20)
    except Failure:
        return
    raise AssertionError("accepted incomplete or conflicting serial input")


def records(kind, data):
    return [b"." * 20 + b"IK" + kind + str(i // 32).encode() + b"=" +
            data[i:i+32].hex().encode() + b"\r\n" for i in range(0, len(data), 32)]


def check():
    cases = 0
    for kind, size in ((b"H", 69), (b"R", 208)):
        data = bytes(range(size))
        lines = records(kind, data)
        for n, line in enumerate(lines):
            for split in range(1, len(line)):
                parts = lines[:n] + [line[:split], b"", line[split:]] + lines[n+1:]
                assert usb_read(Console(parts), kind, size) == data
                cases += 1
        # All possible boundaries at once, with unrelated messages,
        # duplicate records and reversed delivery.
        pieces = [b"x" * 512] * 5 + [b"\n", b"EPD=OK\r\n", lines[-1]]
        pieces.extend(bytes([b]) for ln in reversed(lines) for b in ln)
        assert usb_read(Console(pieces), kind, size) == data
    rows = records(b"H", bytes(range(69)))
    first = rows[0]
    assert len(first) == 91
    assert usb_read(Console([first[:1], first[1:66], first[66:], *rows[1:]]), b"H", 69) == bytes(range(69))
    reject(rows[:-1])
    reject([first[:66], b"\n", first[66:], *rows[1:]])
    reject([first[:-2], b"f\r\n", *rows[1:]])
    reject([first, first.replace(b"0001", b"ffff"), *rows[1:]])
    reject([first, b"IKH6=ff\r\n", rows[1], rows[2][:-1]])
    print(f"PASS serial replies at {cases} splits, empty reads, console noise, order and conflicts")


if __name__ == "__main__":
    check()
