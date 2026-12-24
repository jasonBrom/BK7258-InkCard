"""Compare fixed and adaptive schedules at the simulated display bus.

No database, saved measurements, serial port, SDK or wall-clock delays.
Each day has the same three-second sensor input for the two schedules.
Raw display drive times depend on the chosen BUSY fixture and are not mAh.
"""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile


def series(path: Path):
    """Use one continuous run of valid channels, without filling gaps."""
    sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
    import air_records
    records, invalid, _ = air_records.load([path])
    if invalid:
        raise ValueError("Check failed for one or more sensor records")
    runs, current = [], []
    for row in records:
        valid = (row["board_status"] in ("live", "legacy") and row["climate_usable"]
                 and all(row[key] is not None for key in ("iaq", "tvoc", "eco2_ppm"))
                 and 0 <= row["tvoc_eq_ppb"] <= 10000000)
        if not valid or (current and (
            ((row["serial"] - current[-1]["serial"]) & 0xffffffff) != 1
            or not 2650 <= ((row["uptime_ms"] - current[-1]["uptime_ms"]) & 0xffffffff) <= 3400
        )):
            if current:
                runs.append(current)
            current = []
        if valid:
            current.append(row)
    rows = max([*runs, current], key=len)[:28800]
    if len(rows) < 200:
        raise ValueError("Need at least ten uninterrupted minutes of valid channels")
    print(f"local records={len(records)} replay={len(rows)} at nominal 3 s", flush=True)
    values = []
    for row in rows:
        climate = (("board_temp_centi", "board_rh_centi", "board_pa") if row["board_status"] == "live"
                   else ("temp_centi", "rh_centi", "pressure_pa"))
        keys = (*climate, "gas_ohm", "iaq_x10", "accuracy", "tvoc_eq_ppb", "tvoc_accuracy",
                "eco2_ppm", "eco2_accuracy")
        values.append(" ".join(str(int(row[k])) for k in keys))
    return ("\n".join(values) + "\n").encode("ascii")


def run_pair(feed, driver, scenario, adaptive, samples=None):
    env = dict(os.environ, INK_DAY=f"{scenario}{adaptive}")
    with subprocess.Popen([feed], env=env, stdin=subprocess.PIPE, stdout=subprocess.PIPE) as p:
        with subprocess.Popen([driver], stdin=p.stdout, stdout=subprocess.PIPE) as panel:
            p.stdout.close()
            if samples:
                p.stdin.write(samples)
            p.stdin.close()
            result, _ = panel.communicate()
            if p.wait() or panel.returncode:
                raise RuntimeError("air publication or panel replay failed")
    sent, skipped, clean, starts, spi, busy = map(int, result.split())
    print(("still", "drift", "local")[scenario], ("adaptive" if adaptive else "fixed"),
          f"requests={sent} skipped={skipped} full={clean} starts={starts} SPI_bytes={spi} "
          f"drive_ms={busy}", flush=True)
    return sent, starts, spi, busy


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sanitize", action="store_true")
    parser.add_argument("--aq2", type=Path, nargs="+",
                        help="Replay each local AQ2/AQE log instead of synthetic input")
    args = parser.parse_args()
    tests = Path(__file__).resolve().parent
    ap = tests.parent / "project" / "ap"
    flags = [os.environ.get("CC", "gcc"), "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror",
             "-DBADGE_EPD_ENABLE=1", "-DBOOK_HOST_TEST", "-I"+str(tests/"mock"), "-I"+str(ap)]
    if args.sanitize:
        flags.extend(["-fsanitize=address,undefined", "-fno-omit-frame-pointer", "-no-pie"])
    with tempfile.TemporaryDirectory() as tmp:
        feed, driver = [Path(tmp)/(part+(".exe" if os.name == "nt" else ""))
                        for part in ("air", "display")]
        common = [ap/"terminal.c", ap/"badge_core.c"]
        subprocess.run(flags + ["-DINK_ENERGY_TRACE", tests/"test_air.c", *common,
                       *(ap/(m+".c") for m in ("ui", "controller", "book", "elevation", "tag")),
                       tests/"mock/books.c", "-lm", "-o", feed], check=True)
        subprocess.run(flags + [tests/"replay_energy.c", *common, ap/"display.c", "-lm", "-o", driver],
                       check=True)
        if args.aq2:
            for log in args.aq2:
                samples = series(log)
                for adaptive in (0, 1):
                    run_pair(feed, driver, 2, adaptive, samples)
            return
        for scenario in [0, 1]:
            baseline = run_pair(feed, driver, scenario, 0)
            governed = run_pair(feed, driver, scenario, 1)
            if governed[0] >= baseline[0]:
                raise RuntimeError("no reduction in publication requests")
            if scenario and any(a >= b for a, b in zip(governed[1:], baseline[1:])):
                raise RuntimeError("no reduction in panel workload in drifting room")


if __name__ == "__main__":
    main()
