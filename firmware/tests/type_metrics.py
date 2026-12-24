"""Compare two InkCard firmware trees using their own generated MiSans data.

Run with Python 3.10+, NumPy and a C11 compiler. Neither checkout is modified.
Output is a proxy for stem uniformity in the 1-bit framebuffer. This measures
straight portions of strokes only, not physical contrast or legibility.
"""

from __future__ import annotations

import argparse
import os
from pathlib import Path
import struct
import subprocess
import tempfile

import numpy as np


def render(firmware: Path, output: Path, name: str) -> dict:
    source = Path(__file__).resolve().with_name("type_specimen.c")
    with tempfile.TemporaryDirectory() as temp:
        exe = Path(temp) / ("render.exe" if os.name == "nt" else "render")
        cells = Path(temp) / "cells"
        subprocess.run([
            os.environ.get("CC", "cc"), "-std=c11", "-O2", "-Itests", "-Itests/mock",
            "-Iproject/ap", "-DBOOK_HOST_TEST", str(source), "tests/mock/books.c",
            *(f"project/ap/{unit}.c" for unit in
              ("terminal", "badge_core", "controller", "book", "elevation", "tag")),
            "-lm", "-o", str(exe),
        ], cwd=firmware, check=True)
        with tempfile.TemporaryDirectory() as work:
            subprocess.run([str(exe), str(cells), str(output / (name + ".raw"))],
                           cwd=work, check=True)
        data = cells.read_bytes()
    i, result = 0, {}
    while i < len(data):
        body, size, code = struct.unpack_from("<BBH", data, i)
        i += 4
        group = result.setdefault((body, size), {})
        if code in group or size not in range(20, 37, 2):
            raise ValueError("Invalid font cell header")
        group[code] = data[i:i + 5 * size]
        i += 5 * size
    if i != len(data) or len(result) != 14:
        raise ValueError("Incomplete strike set")
    return result


def bitmap(group: dict[int, bytes], codes: list[int], size: int) -> np.ndarray:
    # The AP uses cleared bits for ink. Discard the five-byte row padding.
    raw = np.frombuffer(b"".join(group[c] for c in codes), dtype=np.uint8)
    images = 1 - np.unpackbits(raw.reshape((-1, size, 5)), axis=2)[:, :, :size]
    if not images.any(axis=(1, 2)).all():
        raise ValueError("Blank character encountered")
    return images


def deviation(images: np.ndarray) -> float:
    # A run must have both its edges aligned across consecutive rows.
    # A short dot, an intersection or a long bar across the cell is skipped.
    size = images.shape[1]
    edge = np.diff(images.astype(np.int8), axis=-1, prepend=np.int8(0), append=np.int8(0))
    glyph, y, left = np.where(edge == 1)
    right = np.where(edge == -1)[2]
    width = right - left
    group = (glyph * (size + 1) + left) * (size + 1) + right
    order = np.argsort(group, kind="stable")
    group, y, width = group[order], y[order], width[order]
    breaks = (np.diff(group) != 0) | (np.diff(y) != 1)
    boundaries = np.r_[0, np.flatnonzero(breaks) + 1, len(order)]
    lengths = np.diff(boundaries)
    widths = width[boundaries[:-1]]
    stems = widths[(lengths > size * .14) & (widths <= max(3, round(.14 * size)))]
    if not len(stems):
        raise ValueError("No straight strokes")
    return float(stems.std())


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path, help="Earlier firmware/ directory")
    parser.add_argument("output", type=Path, help="Directory for two uncompressed 480x800 pages")
    parser.add_argument("--current", type=Path, default=Path(__file__).resolve().parents[1])
    args = parser.parse_args()
    output = args.output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    old = render(args.baseline.resolve(), output, "before")
    new = render(args.current.resolve(), output, "after")
    print("face px chars v_before v_after h_before h_after fill_before fill_after")
    for body, size in sorted(new):
        previous, current = old[body, size], new[body, size]
        codes = sorted(previous.keys() & current.keys())
        a, b = (bitmap(g, codes, size) for g in (previous, current))
        stats = [deviation(x) for x in (a, b, a.transpose(0, 2, 1), b.transpose(0, 2, 1))]
        print("body" if body else "label", size, len(codes),
              *(f"{s:.3f}" for s in [*stats, a.mean(), b.mean()]))


if __name__ == "__main__":
    main()
