"""Replay the UI on a simulated SSD1677, optionally against a previous AP directory.

Run tests/story_frames.py first, with SDK_DIR and INK_FRAMES set. A comparison
builds the two driver variants against the same headers, tests and frame files.
No recordings or serial connection are needed.
"""
import argparse
import csv
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

TESTS = Path(__file__).resolve().parent
AP = TESTS.parent / "project" / "ap"
KEY = "group settle pattern turn role frame drive full crc i".split()


def replay(temp, frames, driver, mode):
    # Include lookup for the .inc starts in the test file's directory and
    # then the specified -I paths. Isolate the two selected source files.
    shutil.copyfile(driver / "display.c", temp / "display.c")
    shutil.copyfile(mode / "display_mode.inc", temp / "display_mode.inc")
    exe = temp / "pages"
    subprocess.run([
        os.environ.get("CC", "gcc"), "-std=c11", "-Wall", "-Wextra", "-Werror", "-O2",
        "-DBOOK_HOST_TEST", "-DBADGE_EPD_ENABLE=1", "-I" + str(temp),
        "-I" + str(TESTS), "-I" + str(TESTS / "mock"), "-I" + str(AP),
        TESTS / "replay_pages.c", temp / "display.c", AP / "badge_core.c",
        AP / "terminal.c", "-lm", "-o", exe,
    ], check=True)
    result = subprocess.run([exe], cwd=frames, check=True, capture_output=True)
    rows = list(csv.DictReader(result.stdout.decode("ascii").splitlines()))
    if len(rows) != 71 * 7 * 4 or any(int(row["i"]) != i for i, row in enumerate(rows)):
        raise RuntimeError("incomplete transition trace")
    print(result.stderr.decode("ascii").strip(), flush=True)
    return rows, result.stderr


def report(rows):
    values = {k: sum(int(r[k]) for r in rows)
              for k in ("front", "idle", "sends", "background", "cold", "full", "drive")}
    print(values, flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--frames", default=os.environ.get("INK_FRAMES"), type=Path)
    parser.add_argument("--compare", type=Path, help="4.0.8 firmware/project/ap directory")
    args = parser.parse_args()
    if not args.frames or not all((args.frames / f"{name}.raw").is_file()
                                  for name in ("lighthouse", "desk_138", "tf_portrait")):
        parser.error("Generate the raw UI with INK_FRAMES and tests/story_frames.py first.")
    with tempfile.TemporaryDirectory() as directory:
        path = Path(directory)
        if args.compare:
            before = replay(path, args.frames, args.compare, args.compare)
            report(before[0])
            packed = replay(path, args.frames, AP, args.compare)
            if packed != before:
                raise RuntimeError("changing tile reuse changed the command or pixel trace")
        current, _ = replay(path, args.frames, AP, AP)
        report(current)
        if args.compare:
            for old, new in zip(before[0], current):
                if any(old[k] != new[k] for k in KEY):
                    raise RuntimeError(f"changed frame or refresh count at step {old['i']}")
                wave = int(old["wave"]), int(new["wave"])
                if wave[0] != wave[1] and wave != (0xFF, 0xCF):
                    raise RuntimeError(f"unexpected drive change at step {old['i']}")
    print("PASS 71 transitions × 7 idle budgets × 4 bank and IRQ patterns")


if __name__ == "__main__":
    main()
