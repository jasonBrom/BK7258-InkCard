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

    def test_bus_status_and_plans(self):
        lines = [packet(1, 0), FULL[0], b'EPSEL=60,48000,48000,0,1,2',
                 b'EPSTAT=60,6500000,11031,280,37,2', FULL[1], b'EPX=60,513,0,1,0,96000,1499,1741', *FULL[2:], *LOCAL[:2],
                 b'EPSEL=70,1400,500,2,4,0', b'EPSTAT=70,6500000,200,240,38,2',
                 LOCAL[2], b'EPX=70,513,1,0,0,1500,824,846', LOCAL[3], packet(2, 3000)]
        got = report(lines, 2, True)
        self.assertFalse(got['warnings'])
        self.assertEqual(got['next_after_full'], dict(observed=1, whole_diff=0))
        self.assertEqual(got['bus'], dict(
            requested_spi_hz={6500000: 2}, low_rechecks=1, blocked_writes=0,
            local_frames=1, split_frames=1, target_bytes_before=1400, target_bytes_after=500,
            windows_before=2, windows_after=4, predictive_clears=dict(flips=0, tile=1)))
        self.assertIsNone(report([packet(1, 0), *LOCAL, packet(2, 3000)], 2)['bus'])
        missing = report([packet(1, 0), *LOCAL, packet(2, 3000)], 2, True)
        self.assertIn('incomplete_bus_status', missing['warnings'])
        self.assertIn('incomplete_local_plans', missing['warnings'])
        for field, bad, flag in [
                (b'EPSEL=70', b'EPSEL=70,1400,501,2,4,0', 'plan_does_not_match_draw'),
                (b'EPSEL=70', b'EPSEL=71,1400,500,2,4,0', 'plan_does_not_match_clock'),
                (b'EPSTAT=70', b'EPSTAT=70,6500000,200,240,38,3', 'writes_blocked_by_busy')]:
            copy = list(lines)
            copy[next(j for j, row in enumerate(copy) if row.startswith(field))] = bad
            self.assertIn(flag, report(copy, 2)['warnings'])
        for bad in (b'EPSEL=0,100,121,1,1,0', b'EPSEL=0,100,90,0,1,0',
                    b'EPSEL=0,500,500,0,1,1', b'EPSEL=1,2,-3,4,5,2',
                    b'EPSTAT=40,6500000,90,1', b'EPSTAT=60,6500000,0,0,-1,0'):
            with self.assertRaises(ValueError):
                report([packet(1, 0), bad, *LOCAL, packet(2, 3000)], 2)

    def test_powered_refresh(self):
        first, last = packet(1, 3), packet(2, 3003)
        tick = b'EPSTAT=10,6500000,120431,280,0,0'
        transfer = b'EPX=10,521,0,1,0,96000,1499,1741'
        draw = [FULL[0], tick, FULL[1], transfer, *FULL[2:]]
        for code, reason in [(1, 'scheduled'), (2, 'predictive'), (3, 'photo_return')]:
            plan = [b'EPSEL=10,48000,48000,0,1,2'] if code == 2 else []
            lines = [first, f'EPSW=10,{code},1,24'.encode(), *plan, *draw, last]
            r = report(lines, 2, True)
            self.assertFalse(r['warnings'])
            self.assertEqual(r['power']['reset_reasons'], {reason: 1})
            self.assertEqual(r['power']['reset_setup_ms']['median'], 24)
            self.assertEqual(r['power']['uncertain_wait_ms'], {'n': 0})
        self.assertIsNone(report([first, *draw, last], 2)['power'])
        for line, warning in [(b'EPSW=11,1,1,24', 'reset_mismatch'),
                              (b'EPSW=10,2,1,24', 'reset_mismatch'),
                              (b'EPSW=10,1,0,24', 'reset_failure')]:
            self.assertIn(warning, report([first, line, *draw, last], 2)['warnings'])
        for block in [[b'EPSW=10,1,1,24'] * 2 + draw, [*draw, b'EPSW=22,1,1,24']]:
            self.assertIn('unpaired_reset', report([first, *block, last], 2)['warnings'])
        r = report([first, b'EPSW=10,1,1,24', *LOCAL, last], 2)
        self.assertIn('reset_mismatch', r['warnings'])

    def test_uncertain_activation_never_becomes_success(self):
        first, last = packet(1, 3), packet(2, 3003)
        data = [first, b'EPUNC=247,1,1,1,1398', b'EPUNC=255,0,1,0,15000', *LOCAL, last]
        r = report(data, 2)
        self.assertEqual(r['warnings'], {'uncertain_activation': 2})
        self.assertEqual(r['power']['uncertain_wait_ms']['max'], 15000)
        self.assertEqual(r['power']['no_spi_ack'], 1)
        self.assertEqual(r['power']['saw_high'], 2)
        self.assertEqual(r['power']['released'], 1)
        for bad in [b'EPUNC=255,2,0,1,98', b'EPUNC=255,1,-1,1,0', b'EPUNC=0,1,0,1,10',
                    b'EPUNC=255,0,1,1', b'EPUNC=255,0,1,1,-1', b'EPSW=9,0,1,24',
                    b'EPSW=10,4,1,15', b'EPSW=10,1,2,24', b'EPSW=4294967296,1,1,24',
                    b'EPSW=10,1,1,-1', b'EPSW=10,1,1']:
            with self.assertRaises(ValueError):
                report([first, bad, *LOCAL, last], 2)

    def test_after_full_reload(self):
        for warm, size, loads in ((1, 48000, 0), (0, 96000, 1)):
            rows = [packet(1, 0), FULL[0], b'EPSTAT=10,6500000,11031,280,0,0',
                    FULL[1], b'EPX=10,513,0,1,0,96000,1499,1741', *FULL[2:],
                    b'EPWEAR=18,2,500,10,255', b'EPSTAT=20,6500000,991,24,0,0',
                    b'paint fast windows=1 bytes=48000 drive=824 total=932 ok=1',
                    f'EPX=20,513,{warm},0,0,{size},824,933'.encode(),
                    b'EPD=OK', packet(2, 3000)]
            r = report(rows, 2, True)
            self.assertFalse(r['warnings'])
            self.assertEqual(r['next_after_full'], dict(observed=1, whole_diff=1))
            self.assertEqual(r['following_transfer']['cold_dual_plane'], loads)
            self.assertEqual(r['following_transfer']['total'], size)
            self.assertEqual(r['base_delay_ms']['median'], 14)
            self.assertEqual(r['base_duration_ms']['median'], 830)
            no_epx = [x for x in rows if b'EPX=' not in x]
            self.assertIn('incomplete_plane_transfers', report(no_epx, 2, True)['warnings'])
            if not warm:
                rows[-3] = b'EPX=20,513,0,0,0,48000,824,933'
                self.assertIn('plane_transfer_mismatch', report(rows, 2, True)['warnings'])
        for bad in (b'EPMIR=20,1,1200,801,480,2', b'EPBASE=2,3,0,1,-10'):
            with self.assertRaises(ValueError):
                report([packet(1, 0), bad, packet(2, 3000)], 2)

    def test_pixel_payload(self):
        transfer = b'EPX=180,513,1,0,0,1500,824,846'
        first, last = packet(3, 100), packet(4, 3100)
        lines = [first, *LOCAL[:2], b'EPSEL=180,900,500,3,4,0',
                 b'EPSTAT=180,6500000,909,10,0,0', LOCAL[2], transfer,
                 *LOCAL[3:], last]
        r = report(lines, 2, True)
        self.assertFalse(r['warnings'])
        self.assertEqual(r['pixel_bytes']['local']['total'], 1500)
        self.assertEqual(r['drive_ms']['local']['median'], 824)
        self.assertEqual(r['overhead_ms']['local']['median'], 21)
        for corrupt in (b'EPX=181,513,1,0,0,1500,824,846',
                        b'EPX=180,513,1,0,0,450,824,846',
                        b'EPX=180,513,1,1,0,1500,824,846'):
            self.assertIn('plane_transfer_mismatch',
                          report([corrupt if row == transfer else row for row in lines], 2)['warnings'])
        with self.assertRaises(ValueError):
            report([first, *LOCAL, b'EPX=0,2,1', last], 2)
        self.assertIn('incomplete_plane_transfers',
                      report([first, *LOCAL, transfer, *LOCAL, last], 2)['warnings'])
        self.assertIn('unpaired_plane_transfer',
                      report([first, *LOCAL, transfer, transfer, last], 2)['warnings'])

    def test_mixed_page_is_not_a_stationary_run(self):
        data = [packet(1, 2), *LOCAL, b'key=2', b'VIS=300,3,40,1,932,0,1',
                b'INKCARD-BK7258 4.0.7 DISPLAY', packet(2, 3002)]
        self.assertEqual(report(data, 2)['warnings'],
                         dict(manual_input=1, outside_home_view=1, reboot=1))

    def test_home_request_with_no_drive(self):
        vis = b'VIS=4500,0,0,3146241,6,0,0,0,84,93,0'
        ack = b'AQD=4500,84,0,0,84,1'
        valid = [packet(80, 3000), *LOCAL, vis, ack, b'EPD=OK', packet(81, 6000)]
        r = report(valid, 2)
        self.assertFalse(r['warnings'])
        self.assertEqual((r['driver_ok'], r['home_ok_without_drive']), (1, 1))
        # Missing telemetry for a normal drive must still be reported.
        for invalid in [[vis.replace(b',6,', b',849,'), ack], [vis, ack.replace(b'4500', b'4499')],
                        [vis], [ack], [vis, ack, b'EPQ=4500,3,830'],
                        [vis.replace(b'3146241', b'3146243'), ack]]:
            result = report([*valid[:-4], *invalid, *valid[-2:]], 2)
            self.assertIn('incomplete_driver_pairs', result['warnings'])
            self.assertEqual(result['home_ok_without_drive'], 0)

    @staticmethod
    def stationary_draw(tick, event):
        return [event.replace(b'@', str(tick).encode()),
                f'EPWEAR={(tick+1710) % 2**32},0,0,0,247'.encode(),
                f'EPSTAT={tick},6500000,175100,862,0,0'.encode(), FULL[1],
                f'EPX={tick},521,0,1,0,96000,1499,1741'.encode(), *FULL[2:]]

    def test_paper_wrap_and_privacy(self):
        start = 2**32 - 1000000
        rows = [packet(5, start - 1),
                *self.stationary_draw(start, b'EPSHIFT=@,4,-2,-1'),
                *self.stationary_draw(810000, b'EPSHIFT=@,0,0,0'),
                *self.stationary_draw(820000, b'EPHOLD=@,1800,512,512'),
                *self.stationary_draw(830000, b'EPHOLD=@,1820,0,1536'),
                packet(6, 840000)]
        got = report(rows, 2, True)
        self.assertFalse(got['warnings'])
        self.assertEqual(got['stationary']['positions'], [4, 0])
        self.assertEqual(got['stationary']['shift_interval_ms']['median'], 1810000)
        self.assertEqual(got['stationary']['changed_tile_age_s']['median'], 1810)
        self.assertNotIn(str(start), json.dumps(got))

    def test_unconfirmed_paper(self):
        frame = self.stationary_draw(123, b'EPSHIFT=@,1,-1,2')
        for data in [frame[:1], frame[:4], [frame[0], *LOCAL],
                     [frame[0], *frame[2:]], [b'EPSHIFT=11,1,-1,2', *frame[1:]],
                     [*frame[:4], frame[4].replace(b'96000', b'48000'), *frame[5:]]]:
            r = report([packet(1, 0), *data, packet(2, 3000)], 2)
            self.assertTrue(r['warnings'])
            self.assertFalse(r['stationary']['positions'])
        r = report([packet(1, 0), *frame, *self.stationary_draw(2000, frame[0].replace(b'123', b'@')),
                    packet(2, 4000)], 2, True)
        self.assertEqual(r['warnings'], dict(early_shift=1, position_sequence=1))

    def test_invalid_paper(self):
        for bad in (b'EPSHIFT=10,1,0,0', b'EPSHIFT=10,5,1,-1', b'EPSHIFT=-1,0,0,0',
                    b'EPHOLD=100,1799,512,512', b'EPHOLD=10,1800,511,1535',
                    b'EPHOLD=10,1900,513,512', b'EPHOLD=1,1', b'EPHOLD=1,1800,0,384001'):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                report([packet(1, 0), bad, packet(2, 3000)], 2)

    def test_percentiles(self):
        self.assertEqual(timings([]), dict(n=0))
        self.assertEqual(timings(range(100)), dict(n=100, median=49.5, p95=94, max=99))


if __name__ == '__main__':
    unittest.main()
