"""Verify unmodified veraPDF t03 documents against their vector artwork."""
from hashlib import sha256
from pathlib import Path
import subprocess
import sys
import tempfile

from run import HERE, MODULE

# The second file deliberately violates PDF/A's same-name consistency rule.
# Its full-tint eyes use a different transform from the body.
DOCUMENTS = {
    '94a1c04d470275dc5f335cbca0e3a49c1a6c45d59b26d7c2f676da15bb7075cf': (2, 'e6007e'),
    '65ba3b095b1f07126854da1d4e0c2a4d0ca2984e4255006117b1a36be4287d55': (1, '009fe3'),
}

# Hand-transcribed ten-point cells from the path starting at (40, 650).
ART = ('..#.....#..', '...#...#...', '..#######..', '.##o###o##.',
       '###########', '#.#######.#', '#.#.....#.#', '...##.##...')


def verify(probe, path):
    data = path.read_bytes()
    pages, eye = DOCUMENTS[sha256(data).hexdigest()]
    # 57% tint after three right rolls. RGB slopes are -0.098039, -1, -0.505882.
    colors = {'.': 'ffffff', '#': 'f16eb6', 'o': eye}
    checked = 0
    for page in range(pages):
        output = subprocess.check_output([probe, str(page), '792'], input=data)
        header, body = output.split(b'\n', 1)
        count, w, h, width, height, length = map(int, header.split())
        pixels = body[length:].split(b'\n', 1)[1]
        if (count, w, h, width, height, len(pixels)) != (pages, 612, 792, 612, 792, 612*792*3):
            raise ValueError(header)
        for y in range(80):
            for x in range(110):
                expected = colors[ART[y//10][x//10]]
                pos = 3 * ((72 + y)*612 + 40 + x)
                observed = pixels[pos:pos+3].hex()
                if observed != expected:
                    raise ValueError((path, page, x, y, expected, observed))
                checked += 1
    print(f'{path.name} passed {checked} exact pixels on {pages} page(s)')


if __name__ == '__main__':
    if len(sys.argv) != 3 or {sha256(Path(p).read_bytes()).hexdigest() for p in sys.argv[1:]} != DOCUMENTS.keys():
        raise SystemExit('Supply veraPDF 6-2-4-4-t03-pass-a.pdf and 6-2-4-4-t03-fail-a.pdf')
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / 'probe'
        flags = subprocess.check_output(['pkg-config', '--cflags', '--libs', 'cairo', 'zlib'], text=True)
        subprocess.run(['cc', '-std=c99', '-O3', '-I', MODULE, HERE / 'probe.c', MODULE / 'reader.c',
                        '-o', exe, *flags.split(), '-lm'], check=True)
        for arg in sys.argv[1:]:
            verify(exe, Path(arg))
