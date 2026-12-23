"""Exercise the paired TF reader without USB, keys or filesystem access."""
import struct
import sys
import zlib
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from ink_tf_check import command, inspect_tf, LIMIT


class Device:
    def __init__(self, fault=""):
        self.ops = []
        self.fault = fault
        self.files = {7: bytes(range(177)), 8: bytes(range(176))}
        self.active = None

    def __call__(self, q):
        assert len(q) == 192 and q[0] == 68 and q[3] == 0 and not any(q[16:])
        op, kind = q[1:3]
        assert op in (0, 3, 7, 8, 10)
        self.ops.append(op)
        d = bytearray(192)
        d[:4] = bytes([68, 0, op, 1])
        if op == 0:
            d[20] = 1 if self.fault == "empty" else 9
            d[16] = 64 if self.fault == "busy" else 0
            d[4:8] = (0x4000D).to_bytes(4, "little")
            d[8] = int(len(self.ops) == 1 and self.fault == "restart")
            d[124] = int(len(self.ops) != 1 and self.fault == "swap")
        elif op == 3:
            if self.fault in ("timeout", "io"):
                d[1] = 6
                if self.fault == "timeout":
                    d[88:91] = b"TF\x01"
            d[8] = int(self.fault == "edge")
            struct.pack_into("<II", d, 60, len(self.files[7]), len(self.files[8]))
        elif op == 10:
            assert self.active
            self.active = None
        else:
            data = self.files[kind]
            crc = zlib.crc32(data)
            pos, n, check = struct.unpack_from("<III", q, 4)
            if op == 7:
                if self.fault == "occupied":
                    d[1] = 15
                    return d
                assert not self.active and not n and not check and not pos
                self.active = kind
            else:
                assert self.active == kind and n == len(data) and check == crc
                block = data[pos:pos + 176]
                d[16:16 + len(block)] = block
                if self.fault == "crc":
                    d[16] ^= 1
                if self.fault == "offset":
                    pos += 1
            struct.pack_into("<III", d, 4, pos, len(data) + int(self.fault == "growth"), crc)
        return d


def rejected(fn, reason):
    try:
        fn()
    except ValueError as e:
        assert reason in str(e), str(e)
    else:
        raise AssertionError(reason)


mock = Device()
assert "177 B" in inspect_tf(mock)[1] and mock.ops == [0, 3, 0]
mock = Device()
assert sum("CRC32" in line for line in inspect_tf(mock, True)) == 2
assert mock.ops == [0, 3, 7, 8, 8, 10, 7, 8, 10, 0]
mock = Device()
mock.files = {7: bytes(LIMIT + 1), 8: b""}
assert "跳过" in inspect_tf(mock, True)[1] and mock.ops == [0, 3, 0]
for event, hint in (("timeout", "初始化"), ("io", "未确认"), ("empty", "未检测"),
                    ("busy", "任务"), ("edge", "卡槽"), ("restart", "重启"),
                    ("swap", "卡槽"), ("crc", "校验失败"), ("offset", "分块"),
                    ("growth", "日志大小"), ("occupied", "客户端")):
    mock = Device(event)
    rejected(lambda: inspect_tf(mock, True), hint)
    assert mock.active is None
    if event == "occupied":
        assert 10 not in mock.ops
for op in (1, 2, 4, 5, 6, 9, 11, 14):
    rejected(lambda: command(mock, op), "只允许")
rejected(lambda: command(mock, 7, 6), "只允许")
print("PASS TF USB read-only list, timeout vs I/O, two logs, CRC, changes, buffer ownership")
