"""Package direct, unmodified AP framebuffer PNGs as one offline viewer."""

import argparse
import base64
import io
import json
import sys
from pathlib import Path

from gray_card import make_card

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS.parent / "examples" / "reader"))
from folio import write as write_book

FILES = TOOLS.parent / "docs" / "assets" / "print"
FRAMES = (
    ("427/lighthouse_soft4", "427/lighthouse16"),
    ("427/info_soft4", "427/info16"),
    ("425/print_soft4", "426/print16"),
    ("426/levels4", "426/levels16"),
    ("426/levels_soft4", "426/levels16"),
    ("426/center16", "426/levels16"),
    ("427/lighthouse", "427/lighthouse_pure4"),
    ("427/lighthouse_pure4", "427/lighthouse_soft4"),
    ("427/lighthouse_info", "427/info_soft4"),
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
    ("../screens/purge_options", "../screens/purge_confirm"),
    ("429/desk_pos0", "429/desk_fixed"),
    ("427/shelf16_prompt", "428/shelf16_prompt"),
    ("427/info16_prompt", "428/info16_prompt"),
    ("429/shelf16_base", "429/lighthouse16base"),
    ("429/lighthouse16base_msb", "429/lighthouse16base"),
)


def image(name: str) -> str:
    data = (FILES / (name + ".png")).read_bytes()
    if not (data[:8] == bytes.fromhex("89504e470d0a1a0a")
            and data[12:24] == bytes.fromhex("49484452000001e000000320")
            and data[24:26] in (b"\x01\0", b"\x02\0", b"\x04\0")):
        raise ValueError(f"Expected a 480x800 1-, 2- or 4-bit frame at {name}")
    return "data:image/png;base64," + base64.b64encode(data).decode("ascii")


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path)
    output = parser.parse_args().output
    template = (TOOLS / "print_view.html").read_text(encoding="utf8")
    # Multiple comparisons share the same byte-exact framebuffer.
    names = list(dict.fromkeys(p for pair in FRAMES for p in pair))
    sample = io.BytesIO()
    write_book(sample, gray=True)
    packed = {
        'book': base64.b64encode(sample.getvalue()).decode('ascii'),
        'frames': [image(p) for p in names],
        'pairs': [[names.index(p) for p in pair] for pair in FRAMES],
        'target': base64.b64encode(make_card()).decode('ascii'),
        'positions': [image(f'429/desk_pos{i}') for i in range(1, 5)],
        'underlayChooser': image('430/gray16_base'),
        'choosers': [image('429/'+name) for name in
                     ('shelf16_prompt', 'info16_prompt', 'gray16_prompt')],
    }
    content = template
    for marker, body in (
        ('/*DATA*/{}', json.dumps(packed, separators=(',', ':'))),
        ('/*METER*/', (TOOLS / 'print_view.meter.mjs').read_text(encoding='utf8')),
    ):
        if content.count(marker) != 1:
            raise ValueError(f'Missing unique marker {marker}')
        content = content.replace(marker, body)
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(content, encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
