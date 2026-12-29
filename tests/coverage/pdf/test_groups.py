"""Independent color arithmetic for PDF transparency group forms."""
from pathlib import Path
import subprocess
import tempfile

from operators import stream
from run import HERE, MODULE, document
from test_transfer import render, splash


def example(isolated, knockout, blend='Normal', opacity='1', gray=False):
    # The center band receives both marks. Outer strips retain the backdrop.
    space = 'DeviceGray' if gray else 'DeviceRGB'
    form = stream('/Type /XObject /Subtype /Form /BBox [0 0 96 32] /Matrix [1 0 0 1 16 0] '
                  f'/Group << /Type /Group /S /Transparency /CS /{space} /I {str(isolated).lower()} '
                  f'/K {str(knockout).lower()} >> /Resources << /ExtGState << /Fade << /ca .6 '
                  f'/BM /{blend} >> >> >>',
                  '/Fade gs 1 0 0 rg 0 0 64 32 re f 0 0 1 rg 32 0 64 32 re f')
    return document('0 1 0 rg 0 0 128 32 re f /Outer gs /F Do', media='0 0 128 32',
                    resources=f'/ExtGState << /Outer << /ca {opacity} >> >> /XObject << /F 8 0 R >>',
                    extra=[form])


def examples():
    for isolated in (False, True):
        for knockout in (False, True):
            for blend in ('Normal', 'Multiply'):
                yield isolated, knockout, blend, '1'
            yield isolated, knockout, 'Normal', '.6'


def oracle(isolated, knockout, blend, opacity):
    green = (0., 1., 0.)
    row = bytearray()
    for x in range(128):
        marks = []
        if 16 <= x < 80:
            marks.append((1., 0., 0.))
        if 48 <= x < 112:
            marks.append((0., 0., 1.))
        if knockout:
            marks = marks[-1:]
        # Premultiplied source-over with a transparent or green backdrop.
        alpha = 0. if isolated else 1.
        rgb = (0., 0., 0.) if isolated else green
        for ink in marks:
            color = ink if blend == 'Normal' else tuple(s*(1-alpha+b) for s, b in zip(ink, rgb))
            rgb = tuple(.6*s+.4*b for s, b in zip(color, rgb))
            alpha = .6+.4*alpha
        q = float(opacity)
        row.extend(round(255*(q*c+(1-q*alpha)*b)) for c, b in zip(rgb, green))
    return bytes(row)*32


def verify(probe):
    for spec in examples():
        pdf = example(*spec)
        rgb = render(probe, pdf, 128, 32)
        ref = splash(pdf)
        expected = oracle(*spec)
        assert len(ref) == len(expected)
        ordinary = oracle(spec[0], False, *spec[2:])
        # Splash versions that ignore K must still agree with ordinary
        # composition in the overlap. Everywhere else the oracles coincide.
        error = max(abs(x-y) for x, y in zip(rgb, expected))
        def agrees(colors):
            return all(abs(x-y) <= (19 if i//3 % 128 in (80, 112) else 2)
                       for i, (x, y) in enumerate(zip(ref, colors)))

        direct = agrees(expected)
        print(spec, 'reader error', error, 'Poppler', 'matched' if direct else 'ignored knockout')
        assert error <= 1
        assert direct or (spec[1] and agrees(ordinary))


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as tmp:
        probe = Path(tmp) / 'probe'
        flags = subprocess.check_output(['pkg-config', '--cflags', '--libs', 'cairo', 'zlib'], text=True)
        subprocess.run(['cc', '-std=c99', '-O3', '-I', MODULE, HERE / 'probe.c', MODULE / 'reader.c',
                        '-o', probe, *flags.split(), '-lm'], check=True)
        verify(probe)
