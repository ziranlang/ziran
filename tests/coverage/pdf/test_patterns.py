"""Compare pattern paints with MuPDF and time Matplotlib's Cairo artwork."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import statistics
import subprocess
import tempfile

import pymupdf
from benchmark_links import build
from operators import compare_patterns, tile_page
from run import HERE, document


def raster(probe, data, edge):
    output = subprocess.check_output([probe, '0', str(edge)], input=data, timeout=10)
    return output.split(b'\n', 2)[2]


def reference(data, scale=1):
    with pymupdf.open(stream=bytes(data), filetype='pdf') as pdf:
        return pdf[0].get_pixmap(matrix=pymupdf.Matrix(scale, scale)).samples


def compare(probe):
    def read(data):
        rgb = raster(probe, data, 120)
        assert len(rgb) == 120*80*3
        def pixel(x, y):
            i = 3*((79-y)*120+x)
            return rgb[i:i+3].hex()
        return None, None, None, None, pixel

    seen = set()
    def check(key, actual, expected):
        assert actual == expected and key not in seen, (key, actual, expected)
        seen.add(key)

    compare_patterns(document, read, check)
    assert seen <= {f['id'] for f in json.loads((HERE/'inventory.json').read_text())['features']}
    print(len(seen), 'focused pattern checks passed')
    # Re-entering the same tile must terminate without losing the outer path.
    recursive = tile_page(document, (b'/Resources <<', b'/Resources << /Pattern << /P 8 0 R >>'),
                          body='/Pattern cs /P scn 0 0 6 6 re f 0 1 0 rg 0 0 2 2 re f')
    pixel = read(recursive)[4]
    assert (pixel(5, 4), pixel(8, 6)) == ('00ff00', 'ffffff')
    for change in [None, (b'XStep 20', b'XStep .000001')]:
        page = tile_page(document, change, content='/Pattern cs /P scn q 0 g 30 30 10 10 re f Q '
                         '0 0 20 10 re f 0 1 0 rg 60 60 10 10 re f')
        pixel = read(page)[4]
        assert (pixel(35, 35), pixel(65, 65)) == ('000000', '00ff00')
        assert pixel(5, 4) == ('ff0000' if change is None else 'ffffff')
    for paint, color, ink in [(1, '/Pattern cs /P scn', b'\xff\0\0'), (2, '/U cs 0 0 1 /P scn', b'\0\0\xff')]:
        data = tile_page(document, content=f'1 0 0 1 7 0 cm {color} 0 0 100 80 re f', paint=paint)
        expected = b''.join(ink if 7 <= x < 107 and (x-4)%20 < 8 and (y-3)%16 < 6 else b'\xff'*3
                            for y in reversed(range(80)) for x in range(120))
        assert raster(probe, data, 120) == expected
        assert reference(data) == expected


def benchmark(root, probe, args):
    data = args.artwork.read_bytes()
    assert hashlib.sha256(data).hexdigest() == '86ca7090d63dd7928f0fb00c5a7550b3b2c53ceb65723d155222eeefa74c69b4'
    ref = reference(data, 4)
    times = {'before': [], 'after': []}
    for label, revision in [('before', args.compare), ('after', None)]:
        if revision:
            build(root/'old', revision, timer=HERE/'probe.c')
        pixels = raster(root/'old' if revision else probe, data, 512)
        assert len(pixels) == len(ref) == 512*512*3
        error = sum(abs(a-b) for a,b in zip(pixels, ref))/len(ref)
        print(label, 'mean absolute channel error', error, flush=True)
        if not revision:
            assert error < 2
        (root/(label+'.rgb')).write_bytes(pixels)
        build(root/label, revision)
    for trial in range(6):
        for label in list(times)[::1 if trial%2 else -1]:
            output = subprocess.check_output([root/label, 'hand', root/(label+'.rgb'), 'once'], input=data, timeout=15)
            times[label].append(float(re.search(rb'wall ([\d.]+)', output)[1]))
    for label, samples in times.items():
        print(label, statistics.median(samples), 'ms', samples)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--compare')
    parser.add_argument('--artwork', type=Path, default=Path('/usr/share/matplotlib/mpl-data/images/hand.pdf'))
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as folder:
        root = Path(folder)
        probe = root/'probe'
        build(probe, timer=HERE/'probe.c')
        compare(probe)
        if args.compare:
            benchmark(root, probe, args)
