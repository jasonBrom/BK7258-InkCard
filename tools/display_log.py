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
EVENT = re.compile(rb'\b(EPMIR|EPBASE|EPWEAR|TF_log)=([^\s\x1b]*)')
FIELDS = {b'EPMIR': 6, b'EPBASE': 5, b'EPWEAR': 5, b'TF_log': 1}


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


def report(lines, samples):
    if samples < 2:
        raise ValueError('select at least two samples')
    prev = None
    intervals, mirrors, full_spacing = [], [], []
    times = {mode: [] for mode in ['local', 'fast', 'full']}
    status = Counter()
    flags = Counter()
    counts = Counter()
    elapsed = 0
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
        if b'paint ' in line:
            p = DRAW.search(line)
            if p:
                mode, _, _, _, total, ok = p.groups()
                if ok == b'1':
                    times[mode.decode('ascii')].append(int(total))
                else:
                    flags['paint_failure'] += 1
            elif re.search(rb'\bpaint (local|fast|full)\b', line):
                raise ValueError('incomplete paint record')
        if b'EPD=' in line:
            if re.search(rb'\bEPD=OK\b', line):
                counts['driver_ok'] += 1
            else:
                flags['driver_error'] += 1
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
            elif name == b'EPMIR':
                mirrors.append(v[5])
                if v[1] != 1:
                    flags['mirror_failure'] += 1
            elif name == b'EPBASE':
                counts['after_full'] += 1
                if v[3] != 1:
                    flags['after_full_failure'] += 1
            elif name == b'EPWEAR':
                counts['wear'] += 1
                tick, passes, flips, peak, mode = v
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
    paints = sum(map(len, times.values()))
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
        'driver_ok': counts['driver_ok'],
        'mirror_ms': timings(mirrors),
        'after_full': counts['after_full'],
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
    args = parser.parse_args()
    results = []
    for i, path in enumerate(args.files, 1):
        try:
            with path.open('rb') as stream:
                results.append(report(stream, args.samples))
        except OSError:
            parser.error(f'input {i} could not be read')
        except ValueError as err:
            parser.error(f'input {i}: {err}')
    # No source paths, client IDs, environmental readings, or timestamps.
    print(json.dumps(results, indent=2))
    return int(any(r['warnings'] for r in results))


if __name__ == '__main__':
    sys.exit(main())
