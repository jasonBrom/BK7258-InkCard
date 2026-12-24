"""Package direct, unmodified AP framebuffer PNGs as one offline viewer."""

import argparse
import base64
import json
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
FILES = TOOLS.parent / "docs" / "assets" / "print"
FRAMES = (
    ("425/lighthouse", "425/lighthouse_pure4"),
    ("425/lighthouse_pure4", "425/lighthouse_soft4"),
    ("423/lighthouse_info", "425/info_soft4"),
    ("423/print", "425/print_soft4"),
    ("425/print_pure4", "425/print_soft4"),
    ("../screens/08album", "425/relay_aa"),
    *((f"422/{p}", f"423/{p}") for p in (
        "trend_three", "trend_one", "trend_pair", "trend_sparse", "trend_day",
        "height_short", "lighthouse", "lighthouse_info", "print",
    )),
    ("423/lighthouse_info", "423/lighthouse_ink"),
    ("before", "after"),
    ("416/lighthouse_first", "418/lighthouse_first"),
)


def image(name: str) -> str:
    data = (FILES / (name + ".png")).read_bytes()
    if not (data[:8] == bytes.fromhex("89504e470d0a1a0a")
            and data[12:24] == bytes.fromhex("49484452000001e000000320")
            and data[24:26] in (b"\x01\0", b"\x02\0")):
        raise ValueError(f"Expected a 480x800 1- or 2-bit frame at {name}")
    return "data:image/png;base64," + base64.b64encode(data).decode("ascii")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    output = parser.parse_args().output
    template = (TOOLS / "print_view.html").read_text(encoding="utf8")
    marker = "/*DATA*/[]"
    if template.count(marker) != 1:
        raise ValueError("Data insertion point missing")
    content = template.replace(marker, json.dumps([[image(p) for p in pair] for pair in FRAMES]))
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(content, encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
