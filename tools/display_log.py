"""Summarise a stationary air-page run without printing sensor data.

Read existing, line-based 4.0.x UART logs. No device/network access. Compare
the interval starting at the first AQ2 record and ending at the Nth.
A partial interval, a damaged AQ packet, a reboot, or missing records must
not silently yield a clean result. Optical contrast cannot be read from UART.
"""
import argparse
from collections import Counter
import json
from pathlib import Path
import re
from statistics import median
import sys
import zlib


U32 = (1 << 32) - 1
AIR = re.compile(rb'\bAQ2=([-\d,]+),(\d+)(?![\w,])')
DRAW = re.compile(
    rb'\bpaint (local|fast|full) windows=(\d+) bytes=(\d+) '
    rb'drive=(\d+) total=(\d+) ok=([01])\b'
)
EVENT = re.compile(rb'\b(EPMIR|EPBASE|EPWEAR|EPSTAT|EPSEL|EPX|EPSW|EPUNC|EPHOLD|EPSHIFT|TF_log)=([^\s\x1b]*)')
FIELDS = {b'EPMIR': 6, b'EPBASE': 5, b'EPWEAR': 5, b'TF_log': 1,
          b'EPSTAT': 6, b'EPSEL': 6, b'EPX': 8, b'EPSW': 4, b'EPUNC': 5,
          b'EPHOLD': 4, b'EPSHIFT': 4}
HOME_OFFSETS = ((0, 0), (-1, 2), (2, 1), (1, -2), (-2, -1))
HOLD_SECONDS = 1800


