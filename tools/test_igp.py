"""Run from the repository root. No dependencies, target hardware or SDK."""
import copy
import json
import struct
import unittest
import zlib
from pathlib import Path
from igp import apply, verify

ROOT = Path(__file__).resolve().parents[1]


def tiny():
    return dict(title="点灯", size=[2, 2], press=[["on", 0, 0]],
                levels=[dict(start=["..", ".."], goal=[".#", ".."], cursor=1)])


class Modules(unittest.TestCase):
    def test_example(self):
        directory = ROOT / "examples/lights"
        b, paths = verify(json.loads((directory / "lights.json").read_text("utf-8")))
        self.assertEqual(b, (directory / "G00.IGP").read_bytes())
        self.assertEqual(len(b), 256)
        self.assertEqual(b[:4], b"IGP1")
        self.assertEqual(zlib.crc32(b[8:]), struct.unpack_from("<I", b, 4)[0])
        self.assertEqual([len(p) for p in paths], [1, 2, 3, 3, 4, 5])

    def test_ridge(self):
        directory = ROOT / "examples/summit"
        source = json.loads((directory / "summit.json").read_text("utf-8"))
        data, names = verify(source)
        self.assertEqual(data, (directory / "G01.IGP").read_bytes())
        self.assertEqual(names, ["open climb", "par 3"])
        self.assertEqual(len(data), 256)
        self.assertEqual(data[:4], b"IGP2")
        self.assertEqual(data[8:12], bytes([4, 4, 2, 1]))
        self.assertEqual(zlib.crc32(data[8:]), struct.unpack_from("<I", data, 4)[0])
        self.assertEqual(data[84], 3)
        self.assertFalse(any(data[85:]))
        for k, room in enumerate(source["levels"]):
            ranks = data[48 + k * 20:64 + k * 20]
            self.assertEqual([1 << v if v else 0 for v in ranks], sum(room["tiles"], []))
        for value in [-1, True, 1, 3, 4.0, 501, 1024]:
            bad = copy.deepcopy(source)
            bad["levels"][0]["tiles"][0][0] = value
            with self.subTest(value=value), self.assertRaises(ValueError):
                verify(bad)
        for board in ([], [[0]*4]*4, [[2]*4]*4, [[2]*4]*3, [[2]*3]*4):
            with self.assertRaises(ValueError):
                verify({**source, "levels": [{"tiles": board}]})
        for value in [-1, True, 1.5, 100]:
            with self.assertRaises(ValueError):
                verify({**source, "levels": [{**source["levels"][0], "par": value}]})
        for bad in ({"engine": "other"}, {"size": [2, 2]}, {"levels": []}, {"levels": source["levels"] * 5}):
            with self.assertRaises(ValueError):
                verify({**source, **bad})

    def test_docs(self):
        f = (ROOT / "docs/games.md").read_text("utf-8")
        data = json.loads(f.split(chr(96)*3 + "json\n")[1].split(chr(96)*3)[0])
        self.assertEqual(verify(data)[1], [[0]])

    def test_bounds(self):
        for field, invalid in (
            ("title", ["", " leading", "尾 ", "🪶", "\t", 1, "X"*31, "灯"*11]),
            ("size", [[1, 2], [2, 6], [2, True], [2.0, 2], [2]]),
            ("press", [[["flip", 0, 0, 0]], [["on", -5, 0]], [["off", 1, 5]],
                       [["skip_lit", 1, 0, 1]], [["skip_dark", 1, 0, 0], ["on", 0, 0]],
                       [["jump", 0, 0]], ["on"], [], [["on", 0, 0]] * 17]),
            ("levels", [[], tiny()["levels"] * 9]),
        ):
            for bad in invalid:
                with self.subTest(field=field, bad=bad), self.assertRaises(ValueError):
                    verify({**tiny(), field: bad})
        for k, bad in [("goal", ["..", ".."]), ("start", ["..."]), ("goal", ["..", ".?"]),
                       ("cursor", 4), ("solution", [1, 2]), ("solution", [0]),
                       ("solution", []), ("solution", [False]), ("lag", True)]:
            m = tiny()
            m["levels"][0][k] = bad
            with self.subTest(field=k, bad=bad), self.assertRaises(ValueError):
                verify(m)

    def test_order_and_guards(self):
        b, paths = verify(tiny())
        self.assertEqual(paths, [[1]])
        self.assertEqual(apply(b, 2, 1), 2)
        game = {**tiny(), "press": [["on", 0, 0], ["skip_lit", 0, 0, 1], ["off", 0, 0],
                                      ["skip_dark", 0, -1, 1], ["off", 0, 0],
                                      ["flip", 0, -1], ["swap", 0, -1], ["swap", 1, 0]]}
        b, paths = verify(game)
        self.assertEqual(apply(b, 0, 0), 2)
        self.assertEqual(apply(b, 0, 1), 2)
        self.assertEqual(apply(b, 0, 3), 10)
        impossible = copy.deepcopy(game)
        impossible["press"] = [["swap", 1, 0]]
        with self.assertRaisesRegex(ValueError, "no solution"):
            verify(impossible)


if __name__ == "__main__":
    unittest.main()
