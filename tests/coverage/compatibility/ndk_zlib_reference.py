"""Exercise pinned Android libz and independently decode its streams without awarding coverage."""

import gzip
import os
from pathlib import Path
import subprocess
import tempfile
import zlib

from native import inventory
import ndk_behavior as behavior
import ndk_targets as targets
import ndk_back
import ndk_gzip
import ndk_trees
import ndk_zlib


# Require genuine RFC 1950 streams, including for level zero and binary data.
# Two matching mistakes in the encoder and decoder can otherwise pass a round trip.
LEVELS = (-1, 0, 1, 6, 9)


def streams():
    lines = ['#include <stdio.h>', '#include <zlib.h>', 'int main(void) {',
             '  Bytef src[1024], dst[1100];',
             '  for (unsigned i=0; i<sizeof src; ++i) src[i]=(Bytef)(i*i+13*i);']
    for level in LEVELS:
        call = 'compress(dst,&n,src,sizeof src)' if level == -1 else f'compress2(dst,&n,src,sizeof src,{level})'
        lines.extend(['  { uLongf n=sizeof dst;', f'    if ({call}!=Z_OK || n>sizeof dst) return 1;',
                      '    for (unsigned i=0; i<n; ++i) printf("%02x",(unsigned)dst[i]);',
                      '    printf("\\n"); }'])
    return '\n'.join([*lines, '  return 0;', '}', ''])


def check_streams(text):
    expected = bytes((i*i + 13*i) & 255 for i in range(1024))
    for level, line in zip(LEVELS, text.splitlines(), strict=True):
        encoded = bytes.fromhex(line)
        decoder = zlib.decompressobj()
        decoded = decoder.decompress(encoded, len(expected)+1)
        if (decoded != expected or not decoder.eof or decoder.unused_data or decoder.unconsumed_tail or
                (level == 0 and encoded[2] & 6)):
            raise ValueError(f'Invalid compressed data at level {level}')


def gzip_streams():
    return r'''#define _GNU_SOURCE 1
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <zlib.h>
int main(void) {
    unsigned char data[1024];
    for (int i=0;i<1024;i++) data[i]=(i*23+41)&255;
    const char *modes[]={"wb0","wb1","wb6","wb9"};
    for (int j=0;j<4;j++) {
        gzFile f=gzopen("input",modes[j]); if (!f) return 71;
        if (gzwrite(f,data,512)!=512 || gzflush(f,Z_SYNC_FLUSH)!=Z_OK ||
            gzwrite(f,data+512,512)!=512 || gzclose(f)!=Z_OK) return 72;
        f=gzopen("input","ab");
        if (!f || gzputs(f,"XYZ")!=3 || gzclose(f)!=Z_OK) return 73;
        int fd=open("input",O_RDONLY); if (fd<0) return 74;
        unsigned char bytes[2000]; int n=read(fd,bytes,sizeof bytes);
        if (n<=0 || n>=sizeof bytes || close(fd) || unlink("input")) return 75;
        for (int k=0;k<n;k++) printf("%02x",(unsigned)bytes[k]);
        printf("\n");
    }
    return 0;
}
'''


def check_gzip_streams(text):
    expected = bytes((i*23 + 41) & 255 for i in range(1024)) + b'XYZ'
    for level, line in zip((0, 1, 6, 9), text.splitlines(), strict=True):
        if gzip.decompress(bytes.fromhex(line)) != expected:
            raise ValueError(f'Invalid flushed or appended gzip data at level {level}')


def main():
    pin = inventory('android-ndk', symbols=True)
    sdk = Path(os.environ.get('ANDROID_HOME', Path.home() / 'Android/Sdk'))
    tools = sdk / 'ndk' / pin['version'].split()[0] / 'toolchains/llvm/prebuilt/linux-x86_64'
    entries = {entry.split('@@')[0] for entry in pin['symbols']}
    with tempfile.TemporaryDirectory(prefix='ndk-zlib-') as scratch:
        root = Path(scratch)
        source = root / 'calls.c'
        work = root / 'work'
        work.mkdir()
        encode = root / 'encode.c'
        encode.write_text(streams())
        gzip_source = root / 'gzip.c'
        gzip_source.write_text(gzip_streams())
        command = ['unshare', '--user', '--map-current-user', '--pid', '--fork']
        for abi in (*targets.HOST, targets.ARM):
            if {p.name: behavior.digest(p) for p in targets.archives(tools, abi)} != targets.ARCHIVES[abi]:
                raise ValueError('Unexpected NDK libraries')
            for probe in (ndk_zlib, ndk_gzip, ndk_back, ndk_trees):
                groups = probe.groups()
                source.write_text(probe.program())
                missing = {f'{abi}/libz.so:{name}' for name in groups} - entries
                if missing:
                    raise ValueError(f'Unknown NDK exports: {sorted(missing)}')
                binary = probe.build(tools, abi, source, groups)
                if abi == targets.ARM:
                    print(f'{abi} {probe.__name__} linked only')
                    continue
                output = subprocess.check_output([*command, binary], cwd=work, text=True, timeout=30)
                for name, values in probe.parse(output).items():
                    for label, passed in zip(groups[name], values, strict=True):
                        if not passed:
                            raise ValueError(f'{abi} {name} failed {label}')
                if any(work.iterdir()):
                    raise ValueError(f'{abi} left gzip fixtures behind')
                print(f'{abi} {probe.__name__} {len(groups)} exports, '
                      f'{sum(map(len, groups.values()))} checks', flush=True)
            if abi in targets.HOST:
                binary = ndk_zlib.build(tools, abi, encode, {'compress', 'compress2'})
                check_streams(subprocess.check_output([*command, binary], cwd=work, text=True, timeout=30))
                calls = {'gzopen', 'gzwrite', 'gzflush', 'gzclose', 'gzputs'}
                binary = ndk_gzip.build(tools, abi, gzip_source, calls)
                output = subprocess.check_output([*command, binary], cwd=work, text=True, timeout=30)
                check_gzip_streams(output)
                if any(work.iterdir()):
                    raise ValueError(f'{abi} left gzip streams behind')
                print(f'{abi} independently decoded {len(LEVELS)} zlib and 4 gzip streams', flush=True)


if __name__ == '__main__':
    main()
