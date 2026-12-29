"""Time full page reads of a 2048-square uncompressed DeviceGray scan."""
from pathlib import Path
import subprocess
import tempfile

from run import HERE, MODULE, document

pixels = bytes(range(256)) * 16384
scan = (b'<< /Type /XObject /Subtype /Image /Width 2048 /Height 2048 '
        b'/ColorSpace /DeviceGray /BitsPerComponent 8 /Length 4194304 >>\nstream\n'
        + pixels + b'\nendstream')
data = document('2048 0 0 2048 0 0 cm /Scan Do', media='0 0 2048 2048',
                resources='/XObject << /Scan 8 0 R >>', extra=[scan])
with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / 'scan'
    flags = subprocess.check_output(['pkg-config', '--cflags', '--libs', 'cairo', 'zlib'], text=True)
    subprocess.run(['cc', '-std=c99', '-O3', '-I', MODULE, HERE / 'benchmark.c', MODULE / 'reader.c',
                    '-o', exe, *flags.split(), '-lm'], check=True)
    subprocess.run([exe], input=data, check=True)

    # At native resolution compare every pixel with an independent composite.
    # In particular, the clip with a hole has the same bounds as the page.
    probe = Path(tmp) / 'probe'
    subprocess.run(['cc', '-std=c99', '-O3', '-I', MODULE, HERE / 'probe.c', MODULE / 'reader.c',
                    '-o', probe, *flags.split(), '-lm'], check=True)
    samples = bytes((x + 3*y) % 256 for y in range(80) for x in range(120))
    image = (b'<< /Type /XObject /Subtype /Image /Width 120 /Height 80 '
             b'/ColorSpace /DeviceGray /BitsPerComponent 8 /Length 9600 >>\nstream\n'
             + samples + b'\nendstream')
    resources = ('/XObject << /Scan 8 0 R >> /ExtGState << /Blend << /BM /Multiply >> '
                 '/Transparent << /ca 0 >> >>')
    for state, expected in [
        ('', lambda x, y, g: (g, g, g)),
        ('/Blend gs', lambda x, y, g: (g, 0, 0)),
        ('/Transparent gs', lambda x, y, g: (255, 0, 0)),
        ('0 0 120 80 re 30 20 60 40 re W* n',
         lambda x, y, g: (255, 0, 0) if 30 <= x < 90 and 20 <= y < 60 else (g, g, g)),
    ]:
        source = document(f'1 0 0 rg 0 0 120 80 re f {state} 120 0 0 80 0 0 cm /Scan Do',
                          resources=resources, extra=[image])
        rgb = subprocess.check_output([probe, '0', '120'], input=source).split(b'\n', 2)[2]
        reference = b''.join(bytes(expected(i % 120, i // 120, g)) for i, g in enumerate(samples))
        if rgb != reference:
            raise ValueError(f'Unexpected composite for {state!r}')
    print('Native scan, multiply, transparency and clip checks passed')
