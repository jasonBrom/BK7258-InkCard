"""One wire contract for firmware, Bluetooth proxies and Home Assistant.

Run on a host with GCC and Python 3.10+. No HA installation or devices.
"""

import importlib.util
import json
from pathlib import Path
import random
import subprocess
import sys
import tempfile
import unittest
from uuid import UUID

ROOT = Path(__file__).resolve().parents[2]
COMPONENT = ROOT / "custom_components" / "inkcard"
spec = importlib.util.spec_from_file_location("inkcard_wire", COMPONENT / "protocol.py")
wire = importlib.util.module_from_spec(spec)
sys.modules[spec.name] = wire
spec.loader.exec_module(wire)
FIXTURE = [
    "0201061b21b20d1fa6fe9d59919341464b5422f6cc10fe83ff5613cd8b0103",
    "0201061b21b20d1fa6fe9d59919341464b5422f6cc11ff38c3420100d70300",
    "0201061b21b20d1fa6fe9d59919341464b5422f6cc12003c0f000000692400",
]


def pages():
    return [bytes.fromhex(row)[21:] for row in FIXTURE]


class Contract(unittest.TestCase):
    def test_usb_preview(self):
        sys.path.insert(0, str(ROOT / "firmware" / "tools"))
        from ink_home import decode
        frame = bytearray(192)
        frame[:8] = bytes([68, 0, 18, 1, 1, 0, 3, 31])
        frame[8] = 170  # first sequence = 510 modulo 256
        frame[16:109] = bytes.fromhex("".join(FIXTURE))
        fields, data = decode(bytes(frame), wire)
        self.assertEqual(fields["iaq"], 82.4)
        self.assertEqual(len(fields), 12)
        self.assertEqual(list(data), list(pages()))
        for n in (0, 1, 2, 3, 4, 5, 6, 7, 9 + 4, 16, 22, 38, 50, 79):
            damaged = frame.copy()
            damaged[n] ^= 128
            with self.assertRaises(ValueError):
                decode(bytes(damaged), wire)

    def test_firmware(self):
        ap = ROOT / "firmware" / "project" / "ap"
        tests = ROOT / "firmware" / "tests"
        with tempfile.TemporaryDirectory() as tmp:
            elf = Path(tmp) / "beacon"
            subprocess.run(
                ["gcc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-DBOOK_HOST_TEST",
                 "-I", str(ap), "-I", str(tests / "mock"), tests / "test_home_ad.c",
                 ap / "terminal.c", ap / "badge_core.c", ap / "elevation.c", "-lm", "-o", elf],
                check=True,
            )
            actual = subprocess.check_output([elf], text=True).splitlines()[:3]
        self.assertEqual(actual, FIXTURE)
        for row in actual:
            ad = bytes.fromhex(row)
            self.assertEqual(len(ad), 31)
            self.assertEqual(ad[3:5], bytes([27, 0x21]))
            self.assertEqual(str(UUID(bytes=ad[5:21][::-1])), wire.SERVICE_UUID)
        manifest = json.loads((COMPONENT / "manifest.json").read_text("utf-8"))
        self.assertEqual(manifest["bluetooth"], [{"connectable": False, "service_data_uuid": wire.SERVICE_UUID}])

    def test_adv_and_expiry(self):
        data = wire.Readings()
        for i, page in enumerate(pages()):
            self.assertTrue(data.push(wire.parse(page), 100 + i, 102))
        active, end = data.active(110)
        self.assertEqual(active, {
            "temperature": -1.25, "humidity": 49.5, "pressure": 1013.25,
            "usb": True, "charging": True, "voltage": 3.9, "resistance": 93.21,
            "altitude": 0, "accuracy": 3, "tvoc": 322, "eco2": 983, "iaq": 82.4,
        })
        self.assertEqual(end, 190)
        pkt = wire.parse(pages()[0])
        self.assertFalse(data.push(pkt, 110, 110))  # proxy repeat cannot extend life
        self.assertFalse(data.push(pkt, 100, 232))
        self.assertFalse(data.push(pkt, 999, 232))
        self.assertNotIn("temperature", data.active(190)[0])
        self.assertIn("iaq", data.active(190)[0])
        self.assertEqual(data.active(192), ({}, None))

    def test_fresh_climate_cancels_held_gas(self):
        data = wire.Readings()
        for i, page in enumerate(pages()):
            data.push(wire.parse(page), 100 + i, 102)
        cooling = bytearray(pages()[0])
        cooling[1] = 1
        cooling[9] |= 4
        data.push(wire.parse(cooling), 103, 103)
        self.assertEqual(
            set(data.active(103)[0]),
            {"temperature", "humidity", "pressure", "charging", "usb", "altitude", "voltage"},
        )
        self.assertTrue(data.push(wire.parse(bytes.fromhex("1102ffffffffffffffff")), 104, 104))
        self.assertNotIn("iaq", data.active(104)[0])
        self.assertEqual(data.active(104)[0]["accuracy"], 0)
        self.assertTrue(data.push(wire.parse(pages()[1]), 105, 105))
        self.assertEqual(data.active(105)[0]["iaq"], 82.4)

    def test_signed_and_missing(self):
        frame = wire.parse(bytes.fromhex("127effff91feffffffff"))
        self.assertEqual(frame.fields, {"altitude": -36.7, "resistance": None, "voltage": None})
        self.assertTrue(all(v is None for v in wire.parse(bytes.fromhex("1201ffff000080ffffff")).fields.values()))
        for value in [None, "", b"", b"\x10"*9, b"\x10"*11, b"\x01"*10,
                      bytes.fromhex("11000040000000000000"), bytes.fromhex("10000000000000000000"),
                      bytes.fromhex("100000000000cd8b0102"), bytes.fromhex("1100ffff000000ffffff")]:
            self.assertIsNone(wire.parse(value))
        rng = random.Random(417)
        for _ in range(5000):
            value = rng.randbytes(rng.randrange(0, 32))
            if wire.parse(value):
                self.assertEqual(len(value), 10)
                self.assertIn(value[0], (16, 17, 18))


if __name__ == "__main__":
    unittest.main()
