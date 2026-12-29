"""Compare free-form and lattice triangle shading with MuPDF and a planar color field."""
import argparse
import json
import re
import statistics
from pathlib import Path
import subprocess
import tempfile

import pymupdf
from benchmark_links import build
from operators import compare_meshes, mesh_page, mesh_stream, stream
from run import HERE, document


def compare(probe):
    def raster(data, edge):
        result = subprocess.check_output([probe, '0', str(edge)], input=data, timeout=10)
        pixels = result.split(b'\n', 2)[2]
        assert len(pixels) == edge*edge*3
        return pixels

    def read(data):
        pixels = raster(data, 120)
        def rgb(x, y):
            i = 3*((119-y)*120+x)
            return pixels[i:i+3].hex()
        return None, None, None, None, rgb

    seen = set()
    def check(key, actual, expected):
        assert actual == expected and key not in seen, (key, actual, expected)
        seen.add(key)

    compare_meshes(document, read, check)
    assert seen <= {f['id'] for f in json.loads((HERE/'inventory.json').read_text())['features']}
    print(len(seen), 'focused mesh checks passed')
    # A non-planar 4 by 4 lattice and the same 18 independent triangles.
    # Alternating diagonals would visibly change the blue channel.
    def vertex(x, y):
        return bytes((85*x, 85*y, 85*x, 85*y, 255*((x+y) % 2)))
    lattice = b''.join(vertex(x, y) for y in range(4) for x in range(4))
    triangles = b''.join(b'\0'+vertex(x+i, y+j) for y in range(3) for x in range(3)
                         for i, j in [(0, 0), (1, 0), (0, 1), (1, 1), (0, 1), (1, 0)])
    outputs = []
    for kind, fields, raw in [(4, '/BitsPerFlag 8', triangles), (5, '/VerticesPerRow 4', lattice)]:
        mesh = stream(f'/ShadingType {kind} {fields} /BitsPerCoordinate 8 /BitsPerComponent 8 '
                      '/ColorSpace /DeviceRGB /Decode [0 384 0 384 0 1 0 1 0 1]', raw.decode('latin1'))
        data = mesh_page(document, mesh, size=384)
        actual = raster(data, 384)
        with pymupdf.open(stream=bytes(data), filetype='pdf') as pdf:
            ref = pdf[0].get_pixmap().samples
        assert len(actual) == len(ref) and max(abs(a-b) for a,b in zip(actual, ref)) <= 3
        outputs.append(actual)
    assert outputs[0] == outputs[1]
    print('18 independent triangles matched the 4 by 4 lattice pixel for pixel.')
    edge = 512
    expected = bytes(round(255*c/edge) for y in range(edge) for x in range(edge)
                     for c in (x+.5, edge-y-.5, max(0, x-y)))
    for kind in (4, 5):
        for repeated in (False, True):
            data = mesh_chart(document, kind, repeated)
            actual = raster(data, edge)
            assert actual == expected, (kind, repeated, next(i for i, (a,b) in enumerate(zip(actual, expected)) if a != b))
            with pymupdf.open(stream=bytes(data), filetype='pdf') as pdf:
                ref = pdf[0].get_pixmap().samples
            assert len(ref) == len(actual)
            error = max(abs(a-b) for a,b in zip(actual, ref))
            print(kind, 'repeated' if repeated else 'single', 'exact analytical raster, MuPDF max channel error', error)
            assert error <= 3


def mesh_chart(document, kind, repeated):
    content = ' '.join(f'q {x} 0 32 512 re W n /S sh Q' for x in range(0, 512, 32)) if repeated else '/S sh'
    return mesh_page(document, mesh_stream(kind, size=512, compress=True), content, size=512)


def benchmark(tmp, revision):
    current = Path(tmp)/'current'
    build(current)
    baseline = Path(tmp)/'baseline'
    if revision:
        build(baseline, revision)
    # Same painted page with distinct streams forces a fresh raster for each clip.
    mesh = mesh_stream(5, size=512, compress=True)
    names = ' '.join(f'/S{i} {8+i} 0 R' for i in range(16))
    strips = ' '.join(f'q {i*32} 0 32 512 re W n /S{i} sh Q' for i in range(16))
    distinct = document(strips, media='0 0 512 512', resources=f'/Shading << {names} >>', extra=[mesh]*16)
    cases = [('free', current, 'mesh', mesh_chart(document, 4, False)),
             ('lattice', current, 'mesh', mesh_chart(document, 5, False)),
             ('shared', current, 'mesh', mesh_chart(document, 5, True)),
             ('distinct', current, 'mesh', distinct)]
    if revision:
        cases += [(name+'-old', baseline, 'mesh-blank', data) for name, _, _, data in cases]
    results = {name: [] for name, *_ in cases}
    for pair in range(6):
        for name, binary, mode, data in cases[::(-1 if pair%2 else 1)]:
            line = subprocess.check_output([binary, mode, 'once'], input=data, text=False).decode()
            results[name].append(float(re.search(r'median wall ([0-9.]+)', line)[1]))
    for name, values in results.items():
        print(name, 'median ms', round(statistics.median(values), 5), values)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--benchmark', action='store_true')
    parser.add_argument('--compare', help='pre-mesh reader revision expected to leave the page blank')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        if args.benchmark or args.compare:
            benchmark(tmp, args.compare)
        else:
            probe = Path(tmp)/'probe'
            build(probe, timer=HERE/'probe.c')
            compare(probe)
