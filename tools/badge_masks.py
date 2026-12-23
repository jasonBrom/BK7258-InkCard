"""Verify/rebuild the small label templates used in the offline optical check.

Use INK_FRAMES from the 4.0.6/4.0.7 layout, plus optional 4.0.4 frames.
The input must match the pinned, synthetic IAQ regions. Never use photographs.
"""
import argparse
import base64
import hashlib
import json
from pathlib import Path

dest = Path(__file__).resolve().parents[1] / "web/optics/masks.json"
grades = (0, 505, 1005, 1505, 2005, 2505, 3505)
expected = ("5a5c3046cd803741293a5e90f1f9d8ef04a7c8abe3084532bafce2721e006fcd", "ca3c7614c5caf03359ff027723183fbd8ddd481f95b77cd12cd3fbb65bb96104")


def extract(folder, version):
    x, y, width = [(257, 145, 196), (259, 144, 193)][version]
    sources = []
    checksum = hashlib.sha256()
    for grade in grades:
        frame = (folder / f"iaq_{grade:04}.raw").read_bytes()
        if len(frame) != 48000:
            raise ValueError("expected 480 × 800 monochrome")
        bits = bytearray((width * 60 + 7) // 8)
        for row in range(60):
            for col in range(width):
                i = (row + y) * 480 + col + x
                ink = ((frame[i >> 3] >> (7 - i % 8)) & 1) ^ version
                k = row * width + col
                bits[k >> 3] |= ink << (7 - k % 8)
        checksum.update(bits)
        sources.append(base64.b64encode(bits).decode("ascii"))
    if checksum.hexdigest() != expected[version]:
        raise ValueError("unexpected glyph geometry, check the firmware version")
    return {"w": width, "h": 60, "source": sources}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("current", type=Path)
    parser.add_argument("--legacy", type=Path)
    parser.add_argument("--write", action="store_true")
    options = parser.parse_args()
    if options.write and not options.legacy:
        parser.error("--write requires both versions")
    existing = json.loads(dest.read_text("utf8")) if not options.write else None
    current = extract(options.current, 1)
    legacy = extract(options.legacy, 0) if options.legacy else existing[0]
    masks = [legacy, current]
    if options.write:
        dest.write_text(json.dumps(masks, indent=2) + "\n", encoding="utf8")
    elif masks != existing:
        raise ValueError("bundled masks do not match the host test")
    print("PASS 7 grades", "× 2 layouts" if options.legacy else "on the 4.0.6/4.0.7 layout")


if __name__ == "__main__":
    main()
