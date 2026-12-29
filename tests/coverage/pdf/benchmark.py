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
