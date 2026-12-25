#!/usr/bin/env python3
"""Build, inspect and solve tiny, turn-based InkCard games. Requires Python 3.10+."""
import argparse
import json
import struct
import zlib
from collections import deque
from pathlib import Path

OPS = ("", "flip", "on", "off", "skip_dark", "skip_lit", "swap")


def check(cond, what):
    if not cond:
        raise ValueError(what)


def integer(x, lo, hi):
    check(type(x) is int and lo <= x <= hi, f"expected integer {lo}..{hi}, got {x!r}")
    return x

def compile_module(game):
    check(type(game) is dict, "expected a game object")
    ridge = game.get("engine") == "ridge"
    expected = {"title", "engine", "levels"} if ridge else {"title", "size", "levels", "press"}
    check(set(game) == expected, "unexpected or missing fields")
    name = game["title"]
    check(type(name) is str, "expected a text title")
    encoded = name.encode("utf-8")
    check(name == name.strip(" ") and 1 <= len(encoded) <= 30 and
          all(" " <= c <= "~" or "\u4e00" <= c <= "\u9fff" for c in name), "title")
    if ridge:
        levels = game["levels"]
        check(type(levels) is list, "expected an array of starting boards")
        # IGP2 engine 1. Each board has 16 exponents and an optional par.
        data = bytearray(256)
        data[:4] = b"IGP2"
        data[8:13] = bytes([4, 4, integer(len(levels), 1, 8), 1, len(encoded)])
        data[16:16 + len(encoded)] = encoded
        for k, level in enumerate(levels):
            check(type(level) is dict and {"tiles"} <= set(level) <= {"tiles", "par"}, "tiles, optional par")
            rows = level["tiles"]
            check(type(rows) is list and len(rows) == 4 and
                  all(type(row) is list and len(row) == 4 for row in rows), "expected 4 by 4")
            tiles = [integer(v, 0, 512) for row in rows for v in row]
            check(0 in tiles and any(tiles), "need a tile and a gap")
            check(all(v != 1 and (v & (v - 1)) == 0 for v in tiles), "use zero or powers of two from 2 to 512")
            offset = 48 + 20 * k
            data[offset:offset + 16] = bytes(max(v.bit_length() - 1, 0) for v in tiles)
            data[offset + 16] = integer(level.get("par", 0), 0, 99)
        struct.pack_into("<I", data, 4, zlib.crc32(data[8:]))
        return bytes(data)
    check(type(game["size"]) is list and len(game["size"]) == 2, "expected size [width, height]")
    w, h = (integer(v, 2, 5) for v in game["size"])
    levels = game["levels"]
    rules = game["press"]
    check(type(levels) is list and type(rules) is list, "expected arrays for levels and press")
    b = bytearray(256)
    b[:4] = b"IGP1"
    b[8:13] = bytes([w, h, integer(len(levels), 1, 8), integer(len(rules), 1, 16), len(encoded)])
    b[16:16 + len(encoded)] = encoded

    def bits(rows):
        check(type(rows) is list and len(rows) == h and all(type(r) is str and len(r) == w and set(r) <= set(".#") for r in rows), "grid")
        return sum((v == "#") << i for i, v in enumerate("".join(rows)))

    for k, level in enumerate(levels):
        check(type(level) is dict and {"start", "goal"} <= set(level) <= {"start", "goal", "cursor", "solution"}, f"level {k+1} needs start, goal and optionally cursor, solution")
        if "solution" in level:
            check(type(level["solution"]) is list and len(level["solution"]) > 0, f"level {k+1} needs a non-empty solution or omit it")
        start = bits(level["start"])
        end = bits(level["goal"])
        check(start != end, f"level {k+1} starts solved")
        cursor = integer(level.get("cursor", 0), 0, w*h-1)
        struct.pack_into("<IIB", b, 48 + 12*k, start, end, cursor)
    for i, ins in enumerate(rules):
        check(type(ins) is list and 3 <= len(ins) <= 4, f"instruction {i+1} expects [opcode, dx, dy] or [opcode, dx, dy, skip]")
        name, dx, dy, *more = ins
        op = OPS.index(name)
        check(op and len(more) == int(op in (4, 5)), f"invalid instruction {i}")
        skip = integer(more[0], 1, len(rules)-i-1) if more else 0
        struct.pack_into("<BbbB", b, 144 + 4*i, op, integer(dx, -4, 4), integer(dy, -4, 4), skip)
    struct.pack_into("<I", b, 4, zlib.crc32(b[8:]))
    return bytes(b)


def apply(b, board, pos):
    w, h = b[8:10]
    pc = 0
    while pc < b[11]:
        op, dx, dy, skip = struct.unpack_from("<BbbB", b, 144 + 4*pc)
        x, y = pos % w + dx, pos // w + dy
        bit = (1 << (y*w + x)) if 0 <= x < w and 0 <= y < h else 0
        lit = bool(board & bit)
        if op == 1:
            board ^= bit
        elif op == 2:
            board |= bit
        elif op == 3:
            board &= ~bit
        elif (op == 4 and not lit) or (op == 5 and lit):
            pc += skip
        elif op == 6 and bit and lit != bool(board & (1 << pos)):
            board ^= bit | (1 << pos)
        pc += 1
    return board


def solve(b, k):
    start, goal = struct.unpack_from("<II", b, 48 + 12*k)
    seen = {start}
    queue = deque([(start, [])])
    while queue:
        value, steps = queue.popleft()
        for i in range(b[8]*b[9]):
            nxt = apply(b, value, i)
            if nxt == goal:
                return steps + [i]
            if nxt not in seen:
                check(len(seen) < 150000, "search limit reached; supply a solution in the level")
                seen.add(nxt)
                queue.append((nxt, steps + [i]))
    raise ValueError(f"level {k+1} has no solution")


def verify(game):
    blob = compile_module(game)
    if blob[:4] == b"IGP2":
        return blob, [f"par {x['par']}" if x.get("par") else "open climb" for x in game["levels"]]
    paths = []
    for k, level in enumerate(game["levels"]):
        board, goal = struct.unpack_from("<II", blob, 48 + 12*k)
        path = level.get("solution") or solve(blob, k)
        for idx in path:
            check(board != goal, "early win")
            board = apply(blob, board, integer(idx, 0, blob[8]*blob[9]-1))
        check(board == goal, f"incorrect solution for level {k+1}")
        paths.append(path)
    return blob, paths


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("source", type=Path)
    ap.add_argument("output", type=Path)
    ap.add_argument("--check", action="store_true", help="verify an existing module byte-for-byte")
    args = ap.parse_args()
    try:
        game = json.loads(args.source.read_text(encoding="utf-8-sig"))
        blob, paths = verify(game)
    except (OSError, ValueError, RecursionError) as exc:
        ap.error(str(exc))
    try:
        if args.check:
            check(args.output.read_bytes() == blob, "stale package")
        else:
            check(args.source.resolve() != args.output.resolve() and
                  not (args.output.exists() and args.output.samefile(args.source)), "refusing to overwrite source")
            args.output.write_bytes(blob)
    except (OSError, ValueError) as exc:
        ap.error(str(exc))
    print(f"{game['title']} | {len(blob)} bytes | {len(paths)} levels")
    for i, p in enumerate(paths):
        print(f"{i+1:02}  {p}")


if __name__ == "__main__":
    main()
