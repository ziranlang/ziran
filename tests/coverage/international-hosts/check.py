"""Pass a local Unicode 15.1 IdnaTestV2.txt for offline checks."""
import ctypes as c
import hashlib
import re
import subprocess
import sys
import tempfile
from pathlib import Path
from urllib.request import urlopen

here = Path(__file__).resolve().parent
url = 'https://www.unicode.org/Public/idna/15.1.0/IdnaTestV2.txt'
raw = Path(sys.argv[1]).read_bytes() if len(sys.argv) > 1 else urlopen(url).read()
digest = 'd668c4ea58d60fe04e6c011df98e0b317da6abaa1273d58f42b581eb0dd7adda'
if hashlib.sha256(raw).hexdigest() != digest:
    raise ValueError('Expected Unicode 15.1 IdnaTestV2.txt')


def field(value):
    return re.sub(r'\\u([0-9a-fA-F]{4})|\\x\{([0-9a-fA-F]+)\}',
                  lambda m: chr(int(m[1] or m[2], 16)), value.strip())


with tempfile.TemporaryDirectory() as tmp:
    lib = tmp + '/test.so'
    subprocess.run(['cc', '-std=c99', '-Wall', '-Wextra', '-Werror', '-pedantic',
                    '-fPIC', '-shared', str(here / 'check.c'), '-o', lib], check=True)
    test = c.CDLL(lib)
    test.convert.restype = c.c_char_p
    test.convert.argtypes = [c.c_char_p, c.c_int, c.c_int]
    failures = count = 0
    for line in raw.decode().splitlines():
        row = line.partition('#')[0].strip()
        if not row:
            continue
        source, uni, status, ascii_name, errors, *_ = map(field, row.split(';'))
        uni = uni or source
        ascii_name = ascii_name or uni
        # Both directions enforce the nontransitional ToASCII DNS constraints.
        invalid = (errors or status) not in ('', '[]')
        data = source.encode('utf8', 'surrogatepass')
        for mode, wanted in enumerate((ascii_name, uni)):
            actual = test.convert(data, len(data), mode)
            expected = None if invalid else wanted.encode()
            if actual != expected:
                if failures < 8:
                    print(repr(source), actual, expected, errors or status)
                failures += 1
            count += 1
    print(f'Unicode 15.1 strict IDNA: {count-failures}/{count}', flush=True)
    if test.check() or failures:
        sys.exit(1)
