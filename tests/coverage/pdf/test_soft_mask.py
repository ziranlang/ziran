"""Independent pixel oracles for graphics-state soft masks."""
from pathlib import Path
import subprocess
import tempfile

from operators import stream
from run import HERE, MODULE, document
from test_transfer import INVERT, SQUARE, render, splash


def mask_page(kind, artwork, marks, transfer='/Identity', state='', backdrop='', resources='', extra=()):
    layer = stream('/Type /XObject /Subtype /Form /BBox [0 0 128 32] '
                   '/Group << /S /Transparency /CS /DeviceRGB /I true >> '
                   '/Resources << /Font << /F1 7 0 R >> /ExtGState << /Fade << /ca .6 >> >> >>', artwork)
    mask = f'<< /Type /Mask /S /{kind} /TR {transfer} /G 8 0 R {backdrop} >>'
    return document('/M gs ' + marks, media='0 0 128 32', extra=[layer, *extra],
                    resources=f'/ExtGState << /M << /SMask {mask} {state} >> >> ' + resources)


def examples():
    bands = '0 g 0 0 32 32 re f /Fade gs 1 g 32 0 32 32 re f 0 g 64 0 32 32 re f'
    fill = '0 0 128 32 re f'
    yield 'alpha', mask_page('Alpha', bands, fill), [0, 102, 102, 255]
    yield 'luminosity', mask_page('Luminosity', bands, fill), [255, 102, 255, 255]
    yield 'backdrop', mask_page('Luminosity', bands, fill, backdrop='/BC [1 1 1]'), [255, 0, 153, 0]
    yield 'inverse', mask_page('Alpha', bands, fill, INVERT), [255, 153, 153, 0]
    yield 'square', mask_page('Luminosity', bands, fill, SQUARE), [255, 163, 255, 255]
    yield 'two transfers', mask_page('Alpha', bands, '1 g ' + fill, INVERT, '/TR ' + INVERT), [255, 153, 153, 0]
    colors = '1 0 0 rg 0 0 32 32 re f 0 1 0 rg 32 0 32 32 re f 0 0 1 rg 64 0 32 32 re f'
    yield 'primaries', mask_page('Luminosity', colors, fill), [178, 105, 227, 255]
    yield 'stroke', mask_page('Alpha', bands, '32 w 0 16 m 128 16 l S'), [0, 102, 102, 255]
    image = stream('/Type /XObject /Subtype /Image /Width 128 /Height 32 /BitsPerComponent 8 '
                   '/ColorSpace /DeviceGray', '\0'*4096)
    yield 'image', mask_page('Alpha', bands, '128 0 0 32 0 0 cm /I Do',
                             resources='/XObject << /I 9 0 R >>', extra=[image]), [0, 102, 102, 255]
    shading = ('/Shading << /S << /ShadingType 2 /Coords [0 0 128 0] /ColorSpace /DeviceGray '
               '/Function << /FunctionType 2 /Domain [0 1] /C0 [0] /C1 [0] /N 1 >> >> >>')
    yield 'shading', mask_page('Alpha', bands, '/S sh', resources=shading), [0, 102, 102, 255]


def verify(probe):
    # A fully opaque mask must preserve antialiasing, holes, the current
    # path and clip, even after a fractional affine transform.
    marks = ('5 2 110 26 re W n 1 .09 -.1 1 4.25 1.5 cm '
             '2 2 m 27 32 65 -6 105 12 c 105 20 l 2 20 l h 30 12 12 5 re f* '
             '1 0 0 rg 98 1 16 15 re B')
    layer = '0 0 128 32 re f BT /F1 8 Tf 3 Tr (Hidden) Tj ET'
    masked = mask_page('Alpha', layer, marks)
    assert render(probe, masked, 128, 32) == render(probe, document(marks, media='0 0 128 32'), 128, 32)
    for name, pdf, values in examples():
        expected = b''.join(bytes([v])*96 for v in values)*32
        pixels = render(probe, pdf, 128, 32)
        reference = splash(pdf)
        assert pixels == expected, (name, list(pixels[:384:96]), values)
        assert len(reference) == len(expected)
        error = max(abs(a-b) for a, b in zip(pixels, reference))
        # Splash antialiases the far edges of the mask rectangles.
        differences = [i//3 for i in range(0, len(pixels), 3) if pixels[i:i+3] != reference[i:i+3]]
        assert all(i % 128 in (32, 64, 96) for i in differences), name
        assert error <= 19, (name, error)
        print(name, 4096-len(differences), 'exact pixels, max edge error', error)


if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as tmp:
        probe = Path(tmp) / 'probe'
        flags = subprocess.check_output(['pkg-config', '--cflags', '--libs', 'cairo', 'zlib'], text=True)
        subprocess.run(['cc', '-std=c99', '-O3', '-I', MODULE, HERE / 'probe.c', MODULE / 'reader.c',
                        '-o', probe, *flags.split(), '-lm'], check=True)
        verify(probe)
