"""Recreate the deterministic HP-354 examples used ONLY for UI and file tests."""
import hashlib
import struct
import zlib
from pathlib import Path

out = Path(__file__).resolve().parents[1] / 'internal/hp/testdata'
ticks = [5, 2, 10, 30, 5, 5, 5, 5, 5, 5]
nominal = [155000, 20130000, 18600000, 16690000, 1100000, 1046000, 992000, 143000, 146000, 149000]


def fixture(name, sequences, session):
    csv = []
    for seq in sequences:
        block = bytearray()
        rows = []
        step = (seq - 1) * sum(ticks)
        for i, duration in enumerate(ticks):
            step += duration
            ms = step * 140 + 2300
            t, h, p = 2270 + seq // 4 + i * 2, 4870 - seq + i, 101020 + seq // 3
            ohms = nominal[i] * (1000 + (seq * 13 + i * 23 + session) % 55) // 1000
            block += struct.pack('<HIhHHBIBBB', seq, ms, t, h, p & 65535, p >> 16, ohms, i, step % 256, 0)
            rows.append((10000001, 10000002, session, seq, i, step % 256, ms, t, h, p, ohms, 0))
        assert len(block) == 200
        crc = zlib.crc32(block)
        csv.extend(','.join(map(str, (*r, crc))) + '\n' for r in rows)
    data = ''.join(csv).encode('ascii')
    out.mkdir(parents=True, exist_ok=True)
    (out / name).write_bytes(data)
    print(name, hashlib.sha256(data).hexdigest())


if __name__ == '__main__':
    fixture('room50.csv', [i for i in range(2, 68) if i not in range(7, 39, 2)], 1001)
    fixture('field5.csv', [1, 3, 4, 5, 6], 1002)
