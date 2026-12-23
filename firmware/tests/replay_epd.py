"""Replay one synthetic desk day per supply. No SDK, device or saved readings.

Use --check-407 to require a byte-identical trace to 4.0.7 (c595d89).
This opt-in comparison also checks the exact UI and font bitmaps.
"""
import argparse
import csv
from hashlib import sha256
import os
from pathlib import Path
import subprocess
import tempfile


BASELINE = (
    "3344746027e05ce8b4b4582456eb2dd113d29c014c7483f1af110ef5de2b6880",
    "4f4114bf8fea20faf9e31a97a012d0a98074b5747ff18af6e8539b7ab7a666fe",
)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check-407", action="store_true")
    args = parser.parse_args()
    tests = Path(__file__).resolve().parent
    ap = tests.parent / "project" / "ap"
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / ("replay.exe" if os.name == "nt" else "replay")
        modules = ("terminal", "badge_core", "ui", "controller", "book", "elevation", "tag", "display")
        subprocess.run([os.environ.get("CC", "gcc"), "-O2", "-std=c11", "-Wall", "-Wextra", "-Werror",
                        "-DBADGE_EPD_ENABLE=1", "-DBOOK_HOST_TEST", "-I"+str(tests/"mock"), "-I"+str(ap),
                        tests/"replay_epd.c", *(ap/(m+".c") for m in modules),
                        tests/"mock/books.c", "-lm", "-o", exe], check=True)
        for usb, expected in enumerate(BASELINE):
            trace = subprocess.check_output([exe, str(usb)]).replace(b"\r\n", b"\n")
            digest = sha256(trace).hexdigest()
            rows = list(csv.DictReader(trace.decode("ascii").splitlines()))
            if len(rows) != 14401 or any(int(r["i"]) != i for i, r in enumerate(rows)):
                raise RuntimeError("incomplete day")
            totals = {k: sum(int(r[k]) for r in rows)
                      for k in ("full", "base", "duplicate", "bytes", "activations")}
            print(totals, "SHA256", digest, flush=True)
            if args.check_407 and digest != expected:
                raise RuntimeError(f"changed trace for supply {usb} relative to 4.0.7")


if __name__ == "__main__":
    main()
