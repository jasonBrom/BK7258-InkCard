"""Render the optional example with the board's decoder, paginator and UI.

SDK_DIR=/path/to/bk7258 INK_FRAMES=/tmp/screens python3 -B tests/story_frames.py
The demo uses synthetic shelf neighbours. No photos or user texts are read.
"""
import argparse
import os
import sys
from pathlib import Path
import subprocess
import tempfile

from check_books import ap, compile_reader, here


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--gray",action="store_true",help="Render the mountain-cover edition")
    args=parser.parse_args()
    output=Path(os.environ["INK_FRAMES"]).resolve()
    output.mkdir(parents=True, exist_ok=True)
    source=here.parents[1]/"examples"/"reader"/"lighthouse.epub"
    with tempfile.TemporaryDirectory() as path:
        folder=Path(path)
        if args.gray:
            sys.path.insert(0, str(source.parent))
            from folio import write
            source=folder/"north.epub"
            write(source,gray=True)
        compile_reader(folder,Path(os.environ["SDK_DIR"]).resolve(),False)
        result=subprocess.check_output([folder/"reader",source,"normal"],cwd=folder)
        status,size,w,h=map(int,result.split())
        assert (status,w,h)==(0,264,400)
        assert (folder/"title").read_text("utf-8")=="雾线以北"
        assert (folder/"author").read_text("utf-8")=="山岚手记"
        units="terminal badge_core ui controller book elevation tag".split()
        subprocess.run([
            os.environ.get("CC","gcc"),"-std=c11","-O2","-Wall","-Wextra","-Werror",
            "-I"+str(here/"mock"),"-I"+str(ap),"-DBOOK_HOST_TEST","-DINK_LAYOUT_TEST",
            "-DINK_STORY_FRAMES",f"-DINK_STORY_SIZE={size}",f"-DINK_STORY_FILE={source.stat().st_size}",
            here/"test_ui.c",here/"mock"/"books.c",*(ap/(u+".c") for u in units),
            "-lm","-o","render",
        ],cwd=folder,check=True)
        subprocess.run([folder/"render"],cwd=folder,env={**os.environ,"INK_FRAMES":str(output)},check=True)
        print(f"Rendered {size} bytes of text and {w}×{h} jacket into {output}")


if __name__=="__main__":
    main()
