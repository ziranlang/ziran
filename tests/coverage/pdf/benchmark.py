"""Time native-resolution grayscale and soft-masked RGB page reads."""
import argparse
from pathlib import Path
import subprocess
import tempfile

from operators import stream
from run import HERE, MODULE, document

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--compare', help='PDF commit with matching reader headers for alternating checkerboard runs')
args = parser.parse_args()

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
    if args.compare:
        baseline = Path(tmp) / 'baseline'
        revision = subprocess.check_output(['git', '-C', MODULE, 'rev-parse', '--verify', '--end-of-options',
                                            args.compare + '^{commit}'], text=True).strip()
        subprocess.run(['git', '-C', MODULE, 'diff', '--exit-code', '--quiet', revision, '--', '*.h', '*.inc'],
                       check=True)
        source = subprocess.check_output(['git', '-C', MODULE, 'show', revision + ':reader.c'])
        subprocess.run(['cc', '-std=c99', '-O3', '-I', MODULE, HERE / 'benchmark.c', '-x', 'c', '-',
                        '-o', baseline, *flags.split(), '-lm'], input=source, check=True)

    def compare(mode, pdf):
        if not args.compare:
            subprocess.run([exe, mode], input=pdf, check=True)
            return
        for batch in range(6):
            order = (baseline, exe) if batch % 2 == 0 else (exe, baseline)
            for binary in order:
                print(batch + 1, 'before' if binary == baseline else 'after', end=' ', flush=True)
                subprocess.run([binary, mode, 'once'], input=pdf, check=True)

    subprocess.run([exe], input=data, check=True)

    spec = '/Type /XObject /Subtype /Image /Width 1024 /Height 1024 /BitsPerComponent 8 '
    red = stream(spec + '/ColorSpace /DeviceRGB /SMask 9 0 R', '\xff\x00\x00' * 1048576)
    ramp = bytes(range(256)) * 5
    samples = b''.join(ramp[y % 256:y % 256 + 1024] for y in range(1024))
    mask = stream(spec + '/ColorSpace /DeviceGray', samples.decode('latin1'))
    masked = document('1024 0 0 1024 0 0 cm /Scan Do', media='0 0 1024 1024',
                      resources='/XObject << /Scan 8 0 R >>', extra=[red, mask])
    subprocess.run([exe, 'masked'], input=masked, check=True)

    # Alternating red and green pixels. The green key is transparent.
    rows = ('\xff\x00\x00\x00\xff\x00' * 512 + '\x00\xff\x00\xff\x00\x00' * 512) * 512
    keyed = stream(spec + '/ColorSpace /DeviceRGB /Mask [0 0 255 255 0 0]', rows)
    checker = document('1024 0 0 1024 0 0 cm /Scan Do', media='0 0 1024 1024',
                       resources='/XObject << /Scan 8 0 R >>', extra=[keyed])
    compare('key', checker)

    # Same visible checkerboard, now with a separate one-bit opacity plane.
    color = stream(spec + '/ColorSpace /DeviceRGB /Mask 9 0 R', rows)
    plane = stream('/Type /XObject /Subtype /Image /Width 1024 /Height 1024 /ImageMask true',
                   ('\x55' * 128 + '\xaa' * 128) * 512)
    explicit = document('1024 0 0 1024 0 0 cm /Scan Do', media='0 0 1024 1024',
                        resources='/XObject << /Scan 8 0 R >>', extra=[color, plane])
    compare('explicit', explicit)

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
