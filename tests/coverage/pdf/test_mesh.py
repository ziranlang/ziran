"""Check triangle and patch meshes against analytical color fields and MuPDF."""
import argparse
import json
import math
import re
import statistics
from pathlib import Path
import subprocess
import tempfile

import pymupdf
from benchmark_links import build
from operators import compare_meshes, compare_patches, mesh_page, mesh_stream, patch_stream, stream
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
    compare_patches(document, read, check)
    assert seen <= {f['id'] for f in json.loads((HERE/'inventory.json').read_text())['features']}
    print(len(seen), 'focused mesh checks passed')
    compare_patch_pixels(raster)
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


def patch_chart(kind, shape, edge=512, reuse=2, repeated=False):
    content = ' '.join(f'q {i*edge//16} 0 {edge//16} {edge} re W n /S sh Q' for i in range(16)) if repeated else '/S sh'
    return mesh_page(document, patch_stream(kind, shape=shape, size=edge, reuse=reuse, compress=True), content, size=edge)


def compare_patch_pixels(raster):
    edge = 256
    for kind in (6, 7):
        cases = [('square', 0), ('bilinear', 0), ('curve', 0), ('shared', 1), ('shared', 2), ('shared', 3)]
        if kind == 7:
            cases.append(('interior', 0))
        cases.extend(('join', flag) for flag in (1, 2, 3))
        for shape, reuse in cases:
            data = patch_chart(kind, shape, edge, reuse)
            actual = raster(data, edge)
            expected = bytearray()
            for row in range(edge):
                v = 1-(row+.5)/edge
                for col in range(edge):
                    x = (col+.5)/edge
                    u = x
                    if shape == 'curve':
                        # Invert x = u + a*u*(1-u). Only the tensor interior
                        # moves in Type 7, so the shift vanishes on its boundary.
                        a = .6 if kind == 6 else 1.8*v*(1-v)
                        u = 2*x/(1+a+math.sqrt((1+a)**2-4*a*x))
                    if shape == 'interior':
                        # Move only p11 to detect an incorrect tensor pole order.
                        for _ in range(12):
                            u = x-1.8*u*(1-u)**2*v*(1-v)**2
                    if shape == 'join':
                        # Only the right patch has a red ramp. Its left edge
                        # bows right, while its far edge stays at x = 1.
                        bend = 90*v*(1-v)
                        if 255*x <= 120+bend:
                            u = 0
                        elif kind == 6:
                            u = (255*x-120-bend)/(135-bend)
                        else:
                            for _ in range(18):
                                u = (255*x-120-bend*(1-u)**3)/135
                    if shape == 'shared':
                        u = 0
                    expected.extend(round(255*c) for c in (u, v, u*v if shape == 'bilinear' else 0))
            with pymupdf.open(stream=bytes(data), filetype='pdf') as pdf:
                ref = pdf[0].get_pixmap().samples
            assert len(actual) == len(ref) == len(expected)
            analytical = max(abs(a-b) for a,b in zip(actual, expected))
            difference = max(abs(a-b) for a,b in zip(actual, ref))
            print(kind, shape, reuse, 'max channel error vs formula', analytical, 'vs MuPDF', difference)
            assert analytical <= (0 if shape in ('square', 'shared') else 1)
            assert difference <= (0 if shape == 'shared' else 3)
        # With a collapsed left edge, y = u*v and x = u. Include pixel
        # centers on the diagonal and ensure no cracks reach the apex.
        # At 252 pixels the encoded y range ends at exactly 255, so no
        # decimal rounding moves the diagonal off the pixel centers.
        side = 252
        wedge = raster(patch_chart(kind, 'collapsed', side), side)
        for row in range(side):
            for col in range(side):
                i = 3*(row*side+col)
                expected = bytes((round(255*(col+.5)/side), 0, 0)) if col+row >= side-1 else b'\xff'*3
                assert wedge[i:i+3] == expected, (kind, row, col, wedge[i:i+3], expected)
        # A folded surface has two inverse roots. The higher v is on top.
        folded = raster(patch_chart(kind, 'fold', edge), edge)
        for row in range(edge):
            y = 1-(row+.5)/edge
            v = (1+math.sqrt(1-4*y/3))/2 if y < .75 else None
            for col in range(edge):
                i = 3*(edge*row+col)
                if v is None:
                    assert folded[i:i+3] == b'\xff'*3
                else:
                    assert abs(folded[i+1]-round(255*v)) <= 1 and folded[i+2] == 0
        assert raster(patch_chart(kind, 'curve', edge, repeated=True), edge) == raster(patch_chart(kind, 'curve', edge), edge)


def mesh_chart(document, kind, repeated):
    content = ' '.join(f'q {x} 0 32 512 re W n /S sh Q' for x in range(0, 512, 32)) if repeated else '/S sh'
    return mesh_page(document, mesh_stream(kind, size=512, compress=True), content, size=512)


def benchmark(tmp, revision, patches):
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
    if patches:
        cases = [('coons', current, 'coons', patch_chart(6, 'curve')),
                 ('tensor', current, 'tensor', patch_chart(7, 'curve')),
                 ('tensor-strips', current, 'tensor', patch_chart(7, 'curve', repeated=True)),
                 ('seam', current, 'patch-seam', patch_chart(6, 'shared')),
                 ('lattice', current, 'mesh', mesh_chart(document, 5, False))]
    if revision:
        cases += [(name+'-old', baseline, 'mesh' if patches and mode == 'mesh' else 'mesh-blank', data)
                  for name, _, mode, data in cases]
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
    parser.add_argument('--patches', action='store_true', help='time curved patches and the lattice control')
    parser.add_argument('--compare', help='reader revision before the selected mesh types were implemented')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        if args.benchmark or args.compare or args.patches:
            benchmark(tmp, args.compare, args.patches)
        else:
            probe = Path(tmp)/'probe'
            build(probe, timer=HERE/'probe.c')
            compare(probe)
