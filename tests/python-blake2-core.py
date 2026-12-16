#!/usr/bin/env python3
"""Compare shared streaming BLAKE2 with CPython, including parameter blocks."""
import ctypes
import hashlib
from pathlib import Path
import struct
import subprocess
import sys
import tempfile

assert sys.implementation.name == 'cpython' and sys.version_info[:3] == (3,13,5)
ROOT = Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory(prefix='ziran-blake2-') as scratch:
    scratch = Path(scratch)
    source = scratch/'check.c'
    source.write_text('''#include "blake2.h"
#include "ziran_crypto.h"
void check_existing(const unsigned char *data, unsigned n,
                    const unsigned char *key, unsigned k,
                    unsigned length, unsigned char *out) {
  zx_crypto_blake2b((ZxCryptoBytes){data, n}, (ZxCryptoBytes){key, k}, out, length);
}
int check(unsigned small, const unsigned char *p, const unsigned char *key,
          const unsigned char *data, unsigned n, unsigned split,
          unsigned last, unsigned char *out) {
  ZxBlake2 s;
  if (!zx_blake2_init(&s, small, p, key, last)) return 0;
  zx_blake2_update(&s, data, split);
  zx_blake2_update(&s, data+split, n-split);
  zx_blake2_digest(&s, out);
  zx_blake2_digest(&s, out);
  return 1;
}
''')
    library = scratch/'check.so'
    subprocess.run(['cc','-std=c99','-O2','-Wall','-Wextra','-Werror',
                    '-shared','-fPIC','-I',str(ROOT/'modules/crypto'),
                    '-I',str(ROOT/'src'), str(source),
                    str(ROOT/'modules/crypto/hashes.c'),'-o',str(library)],check=True)
    library = ctypes.CDLL(str(library))
    check = library.check
    check.argtypes = [ctypes.c_uint,ctypes.c_char_p,ctypes.c_char_p,
                     ctypes.c_char_p,ctypes.c_uint,ctypes.c_uint,
                     ctypes.c_uint,ctypes.c_void_p]
    count = 0
    existing = library.check_existing
    existing.argtypes = [ctypes.c_char_p,ctypes.c_uint,ctypes.c_char_p,
                         ctypes.c_uint,ctypes.c_uint,ctypes.c_void_p]
    legacy = 0
    for small in [0,1]:
        maximum, block = (32,64) if small else (64,128)
        constructor = hashlib.blake2s if small else hashlib.blake2b
        for n in [0,1,block-1,block,block+1,2*block,4096]:
            data = bytes((i*37+11)%256 for i in range(n))
            for size in [1,maximum//2,maximum]:
                for key in [b'',b'key',bytes(range(maximum))]:
                    for tree in [False,True]:
                        salt, person = b'salt', b'personal'
                        fanout,depth,leaf,offset,node,inner,last = (3,4,4096,0x123456789abc,2,17,True) if tree else (1,1,0,0,0,0,False)
                        options = dict(digest_size=size,key=key,salt=salt,person=person,
                                       fanout=fanout,depth=depth,leaf_size=leaf,node_offset=offset,
                                       node_depth=node,inner_size=inner,last_node=last)
                        expected = constructor(data,**options).digest()
                        if small:
                            p = struct.pack('<BBBBI6sBB8s8s',size,len(key),fanout,depth,leaf,
                                            offset.to_bytes(6,'little'),node,inner,salt,person)
                        else:
                            p = struct.pack('<BBBBIQBB14x16s16s',size,len(key),fanout,depth,leaf,
                                            offset,node,inner,salt,person)
                        for split in sorted({0,n//2,n}):
                            out = ctypes.create_string_buffer(size)
                            assert check(small,p,key,data,n,split,last,out)==1
                            assert out.raw==expected,(small,n,size,len(key),tree,split)
                            count += 1
                    if not small:
                        out = ctypes.create_string_buffer(size)
                        existing(data,n,key,len(key),size,out)
                        assert out.raw == hashlib.blake2b(data,key=key,digest_size=size).digest()
                        legacy += 1
    print(f'{count} CPython BLAKE2 core comparisons passed')
    print(f'{legacy} existing crypto API comparisons passed')
