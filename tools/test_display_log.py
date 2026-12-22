"""Synthetic inputs only. Run with python3 tools/test_display_log.py."""
import json
import unittest
import zlib

from display_log import report, timings


def packet(serial, tick):
    body = f'{serial},{tick},-17'.encode() + b',0' * 33 + b',987654321'
    return b'private-prefix AQ2=' + body + b',' + str(zlib.crc32(body)).encode() + b'\r\n'


LOCAL = [
    b'EPMIR=1,1,1000,48,40,5',
    b'EPWEAR=8,96,320,111,255',
    b'paint local windows=4 bytes=500 drive=824 total=845 ok=1',
    b'EPD=OK',
]
FULL = [
    b'EPWEAR=15,0,0,0,247',
    b'paint full windows=1 bytes=48000 drive=1499 total=1741 ok=1',
    b'EPBASE=29,14,0,1,830',
    b'EPD=OK',
]


class TestDisplayLog(unittest.TestCase):
    def test_window_and_privacy(self):
        lines = [*FULL, packet(95, 1), *LOCAL, b'TF_log=0', *FULL, packet(96, 3001),
                 *LOCAL, b'TF_log=6', packet(97, 6001)]
        r = report(lines, 2)
        self.assertEqual(r['elapsed_ms'], 3000)
        self.assertEqual(r['paint_ms']['local']['n'], 1)
        self.assertEqual(r['paint_ms']['fast']['n'], 0)
        self.assertEqual(r['paint_ms']['full']['median'], 1741)
        self.assertEqual(r['after_full'], 1)
        self.assertEqual(r['last_counters_before_full'], [dict(passes=96, flips=320, peak=111)])
        self.assertEqual(r['mirror_ms']['median'], 5)
        self.assertEqual(r['driver_ok'], 2)
        self.assertEqual(r['tf_status'], {0: 1})
        self.assertEqual(r['warnings'], {})
        self.assertNotIn('987654321', json.dumps(r))
        self.assertNotIn('private-prefix', json.dumps(r))

    def test_wrap(self):
        r = report([packet(2**32 - 1, 2**32 - 10), *FULL, *LOCAL,
                    *[v.replace(b'WEAR=15', b'WEAR=1900') for v in FULL],
                    packet(0, 2990)], 2)
        self.assertEqual(r['elapsed_ms'], 3000)
        self.assertEqual(r['full_spacing_ms']['median'], 1885)
        self.assertIsNone(r['last_counters_before_full'][0])

    def test_malformed_and_missing(self):
        first = packet(101, 2)
        last = packet(102, 3002)
        for data in ([], [first], [first, first], [first, packet(103, 3002)],
                     [first, last.replace(b'-17', b'-16')], [first, packet(102, 1)],
                     [first, b'EPMIR=0,1', last], [first, b'EPWEAR=?', last],
                     [first, b'paint full windows=1', last], [b'AQ2=1,1', last]):
            with self.subTest(rows=len(data)), self.assertRaises(ValueError):
                report(data, 2)
        with self.assertRaises(ValueError):
            report([first], 1)

    def test_failures_not_successes(self):
        r = report([packet(1, 0), *LOCAL[:2], LOCAL[2][:-1] + b'0', b'EPD=TIMEOUT',
                    b'TF_log=6', b'EPMIR=2,0,616,230,13,11', b'EPBASE=3,2,0,0,1500',
                    packet(2, 3000)], 2)
        self.assertEqual(r['paint_ms']['local']['n'], 0)
        for flag in ['driver_error', 'paint_failure', 'mirror_failure',
                     'after_full_failure', 'tf_failure', 'no_paint_events']:
            self.assertEqual(r['warnings'][flag], 1)
        self.assertIn('incomplete_driver_pairs',
                      report([packet(1, 1), *LOCAL[:-1], packet(2, 3001)], 2)['warnings'])

    def test_percentiles(self):
        self.assertEqual(timings([]), dict(n=0))
        self.assertEqual(timings(range(100)), dict(n=100, median=49.5, p95=94, max=99))


if __name__ == '__main__':
    unittest.main()
