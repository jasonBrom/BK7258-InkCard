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
SAMPLE = 'e8a5c2e07af2c3055b6759d153ec82c86043ec0dfba15c8069b6ed07f2e1ef0d'
DEEP = 'b84aae47491c744d27eb05075c85abec1e760c1ffc7a8aabf3340415e1c735eb'
GRAY = '7115e4d1c748c043634c4bd225a01a8378e8840b5ae075776f4df9c4c315c099'
MONO = '8ade10945166a73c6c3b2a622efeb1beae5d0bf1f057d89bd0dacc4edce341d6'


def check_blocks(folder, kind, names, size, count):
    blobs = [(folder / (name + '.' + kind)).read_bytes() for name in names]
    for name, blob in zip(names, blobs):
        if len(blob) != size * count:
            raise ValueError(f'{name}.{kind} has {len(blob)} bytes, expected {size * count}')
        if blob != blobs[0]:
            offset = next(i for i, (a, b) in enumerate(zip(blobs[0], blob)) if a != b)
            step, pos = divmod(offset, size)
            level, effect = divmod(step, {'luma': 1, 'gray': 2, 'deep': 1, 'super': 1}.get(kind, 4))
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
    if len(ramp) != 256*272:
        raise ValueError("Unexpected synthetic reference size")
    quarter = bytes((ramp[i]+ramp[i+1]+ramp[i+256]+ramp[i+257]+2)//4
                    for y in range(0,272,2) for i in range(256*y,256*y+256,2))
    with (folder / 'ref.luma').open('wb') as f, (folder / 'ref.super').open('wb') as ssaa:
        for percent in range(50, 201, 5):
            lut = bytes(max(0, min(255, 128 + ((v-128)*percent + 50)//100)) for v in range(256))
            f.write(bytes(ramp).translate(lut))
            ssaa.write(quarter.translate(lut))
    return len(pixels)


def sample_luma():
    # Independent input for all three packers, before reducing to four bits.
    from PIL import Image, ImageOps
    with Image.open(ROOT / 'examples/frame/ridgeline.png') as photo:
        rgba = ImageOps.exif_transpose(photo).convert("RGBA")
        paper = Image.new("RGB", rgba.size, "white")
        paper.paste(rgba, (0, 0), rgba.getchannel("A"))
        src = paper.convert("L", (54/256, 183/256, 19/256, 0))
        return ImageOps.fit(src, (480, 800), method=Image.Resampling.LANCZOS).tobytes()


def coverage(luma, bits, side):
    """RMS error across all square windows, including off-grid ones."""
    width = 480
    low = 48000 if len(bits) >= 96000 else 0
    deep = len(bits) == 192000
    above = [0] * width
    errors = [0] * (side * width)
    total = 0
    for i, v in enumerate(luma):
        y, x = divmod(i, width)
        j = i % len(errors)
        mask = 128 >> (i % 8)
        code = (2 if bits[i//8] & mask else 0) + (1 if bits[low+i//8] & mask else 0)
        if deep:
            code = 4*code + (2 if bits[96000+i//8] & mask else 0) + (1 if bits[144000+i//8] & mask else 0)
        err = (17 if deep else 85) * code - v
        above[x] += err - errors[j]
        errors[j] = err
        row = above[x] if x == 0 else row + above[x]
        if x >= side:
            row -= above[x-side]
        if x+1 >= side and y+1 >= side:
            total += row * row
    return (total / ((width-side+1)*(800-side+1))) ** .5 / side ** 2


def main(folder):
    def call(*args):
        run(args, cwd=folder, check=True)

    exe = folder / ('card.exe' if os.name == 'nt' else 'card')
    call(os.environ.get('CC', 'gcc'), '-std=c11', '-O2', '-DBOOK_HOST_TEST',
         '-I', FW/'tests/mock', '-I', AP, HERE/'card.c', AP/'terminal.c', AP/'badge_core.c',
         '-lm', '-o', exe)

    # Verify the exact card we offer to users, including its stored CRC,
    # and both versions of the circles used in the local comparison.
    sys.path.insert(0, str(ROOT/'tools'))
    from gray_card import chart, encode
    for name, sampling in [('levels', True), ('center', False)]:
        (folder/(name+'.bin')).write_bytes(encode(chart(supersample=sampling)))
        call(exe, name+'.bin', name+'.mono', name+'.gray', name+'.deep')
    run(['node', '--test', ROOT/'tools/print_view.test.mjs'], cwd=folder, check=True,
        env={**os.environ, 'INK_PROOF_DIR': str(folder)})
    if sys.argv[1:] == ['--sheets']:
        return

    tsx = ROOT / 'web/node_modules/tsx/dist/cli.mjs'
    if not tsx.is_file():
        raise SystemExit('Run npm ci in web/ first.')
    count = make_chart(folder)
    source = sample_luma()
    (folder/'source.luma').write_bytes(source)
    call(sys.executable, '-B', FW/'tools/make_album.py', ROOT/'examples/frame/ridgeline.png',
         '--packed', '--output', '.')
    call(sys.executable, '-B', FW/'tools/make_album.py', ROOT/'examples/frame/ridgeline.png',
         '--output', '.')
    fixed = (folder/'IMG002.BIN').read_bytes()
    if fixed[:4] != b'BKG1' or zlib.crc32(fixed[12:]) != int.from_bytes(fixed[8:12], 'little'):
        raise ValueError('Incorrect fixed image')
    (folder/'cli.fixed').write_bytes(fixed[12:])
    call('node', tsx, HERE/'Web.mts', '.')
    call('javac', '-encoding', 'UTF-8', '-sourcepath', ROOT/'android/link/src',
         '-d', '.', HERE/'Phone.java')
    call('java', '-ea', '-cp', '.', 'dev.inkcard.link.Phone', '.')
    call(exe, 'web.bkg', 'card.mono', 'source.luma', 'card.fixed', 'nearest.mono', 'card.gray', 'card.deep')
    check_blocks(folder, 'fixed', ['cli', 'web', 'phone', 'card'], 48000, 1)
    check_blocks(folder, 'luma', ['ref', 'web', 'phone'], count, 31)
    check_blocks(folder, 'bkg', ['web', 'phone'], 192016, 124)
    image = check_blocks(folder, 'mono', ['web', 'phone', 'card'], 48000, 124)
    planes = check_blocks(folder, 'gray', ['web', 'phone', 'card'], 96000, 62)
    check_blocks(folder, 'super', ['ref', 'web', 'phone'], 128*136, 31)
    deep = check_blocks(folder, 'deep', ['web', 'phone', 'card'], 192000, 31)
    print('16G SHA256', sha256(deep).hexdigest())
    print('4G SHA256', sha256(planes).hexdigest())
    samples = [image[k:k+48000] for k in range(0, len(image), 48000)]
    print('100% CRC32:', ' '.join(f'{zlib.crc32(x):08X}' for x in samples[40:44]))
    def measure(label, bits):
        errors = [coverage(source, bits, n) for n in (8, 20)]
        print(label, "8x8 and 20x20 RMS:", *(f"{e:.4f}" for e in errors))
        return errors

    control = measure("Nearest-level BKG4", (folder/'nearest.mono').read_bytes())
    errors = measure("Current BKG4", samples[40])
    direct = measure("Direct BKG1", fixed[12:])
    for level, name in enumerate(('Pure 4G', 'Smooth 4G')):
        offset = (20+level) * 96000   # contrast index 10, two modes
        measure(name, planes[offset:offset+96000])
    measure('16-level target', deep[10*192000:11*192000])
    if errors[0] >= 4.1 or errors[1] >= 1.6 or any(a >= b for a, b in zip(errors, control)):
        raise ValueError("Diffuse coverage outside reference bounds")
    if direct[0] >= 4 or direct[1] >= 1.4:
        raise ValueError("Direct conversion lost tonal detail")
    digest = sha256(image).hexdigest()
    print('SHA256', digest, 'distinct frames', len(set(samples)))
    if sha256((folder/'IMG001.BIN').read_bytes()).hexdigest() != SAMPLE:
        print('Source pixels differ after Pillow conversion. Skipped pinned SHA256.')
    elif sha256(deep).hexdigest() != DEEP:
        raise ValueError('16-level reference changed with the same source pixels')
    elif sha256(planes).hexdigest() != GRAY:
        raise ValueError('Gray reference changed with the same source pixels')
    elif digest != MONO:
        raise ValueError('Reference changed with the same source pixels')


if __name__ == '__main__':
    with TemporaryDirectory(prefix='ink-photo-') as tmp:
        main(Path(tmp).resolve())
