"""Check device transfer functions against byte arithmetic and Poppler Splash."""
from pathlib import Path
import subprocess
import tempfile

from operators import stream
from run import HERE, MODULE, document


IDENTITY = '<< /FunctionType 2 /Domain [0 1] /N 1 >>'
INVERT = '<< /FunctionType 2 /Domain [0 1] /N 1 /C0 [1] /C1 [0] >>'
SQUARE = '<< /FunctionType 2 /Domain [0 1] /N 2 >>'


def render(probe, pdf, width, height):
    output = subprocess.check_output([probe, '0', str(max(width, height))], input=pdf, timeout=10)
    header, _, rgb = output.split(b'\n', 2)
    assert list(map(int, header.split())) == [2, width, height, width, height, 0]
    assert len(rgb) == 3*width*height
    return rgb


def splash(pdf, gray=False):
    options = ['-gray'] if gray else []
    return subprocess.check_output(['pdftoppm', '-r', '72', '-singlefile', *options, '-'],
                                   input=pdf, timeout=10).split(b'\n', 3)[3]


def swatches(probe):
    for channel in range(4):
        parts = [IDENTITY]*4
        parts[channel] = INVERT
        resources = f'/ExtGState << /G << /TR [{" ".join(parts)}] >> >>'
        pdf = document('/G gs .2 .4 .6 rg 0 0 16 16 re f .2 g 16 0 16 16 re f',
                       media='0 0 32 16', resources=resources)
        row = b''
        for color in [(51, 102, 153), (51, 51, 51)]:
            row += bytes(255-v if i == channel else v for i, v in enumerate(color))*16
        assert render(probe, pdf, 32, 16) == row*16 == splash(pdf)
        # Only the separate grayscale output device uses entry four.
        gray = splash(pdf, gray=True)
        assert len(gray) == 512
        assert all(gray[i] == (204 if channel == 3 else 51) for i in range(512) if i%32 >= 16)


def ramps(probe):
    states = f'/ExtGState << /G << /TR2 [{SQUARE} {INVERT} {IDENTITY} {INVERT}] >> >>'
    raw = bytes(range(256))*16
    expected = bytes(v for x in range(256) for v in ((x*x+127)//255, 255-x, x))*16
    for n, space in [(1, 'DeviceGray'), (3, 'DeviceRGB')]:
        data = raw if n == 1 else bytes(x for x in raw for _ in range(3))
        image = stream(f'/Type /XObject /Subtype /Image /Width 256 /Height 16 /ColorSpace /{space} '
                       '/BitsPerComponent 8', data.decode('latin1'))
        pdf = document('/G gs 256 0 0 16 0 0 cm /I Do', media='0 0 256 16',
                       resources=states + ' /XObject << /I 8 0 R >>', extra=[image])
        assert render(probe, pdf, 256, 16) == expected
        reference = splash(pdf)
        assert len(reference) == len(expected)
        error = max(abs(a-b) for a, b in zip(reference, expected))
        print(space, 'max Poppler difference', error)
        # Compare the transfer on the same pixels selected by Splash's image scaler.
        base = splash(document('256 0 0 16 0 0 cm /I Do', media='0 0 256 16',
                               resources='/XObject << /I 8 0 R >>', extra=[image]))
        assert max(abs(a-b) for a, b in zip(base, bytes(x for x in raw for _ in range(3)))) <= 1
        mapped = bytes(v for x in base[::3] for v in ((x*x+127)//255, 255-x, x))
        assert max(abs(a-b) for a, b in zip(reference, mapped)) <= 1
    shading = (' /Shading << /S << /ShadingType 2 /ColorSpace /DeviceGray '
               f'/Coords [.5 0 255.5 0] /Extend [true true] /Function {IDENTITY} >> >>')
    pdf = document('/S sh q /G gs 0 0 256 16 re W n /S sh Q', media='0 0 256 32',
                   resources=states + shading)
    assert render(probe, pdf, 256, 32) == bytes(x for x in raw for _ in range(3)) + expected


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as tmp:
        probe = Path(tmp) / 'probe'
        flags = subprocess.check_output(['pkg-config', '--cflags', '--libs', 'cairo', 'zlib'], text=True)
        subprocess.run(['cc', '-std=c99', '-O3', '-I', MODULE, HERE / 'probe.c', MODULE / 'reader.c',
                        '-o', probe, *flags.split(), '-lm'], check=True)
        swatches(probe)
        ramps(probe)
