"""Compare axial and radial component arrays against Poppler and a color formula."""
import math
from pathlib import Path
import subprocess
import tempfile

from operators import stream
from run import HERE, MODULE, document


def compare(probe, kind):
    coords = '0 0 256 0' if kind == 2 else '128 128 0 128 128 128'
    spec = (f'/Shading << /S << /ShadingType {kind} /ColorSpace /DeviceRGB /Coords [{coords}] '
            '/Function 8 0 R /Extend [true true] >> >>')
    functions = [b'[9 0 R 10 0 R 11 0 R]', b'<< /FunctionType 2 /Domain [0 1] /N 2 >>',
                 stream('/FunctionType 0 /Domain [0 1] /Range [0 1] /Size [4] /BitsPerSample 8',
                        '\0\xff\xff\0'),
                 b'<< /FunctionType 2 /Domain [0 1] /C0 [1] /C1 [0] /N 1 >>']
    pdf = document('/S sh', media='0 0 256 256', resources=spec, extra=functions)
    ppm = subprocess.check_output(['pdftoppm', '-singlefile', '-r', '72', '-'], input=pdf, timeout=10)
    header, body = subprocess.check_output([probe, '0', '256'], input=pdf, timeout=10).split(b'\n', 1)
    assert header.split() == [b'2', b'256', b'256', b'256', b'256', b'0']
    pixels = body.split(b'\n', 1)[1]
    reference = ppm.removeprefix(b'P6\n256 256\n255\n')
    assert len(reference) == len(pixels) == 256*256*3
    def formula(x, y):
        t = x/256 if kind == 2 else min(1, math.hypot(x-128, y-128)/128)
        return [round(v*255) for v in (t*t, min(3*t, 1, 3*(1-t)), 1-t)]

    errors = []
    for i in range(0, len(pixels), 3):
        x, y = i//3 % 256 + .5, i//768 + .5
        expected = formula(x, y)
        rgb = pixels[i:i+3]
        if max(abs(a-b) for a, b in zip(rgb, expected)) > 1:
            raise ValueError((kind, x, y, list(rgb), expected))
        # Splash samples at integer coordinates, Cairo at pixel centers.
        corner = formula(x-.5, y-.5)
        if max(abs(a-b) for a, b in zip(reference[i:i+3], corner)) > 1:
            raise ValueError((kind, x, y, list(reference[i:i+3]), corner))
        errors.append(max(abs(a-b) for a, b in zip(rgb, reference[i:i+3])))
    assert max(errors) <= (3 if kind == 2 else 6)
    print(kind, errors.count(0), 'exact pixels, max channel difference', max(errors))


def check_knots(probe):
    # Only one channel changes at each of these off-grid sample positions.
    tables = []
    for at in (19, 101, 233):
        values = bytearray(257)
        values[at] = 255
        tables.append(stream('/FunctionType 0 /Domain [0 1] /Range [0 1] /Size [257] '
                             '/BitsPerSample 8', values.decode('latin1')))
    row = bytearray(257*3)
    row[3*19] = row[3*101+1] = row[3*233+2] = 255
    for domain in ('0 1', '1 0'):
        spec = (f'/Shading << /S << /ShadingType 2 /ColorSpace /DeviceRGB /Domain [{domain}] '
                '/Coords [.5 0 256.5 0] /Extend [true true] /Function [8 0 R 9 0 R 10 0 R] >> >>')
        pdf = document('/S sh', media='0 0 257 16', resources=spec, extra=tables)
        result = subprocess.check_output([probe, '0', '257'], input=pdf, timeout=10)
        assert result.split(b'\n', 2)[2] == row*16
        row = b''.join(row[i:i+3] for i in range(len(row)-3, -1, -3))


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as tmp:
        probe = Path(tmp) / 'probe'
        flags = subprocess.check_output(['pkg-config', '--cflags', '--libs', 'cairo', 'zlib'], text=True)
        subprocess.run(['cc', '-std=c99', '-O3', '-I', MODULE, HERE / 'probe.c', MODULE / 'reader.c',
                        '-o', probe, *flags.split(), '-lm'], check=True)
        check_knots(probe)
        for kind in (2, 3):
            compare(probe, kind)