def timings(values):
    if not values:
        return {'n': 0}
    data = sorted(values)
    # Order statistic at index floor(0.95 * (n - 1)), no interpolation.
    return {'n': len(data), 'median': median(data),
            'p95': data[(len(data) - 1) * 95 // 100], 'max': data[-1]}


def air_packet(line):
    m = AIR.search(line)
    if not m or line.count(b'AQ2=') != 1:
        raise ValueError('incomplete AQ2 packet')
    body, checksum = m.groups()
    parts = body.split(b',')
    if (len(parts) != 37 or len(checksum) > 10 or
            any(not re.fullmatch(rb'-?\d{1,10}', p) for p in parts)):
        raise ValueError('unexpected AQ2 layout')
    if zlib.crc32(body) != int(checksum):
        raise ValueError('AQ2 CRC mismatch')
    seq, tick = map(int, parts[:2])
    if not (0 <= seq <= U32 and 0 <= tick <= U32):
        raise ValueError('invalid AQ2 counter')
    return seq, tick


def report(lines, samples, require_bus=False):
    if samples < 2:
        raise ValueError('select at least two samples')
    prev = None
    intervals, mirrors, full_spacing = [], [], []
    post_full, base_delays, base_waits = [], [], []
    times = {mode: [] for mode in ['local', 'fast', 'full']}
    drives = {name: [] for name in times}
    overhead = {name: [] for name in times}
    payload = {name: [] for name in times}
    pending = last_status = None
    preview = None
    confirmed = drew = False
    status = Counter()
    flags = Counter()
    counts = Counter()
    elapsed = 0
    plans = Counter()
    clock = Counter()
    counters = None
    bus_deltas = [0, 0]
    selected = None
    pending_reset = None
    reset_ms, uncertain_ms = [], []
    reset_reasons = Counter()
    last_kind = None
    # EPHOLD and EPSHIFT precede EPWEAR, EPSTAT, paint, then EPX.
    # Only credit events paired with a successful full, dual-plane draw.
    pending_paper = paper_wear = last_shift = None
    positions, shift_intervals, held_seconds = [], [], []
    last_full = None
    # EPWEAR belongs to the current draw. A zeroed counter dump follows
    # a full drive. Keep the last non-reset values for context only.
    previous_wear = None
    at_full = []
    for line in lines:
        if b'AQ2=' in line:
            serial, now = air_packet(line)
            if prev is not None:
                if ((serial - prev[0]) & U32) != 1:
                    raise ValueError('AQ2 discontinuity (missing, duplicate, or reboot)')
                dt = (now - prev[1]) & U32
                if not 0 < dt < (1 << 31):
                    raise ValueError('ambiguous or non-increasing device clock')
                intervals.append(dt)
                elapsed += dt
                if len(intervals) == samples - 1:
                    break
            prev = serial, now
            continue
        if prev is None:
            continue
        view = re.search(rb'\bVIS=\d+,(\d+),(\d+),', line)
        if view and view.groups() != (b'0', b'0'):
            flags['outside_home_view'] += 1
        if re.search(rb'\bkey=\d+\b', line):
            flags['manual_input'] += 1
        if b'INKCARD-BK7258 ' in line:
            flags['reboot'] += 1
        # Calling epd_present with a byte-identical frame returns OK
        # without activating the panel. Accept this only for a paired,
        # fast VIS/AQD home render and no intervening bus activity.
        if b'VIS=' in line:
            m = re.search(rb'\bVIS=(\d+),0,0,(\d+),(\d+),0,0,[01],(\d+),\d+,0(?![\w,])', line)
            preview = None
            confirmed = False
            if m and not drew:
                tick, policy, duration, serial = map(int, m.groups())
                if duration < 100 and policy & (1 << 20) and not policy & 14:
                    preview = tick, serial
        if b'AQD=' in line:
            m = re.search(rb'\bAQD=(\d+),\d+,[01],[01],(\d+),1(?![\w,])', line)
            confirmed = bool(m and tuple(map(int, m.groups())) == preview)
        if re.search(rb'\b(?:EPQ|EPSEL|EPSTAT|EPX|EPMIR|EPWEAR|EPSW|EPUNC|EPHOLD|EPSHIFT)=', line):
            drew = True
        if b'paint ' in line:
            drew = True
            p = DRAW.search(line)
            if p:
                mode, windows, size, drive, total, ok = p.groups()
                if pending_reset is not None:
                    reset_tick, reason = pending_reset
                    if (reset_tick != last_status or mode != b'full' or
                            (reason == 2) != bool(selected and selected[5])):
                        flags['reset_mismatch'] += 1
                    pending_reset = None
                paper = pending_paper
                if paper is not None:
                    if (paper[1][0] != last_status or mode != b'full' or ok != b'1'
                            or (windows, size) != (b'1', b'48000') or paper_wear != 0xF7):
                        flags['paper_mismatch'] += 1
                        paper = None
                    pending_paper = paper_wear = None
                if ok == b'1':
                    name = mode.decode('ascii')
                    if not (1 <= int(windows) <= 18 and 1 <= int(size) <= 48000
                            and 0 < int(drive) <= int(total) <= U32):
                        raise ValueError('invalid drive size or timing')
                    times[name].append(int(total))
                    drives[name].append(int(drive))
                    overhead[name].append(int(total) - int(drive))
                    if pending is not None and pending[-1] is not None:
                        flags['unpaired_paper'] += 1
                    pending = name, int(size), int(drive), last_status, last_kind == b'full', paper
                    last_status = None
                    if last_kind == b'full':
                        counts['following'] += 1
                        counts['whole_after_full'] += int(mode == b'fast')
                    last_kind = mode
                    if selected is not None:
                        _, _, new, _, n, reason = selected
                        if (int(size) != new or int(windows) != n or
                                mode != (b'full' if reason else b'local')):
                            flags['plan_does_not_match_draw'] += 1
                        selected = None
                else:
                    flags['paint_failure'] += 1
            elif re.search(rb'\bpaint (local|fast|full)\b', line):
                raise ValueError('incomplete paint record')
        if b'EPD=' in line:
            if re.search(rb'\bEPD=OK\b', line):
                if confirmed and not drew:
                    counts['no_drive'] += 1
                else:
                    counts['driver_ok'] += 1
            else:
                flags['driver_error'] += 1
            drew = confirmed = False
            preview = None
        for name, data in EVENT.findall(line):
            parts = data.split(b',')
            if (len(parts) != FIELDS[name] or
                    any(not re.fullmatch(rb'-?\d{1,10}', p) for p in parts)):
                raise ValueError('incomplete display or TF event')
            v = list(map(int, parts))
            if name == b'TF_log':
                status[v[0]] += 1
                if v[0] != 0:
                    flags['tf_failure'] += 1
            elif name in (b'EPSHIFT', b'EPHOLD'):
                if not 0 <= v[0] <= U32:
                    raise ValueError('invalid paper clock')
                if name == b'EPSHIFT':
                    _, index, x, y = v
                    if not 0 <= index < len(HOME_OFFSETS) or (x, y) != HOME_OFFSETS[index]:
                        raise ValueError('invalid home position')
                else:
                    _, age, erased, flips = v
                    if (not HOLD_SECONDS <= age <= 65535 + U32 // 1000
                            or not 0 <= erased <= flips <= 480 * 800
                            or (erased < 512 and flips < 1536)):
                        raise ValueError('invalid stationary change')
                if pending_paper is not None or last_status is not None:
                    flags['unpaired_paper'] += 1
                pending_paper, paper_wear = (name, v), None
            elif name == b'EPSW':
                tick, reason, configured, duration = v
                if (not 0 <= tick <= U32 or reason not in (1, 2, 3)
                        or configured not in (0, 1) or not 0 <= duration <= U32):
                    raise ValueError('invalid software reset')
                if pending_reset is not None:
                    flags['unpaired_reset'] += 1
                pending_reset = tick, reason
                reset_reasons[{1: 'scheduled', 2: 'predictive', 3: 'photo_return'}[reason]] += 1
                if configured:
                    reset_ms.append(duration)
                else:
                    flags['reset_failure'] += 1
            elif name == b'EPUNC':
                mode, tx_failed, seen, released, duration = v
                if (mode not in (0xF7, 0xFF, 0xCF, 0xCC, 0x0C, 0xB9, 0x03)
                        or any(x not in (0, 1) for x in v[1:4]) or not 0 <= duration <= U32):
                    raise ValueError('invalid activation failure')
                # BUSY eventually going low does not imply a known image.
                flags['uncertain_activation'] += 1
                counts['no_spi_ack'] += tx_failed
                counts['saw_high'] += seen
                counts['released'] += released
                uncertain_ms.append(duration)
            elif name == b'EPMIR':
                if (any(x < 0 or x > U32 for x in v) or v[1] > 1
                        or not 0 < v[2] <= 96000 or not 0 < v[3] <= 800 or not 0 < v[4] <= 480):
                    raise ValueError('invalid mirror record')
                mirrors.append(v[5])
                if v[1] != 1:
                    flags['mirror_failure'] += 1
            elif name == b'EPBASE':
                if any(x < 0 or x > U32 for x in v) or v[3] > 1:
                    raise ValueError('invalid base pass')
                if v[2] != 0:
                    flags['base_outside_home_view'] += 1
                if v[3]:
                    base_delays.append(v[1])
                    base_waits.append(v[4])
                counts['after_full'] += 1
                if v[3] != 1:
                    flags['after_full_failure'] += 1
            elif name == b'EPX':
                tick, _, warm, full, rapid, sent, drive, total = v
                if (any(x < 0 or x > U32 for x in v) or warm > 1 or full > 1 or rapid > 1
                        or not 0 < sent <= 4 * 48000 or not 0 < drive <= total):
                    raise ValueError('invalid plane transfer record')
                if pending is None:
                    flags['unpaired_plane_transfer'] += 1
                    continue
                kind, size, expected_drive, stamp, follows_full, paper = pending
                pending = None
                if ((stamp is not None and stamp != tick) or full != (kind == 'full')
                        or rapid or sent < size or drive != expected_drive
                        or (kind == 'local' and not warm) or (full and warm)
                        or (not warm and sent != 96000)):
                    flags['plane_transfer_mismatch'] += 1
                elif paper is not None:
                    if paper[0] == b'EPHOLD':
                        held_seconds.append(paper[1][1])
                    else:
                        index = paper[1][1]
                        # A recording may start mid-session. Never infer
                        # the start of a dwell from the first UART sample.
                        if last_shift is not None:
                            spacing = (tick - last_shift) & U32
                            shift_intervals.append(spacing)
                            if spacing < HOLD_SECONDS * 1000:
                                flags['early_shift'] += 1
                            if index != (positions[-1] + 1) % len(HOME_OFFSETS):
                                flags['position_sequence'] += 1
                        positions.append(index)
                        last_shift = tick
                payload[kind].append(sent)
                if follows_full:
                    # A 48 kB target can be a warm differential. Measure
                    # actual traffic before calling it a two-plane reload.
                    post_full.append(sent)
                    counts['post_full_reload'] += int(kind == 'fast' and not warm and sent == 96000)
            elif name == b'EPSTAT':
                tick, hz, before_us, after_us, lows, rejects = v
                if not hz or any(x < 0 or x > U32 for x in v):
                    raise ValueError('invalid bus status')
                if last_status is not None:
                    flags['unpaired_bus_status'] += 1
                last_status = tick
                clock[hz] += 1
                if selected is not None and selected[0] != tick:
                    flags['plan_does_not_match_clock'] += 1
                # Firmware reports cumulative counters. Do not attribute
                # incidents before the observation window to this run.
                if counters is not None:
                    for i, (a, b) in enumerate(zip(counters, (lows, rejects))):
                        step = (b - a) & U32
                        if step >= 1 << 31:
                            raise ValueError('bus counter reset')
                        bus_deltas[i] += step
                counters = lows, rejects
            elif name == b'EPSEL':
                tick, before, after, n, m, reason = v
                if (not 0 <= tick <= U32 or not 0 < after <= before <= 48000
                        or reason not in (0, 1, 2)):
                    raise ValueError('invalid transfer plan')
                if selected is not None:
                    flags['unpaired_plan'] += 1
                selected = v
                if reason:
                    if (before, after, n, m) != (48000, 48000, 0, 1):
                        raise ValueError('invalid predictive clear')
                    plans['projected_flips' if reason == 1 else 'projected_tile'] += 1
                else:
                    if not 0 < n <= 18 or not 0 < m <= 18:
                        raise ValueError('invalid display window count')
                    plans['local'] += 1
                    plans['split'] += int(after < before)
                    plans['before'] += before
                    plans['after'] += after
                    plans['windows_before'] += n
                    plans['windows_after'] += m
            elif name == b'EPWEAR':
                counts['wear'] += 1
                tick, passes, flips, peak, mode = v
                if pending_paper is not None:
                    if paper_wear is not None:
                        flags['unpaired_paper'] += 1
                    paper_wear = mode
                if mode == 0xF7:
                    if last_full is not None:
                        full_spacing.append((tick - last_full) & U32)
                    last_full = tick
                    at_full.append(previous_wear)
                    previous_wear = None
                else:
                    previous_wear = {'passes': passes, 'flips': flips, 'peak': peak}
    if len(intervals) != samples - 1:
        raise ValueError(f'only {len(intervals) + int(prev is not None)} of {samples} samples')
    if pending_paper is not None or (pending is not None and pending[-1] is not None):
        flags['unpaired_paper'] += 1
    paints = sum(map(len, times.values()))
    if selected is not None:
        flags['unpaired_plan'] += 1
    if pending_reset is not None:
        flags['unpaired_reset'] += 1
    transfers = sum(map(len, payload.values()))
    if (require_bus or transfers) and transfers != paints:
        flags['incomplete_plane_transfers'] += 1
    if last_status is not None:
        flags['unpaired_bus_status'] += 1
    if require_bus or clock or plans:
        if sum(clock.values()) != paints:
            flags['incomplete_bus_status'] += 1
        if plans['local'] != len(times['local']):
            flags['incomplete_local_plans'] += 1
        if bus_deltas[1]:
            flags['writes_blocked_by_busy'] += bus_deltas[1]
    if not paints:
        flags['no_paint_events'] += 1
    if counts['driver_ok'] != paints:
        flags['incomplete_driver_pairs'] += 1
    if counts['wear'] != paints:
        flags['incomplete_air_counters'] += 1
    if len(at_full) != len(times['full']):
        flags['incomplete_full_pairs'] += 1
    return {
        'samples': samples,
        'elapsed_ms': elapsed,
        'sample_interval_ms': timings(intervals),
        'paint_ms': {k: timings(v) for k, v in times.items()},
        'drive_ms': {k: timings(v) for k, v in drives.items()},
        'overhead_ms': {k: timings(v) for k, v in overhead.items()},
        # Actual 24h + 26h pixel payload including immediate mirrors.
        # Excludes register traffic and the zero-payload base pass.
        'pixel_bytes': None if not transfers else {
            k: dict(timings(v), total=sum(v)) for k, v in payload.items()},
        'driver_ok': counts['driver_ok'],
        'home_ok_without_drive': counts['no_drive'],
        'next_after_full': {'observed': counts['following'], 'whole_diff': counts['whole_after_full']},
        'following_transfer': {'cold_dual_plane': counts['post_full_reload'],
                               'bytes': timings(post_full), 'total': sum(post_full)},
        'base_delay_ms': timings(base_delays),
        'base_duration_ms': timings(base_waits),
        'bus': None if counters is None else {
            'requested_spi_hz': dict(clock),
            'low_rechecks': bus_deltas[0],
            'blocked_writes': bus_deltas[1],
            'local_frames': plans['local'],
            'split_frames': plans['split'],
            'target_bytes_before': plans['before'],
            'target_bytes_after': plans['after'],
            'windows_before': plans['windows_before'],
            'windows_after': plans['windows_after'],
            'predictive_clears': {'flips': plans['projected_flips'], 'tile': plans['projected_tile']},
        },
        'power': None if not (reset_reasons or uncertain_ms) else {
            'reset_reasons': dict(reset_reasons),
            'reset_setup_ms': timings(reset_ms),
            'uncertain_wait_ms': timings(uncertain_ms),
            'no_spi_ack': counts['no_spi_ack'],
            'saw_high': counts['saw_high'],
            'released': counts['released'],
        },
        'mirror_ms': timings(mirrors),
        'after_full': counts['after_full'],
        'stationary': {'positions': positions, 'shift_interval_ms': timings(shift_intervals),
                       'changed_tile_age_s': timings(held_seconds)},
        'full_spacing_ms': timings(full_spacing),
        'last_counters_before_full': at_full,
        'tf_status': dict(status),
        'warnings': dict(flags),
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('files', type=Path, nargs='+')
    parser.add_argument('--samples', type=int, required=True,
                        help='number of AQ2 records, including both endpoints')
    parser.add_argument('--require-bus', action='store_true',
                        help='expect 4.0.7+ EPSTAT, EPX and EPSEL diagnostics for applicable draws')
    parser.add_argument('--require-shift', action='store_true',
                        help='require at least one confirmed 4.0.29+ home position change')
    args = parser.parse_args()
    results = []
    for i, path in enumerate(args.files, 1):
        try:
            with path.open('rb') as stream:
                result = report(stream, args.samples, args.require_bus)
                if args.require_shift and not result['stationary']['positions']:
                    result['warnings']['no_home_shift'] = 1
                results.append(result)
        except OSError:
            parser.error(f'input {i} could not be read')
        except ValueError as err:
            parser.error(f'input {i}: {err}')
    # No source paths, client IDs, environmental readings, or timestamps.
    print(json.dumps(results, indent=2))
    return int(any(r['warnings'] for r in results))


if __name__ == '__main__':
    sys.exit(main())
