"""Paired USB fixtures only. No serial library, operator key or hardware."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/"tools"))
from ink_tf_meter import measure


def snapshot(card=False, version=0x4000c):
    b = bytearray(192)
    b[:4] = b'D\0\0\1'
    b[4:8] = version.to_bytes(4, "little")
    b[20] = 1 | (int(card) << 3)
    return b


def response(card=0, ms=0, err=0):
    b = bytearray(192)
    b[:6] = bytes([68, err, 14, 1, int(bool(ms)), card])
    b[8:12] = ms.to_bytes(4, 'little')
    return b


def check(action, expected, replies, result=None):
    sent = []

    def send(q):
        assert len(q) == 192
        if q[1] == 0:
            assert q == b"D" + bytes(191)
            sent.append("info")
        else:
            assert q[:2] == b"D\x0e" and q[3:] == b"\0TF-RAIL1" + bytes(180)
            sent.append(q[2])
        reply = replies[len(sent)-1]
        if isinstance(reply, Exception):
            raise reply
        return reply

    try:
        got = measure(send, action)
    except (TimeoutError, ValueError):
        assert result is None
    else:
        assert got == result
    assert sent == expected, (sent, expected)


if __name__ == "__main__":
    check("status", [2], [response()], (False, 0))
    check("status", [2], [response(1, 59920)], (True, 59920))
    check("off", [0], [response(1)], (True, 0))
    for slot in (0, 1):
        op = "loaded" if slot else "empty"
        check(op, ["info", 1], [snapshot(slot), response(slot, 60000)], (bool(slot), 60000))
        for bad in (snapshot(1-slot), snapshot(slot, 0x4000b), snapshot(slot, 0x50000)):
            check(op, ["info"], [bad])
        for index, v in [(20, slot << 3), (64, 1), (65, 1), (16, 64), (16, 128), (79, 1)]:
            status = snapshot(slot)
            status[index] = v
            check(op, ["info"], [status])
        for bad in [TimeoutError(), b"", snapshot(slot), response(slot, 60001),
                    response(slot), *(response(slot, 0, k) for k in (1, 7, 8, 14))]:
            check(op, ["info", 1], [snapshot(slot), bad])
        check(op, ["info", 1, 0], [snapshot(slot), response(1-slot, 59000), response(1-slot)])
    check("off", [0], [response(0, 100)])
    for i, v in [(0, 0), (2, 15), (3, 0), (4, 2), (4, 1), (5, 2)]:
        invalid = response()
        invalid[i] = v
        check("status", [2], [invalid])
    print("PASS TF USB tool, status only, slot and version guards, abort on contact change, no start retries")
