#!/usr/bin/env python3
"""Compare the portable FIPS 202 core with CPython, including rate boundaries."""
import ctypes
import hashlib
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix='ziran-sha3-') as scratch:
    scratch = Path(scratch)
    source = scratch / 'check.c'
    source.write_text('''#include "sha3.h"
void check(unsigned rate, unsigned suffix, const unsigned char *data,
           unsigned n, unsigned split, unsigned char *out, unsigned length) {
  ZxSha3 s;
  zx_sha3_init(&s, rate);
  zx_sha3_update(&s, data, split);
  zx_sha3_update(&s, data + split, n - split);
  zx_sha3_digest(&s, suffix, out, length);
  zx_sha3_digest(&s, suffix, out, length);
}
''')
    library = scratch / 'check.so'
    subprocess.run(['cc', '-std=c99', '-O2', '-Wall', '-Wextra', '-Werror',
                    '-shared', '-fPIC', '-I', str(ROOT/'modules/crypto'),
                    str(source), '-o', str(library)], check=True)
    check = ctypes.CDLL(str(library)).check
    check.argtypes = [ctypes.c_uint, ctypes.c_uint, ctypes.c_char_p,
                     ctypes.c_uint, ctypes.c_uint, ctypes.c_void_p, ctypes.c_uint]
    count = 0
    for name, rate, suffix in [('sha3_224',144,6), ('sha3_256',136,6),
                             ('sha3_384',104,6), ('sha3_512',72,6),
                             ('shake_128',168,31), ('shake_256',136,31)]:
        for n in [0,1,3,rate-1,rate,rate+1,2*rate-1,2*rate,2*rate+1,4096]:
            data = bytes((i*37+11)%256 for i in range(n))
            reference = getattr(hashlib,name)(data)
            sizes = [0,1,rate-1,rate,rate+1,2*rate+17] if suffix==31 else [reference.digest_size]
            for size in sizes:
                expected = reference.digest(size) if suffix==31 else reference.digest()
                for split in sorted({0,n//2,n}):
                    out = ctypes.create_string_buffer(max(1,size))
                    check(rate,suffix,data,n,split,out,size)
                    assert out.raw[:size] == expected, (name,n,split,size)
                    count += 1
    print(f'{count} CPython SHA3/SHAKE core comparisons passed')
