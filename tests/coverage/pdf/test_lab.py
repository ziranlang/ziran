"""Check an unmodified PDF.js Lab document against its own samples and Little CMS."""
from hashlib import sha256
from pathlib import Path
import re
import subprocess
import sys
import tempfile
import zlib

from cal_reference import XYZ, lab_sample
from run import HERE, MODULE


def source(data):
    if sha256(data).hexdigest() != '73984619bd5fc699aa87118abe8608904b3aab762045326c96950716d3ce11e3':
        raise ValueError('Expected Mozilla PDF.js test/pdfs/issue2761.pdf')

    def unpack(number):
        header = re.search(rb'\b%d 0 obj\s*<<.*?stream\r?\n' % number, data)
        return zlib.decompress(data[header.end():])

    # In this pinned document object 17 positions image 23. Its 298 by 302
    # byte indices select triples from object 18 through color space 28.
    indices, lut = unpack(23), unpack(18)
    white = XYZ(.9642, 1, .8249)
    palette = [bytes.fromhex(lab_sample(lut[i:i+3], white, (-128, 127, -128, 127)))
               for i in range(0, len(lut), 3)]
    return indices, lut, palette


if __name__ == '__main__':
    data = Path(sys.argv[1]).read_bytes()
    indices, _, palette = source(data)
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / 'probe'
        flags = subprocess.check_output(['pkg-config', '--cflags', '--libs', 'cairo', 'zlib'], text=True)
        subprocess.run(['cc', '-std=c99', '-O3', '-I', MODULE, HERE / 'probe.c', MODULE / 'reader.c',
                        '-o', exe, *flags.split(), '-lm'], check=True)
        output = subprocess.check_output([exe, '0', '792'], input=data)
    if output == b'rejected':
        raise ValueError('Reader rejected the original document')
    header, body = output.split(b'\n', 1)
    if header.split()[:5] != [b'1', b'612', b'792', b'612', b'792']:
        raise ValueError(header)
    pixels = body[int(header.split()[-1]):].split(b'\n', 1)[1]
    checked = 0
    for y in range(525, 569):
        for x in range(95, 138):
            if 110 <= x <= 123 and 542 <= y <= 553:
                continue  # Exclude the embedded font glyph drawn over the map.
            col = int((x + .5 - 92.274) * 298 / 48.012)
            row = int((570.876 - y - .5) * 302 / 48.012)
            expected = palette[indices[row * 298 + col]]
            pos = 3 * ((791 - y) * 612 + x)
            if pixels[pos:pos+3] != expected:
                raise ValueError((x, y, expected.hex(), pixels[pos:pos+3].hex()))
            checked += 1
    print(f'issue2761.pdf: {checked} exact map pixels passed')
