"""Compare the Java, TypeScript and firmware print paths without a card."""
from hashlib import sha256
from pathlib import Path
from subprocess import run
from tempfile import TemporaryDirectory
import os
import sys
import zlib

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
FW = ROOT / 'firmware'
AP = FW / 'project/ap'
SAMPLE = '83f8808b98db62f29f408bcab52b5c4d5b6e54f6d33b371087666a6208f60868'
MONO = '99a9534acd613430b8326a747ed524ba9f6d633f9c559937569c4b29a48f725b'


def check_blocks(folder, kind, names, size, count):
    blobs = [(folder / (name + '.' + kind)).read_bytes() for name in names]
    for name, blob in zip(names, blobs):
        if len(blob) != size * count:
            raise ValueError(f'{name}.{kind} has {len(blob)} bytes, expected {size * count}')
        if blob != blobs[0]:
            offset = next(i for i, (a, b) in enumerate(zip(blobs[0], blob)) if a != b)
            step, pos = divmod(offset, size)
            level, effect = divmod(step, 1 if kind == 'luma' else 4)
            raise ValueError(f'{names[0]} != {name} at {50+level*5}%, '
                             f'{kind} index {effect+1}, byte {pos}')
    print(f'PASS {kind}: {len(blobs[0]):,} bytes each, {", ".join(names)}')
    return blobs[0]


def make_chart(folder):
    # Every combination of gray and alpha, plus a small color ramp.
    pixels = [(v, v, v, a) for a in range(256) for v in range(256)]
    pixels.extend((r, g, b, (r + 3*g + 5*b) % 256)
                  for r in range(0, 256, 17) for g in range(0, 256, 17) for b in range(0, 256, 17))
    (folder / 'input.rgba').write_bytes(bytes(x for px in pixels for x in px))
    ramp = []
    for r, g, b, a in pixels:
        y = (54*r + 183*g + 19*b + 128) // 256
        ramp.append((y*a + 255*(255-a) + 127) // 255)
    with (folder / 'ref.luma').open('wb') as f:
        for percent in range(50, 201, 5):
            lut = bytes(max(0, min(255, 128 + ((v-128)*percent + 50)//100)) for v in range(256))
            f.write(bytes(ramp).translate(lut))
    return len(pixels)


def main(folder):
    def call(*args):
        run(args, cwd=folder, check=True)

    tsx = ROOT / 'web/node_modules/tsx/dist/cli.mjs'
    if not tsx.is_file():
        raise SystemExit('Run npm ci in web/ first.')
    count = make_chart(folder)
    call(sys.executable, '-B', FW/'tools/make_album.py', ROOT/'examples/frame/ridgeline.png',
         '--packed', '--output', '.')
    call('node', tsx, HERE/'Web.mts', '.')
    call('javac', '-encoding', 'UTF-8', '-sourcepath', ROOT/'android/link/src',
         '-d', '.', HERE/'Phone.java')
    call('java', '-ea', '-cp', '.', 'dev.inkcard.link.Phone', '.')
    exe = folder / ('card.exe' if os.name == 'nt' else 'card')
    call(os.environ.get('CC', 'gcc'), '-std=c11', '-O2', '-DBOOK_HOST_TEST',
         '-I', FW/'tests/mock', '-I', AP, HERE/'card.c', AP/'terminal.c', AP/'badge_core.c',
         '-lm', '-o', exe)
    call(exe, 'web.bkg', 'card.mono')
    check_blocks(folder, 'luma', ['ref', 'web', 'phone'], count, 31)
    check_blocks(folder, 'bkg', ['web', 'phone'], 192016, 124)
    image = check_blocks(folder, 'mono', ['web', 'phone', 'card'], 48000, 124)
    samples = [image[k:k+48000] for k in range(0, len(image), 48000)]
    print('100% CRC32:', ' '.join(f'{zlib.crc32(x):08X}' for x in samples[40:44]))
    digest = sha256(image).hexdigest()
    print('SHA256', digest, 'distinct frames', len(set(samples)))
    if sha256((folder/'IMG001.BIN').read_bytes()).hexdigest() != SAMPLE:
        print('Source pixels differ after Pillow conversion. Skipped pinned SHA256.')
    elif digest != MONO:
        raise ValueError('Reference changed with the same source pixels')


if __name__ == '__main__':
    with TemporaryDirectory(prefix='ink-photo-') as tmp:
        main(Path(tmp).resolve())
