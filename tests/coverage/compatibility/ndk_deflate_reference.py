"""Check Android streaming compression and independently decode the emitted bytes."""

import os
from pathlib import Path
import subprocess
import tempfile
import zlib

from native import inventory
import ndk_behavior as behavior
from ndk_children import observe
import ndk_deflate as probe
import ndk_targets as targets


# window, level, strategy, first flush, preset dictionary
CASES = [(w, 6, 0, f, 0) for w in (15, -15, 31) for f in (0, 1, 2, 3, 5)] + [
    (15, 0, 0, 2, 0), (9, 1, 3, 3, 0), (-9, 9, 4, 5, 0), (31, 6, 2, 1, 0),
    (15, 9, 1, 0, 1), (-15, 6, 0, 0, 1), (15, 2, 1, 5, 0),
]


def streams():
    rows = ','.join('{' + ','.join(map(str, case)) + '}' for case in CASES)
    return '''#include <stdio.h>
#include <zlib.h>
static Bytef data[2048], packed[4096];
int main(void) {
    int cases[][5]={''' + rows + r'''};
    for(unsigned i=0;i<sizeof data;i++)data[i]=(Bytef)((i*29+i/8)%251);
    for(unsigned j=0;j<sizeof cases/sizeof cases[0];j++) {
        int *p=cases[j]; z_stream s={0};
        if(deflateInit2(&s,p[1],Z_DEFLATED,p[0],8,p[2])!=Z_OK)return 31;
        if(p[4] && deflateSetDictionary(&s,data,1024)!=Z_OK)return 32;
        s.next_in=data; s.avail_in=1024; s.next_out=packed; s.avail_out=sizeof packed;
        if(deflate(&s,p[3])!=Z_OK || s.avail_in)return 33;
        s.avail_in=1024;
        int result=Z_OK;
        while(result==Z_OK && s.total_out+19<=sizeof packed) {
            s.avail_out=19;
            result=deflate(&s,Z_FINISH);
            if(result==Z_OK && s.avail_out==19)return 34;
        }
        if(result!=Z_STREAM_END || s.avail_in || s.total_in!=(p[4]?3072:2048))return 35;
        if(deflateEnd(&s)!=Z_OK)return 36;
        for(unsigned k=0;k<s.total_out;k++)printf("%02x",(unsigned)packed[k]);
        printf("\n");
    }
    return 0;
}
'''


def check_streams(text):
    expected = bytes((i * 29 + i // 8) % 251 for i in range(2048))
    for case, line in zip(CASES, text.splitlines(), strict=True):
        bits, level, _, _, preset = case
        packed = bytes.fromhex(line)
        decoder = zlib.decompressobj(bits, zdict=expected[:1024]) if preset else zlib.decompressobj(bits)
        data = decoder.decompress(packed, len(expected) + 1)
        if (data != expected or not decoder.eof or decoder.unused_data or decoder.unconsumed_tail or
                (level == 0 and packed[2] & 6)):
            raise ValueError(f'Invalid deflate stream for {case}')
        if preset:
            # A valid wrapped stream must advertise the checksum of its dictionary.
            if bits > 0 and (not packed[1] & 32 or int.from_bytes(packed[2:6], 'big') != zlib.adler32(expected[:1024])):
                raise ValueError('Missing dictionary identifier')
            if bits < 0:
                try:
                    zlib.decompress(packed, bits)
                except zlib.error:
                    continue
                raise ValueError('Raw stream did not use its preset history')


def main():
    pin = inventory('android-ndk', symbols=True)
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    tools = sdk / 'ndk' / pin['version'].split()[0] / 'toolchains/llvm/prebuilt/linux-x86_64'
    entries = {entry.split('@@')[0] for entry in pin['symbols']}
    groups = probe.groups()
    with tempfile.TemporaryDirectory(prefix='ndk-deflate-') as scratch:
        root = Path(scratch)
        source = root / 'calls.c'
        source.write_text(probe.program())
        encoder = root / 'encoder.c'
        encoder.write_text(streams())
        for abi in (*targets.HOST, targets.ARM):
            behavior.reference_inputs(tools, probe, abi)
            missing = {f'{abi}/libz.so:{name}' for name in groups} - entries
            if missing:
                raise ValueError(f'Unknown NDK exports: {sorted(missing)}')
            binary = probe.build(tools, abi, source, groups)
            if abi == targets.ARM:
                print(abi, 'linked only')
                continue
            results = probe.parse(subprocess.check_output([binary], cwd=root, text=True, timeout=15))
            for name, values in results.items():
                for label, passed in zip(groups[name], values, strict=True):
                    if not passed:
                        raise ValueError(f'{abi} {name} failed {label}')
            binary = probe.build(tools, abi, encoder, {'deflateInit2_', 'deflateSetDictionary', 'deflate', 'deflateEnd'})
            check_streams(subprocess.check_output([binary], cwd=root, text=True, timeout=15))
            print(abi, len(groups), 'exports,', sum(map(len, groups.values())), 'checks,',
                  len(CASES), 'independently decoded streams')


if __name__ == '__main__':
    observe(main)
