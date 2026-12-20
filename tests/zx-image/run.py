#!/usr/bin/env python3
"""Current ZX01 conformance through the standalone archive and SDK readers."""
from pathlib import Path
import os
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def run(*args):
    result = subprocess.run([str(arg) for arg in args], cwd=ROOT,
                            capture_output=True, text=True, timeout=300)
    if result.returncode:
        raise RuntimeError(f'{args}: {result.stdout[-4000:]}{result.stderr[-4000:]}')
    return result.stdout


def main():
    run('make', '-j1', 'runner-portable', 'runner-core', 'build/ziran-compile')
    symbols = run('nm', '-u', 'build/libzx.a').splitlines()
    forbidden = {'mmap', 'munmap', 'dlopen', 'zx_digest_verified',
                 'zx_digest_record', 'zx_encode_graph'}
    assert not any(line.split()[-1] in forbidden for line in symbols if line.split())
    exported = run('nm', '-g', '--defined-only', 'build/libzx.a').splitlines()
    host_files = {'zx_load_file', 'zx_load_image_file', 'zx_load_image_fd'}
    assert not any(line.split()[-1] in host_files for line in exported if line.split())
    with tempfile.TemporaryDirectory(prefix='ziran-image-') as scratch:
        work = Path(scratch)
        consumer = work / 'consumer'
        run(os.environ.get('CC', 'cc'), '-std=gnu11', '-O1', '-Isrc',
            'tests/zx-image/consumer.c', 'src/zx/context.c', 'build/libzx.a',
            '-lm', '-o', consumer)
        guest = work / 'lua-guest'
        provider = run('python3', 'tools/runner/sources.py', 'native',
                       'src/zx/lua/native.json').splitlines()
        run(os.environ.get('CC', 'cc'), '-std=gnu11', '-Isrc',
            'tests/zx-image/lua-guest.c', 'src/zx/context.c', *provider,
            'build/libzx.a', '-lm', '-o', guest)
        print(run(guest).strip())
        # Published minimal-library vector in docs/zx/image.md, written as bytes.
        words = [0x3130585a, 1, 132, 0, 1, 1, 0x6d, 0,
                 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0,
                 1, 0, 0, 0, 0, 1, 0, 1, 0x52,
                 0, 0, 0xffffffff, 0xffffffff, 0]
        # The header size is derived here so accidental edits fail the vector gate.
        data = struct.pack('<' + 'I' * len(words), *words)
        assert len(data) == 132
        image = work / 'minimal.zx'
        image.write_bytes(data)
        run(consumer, image, 'valid')
        run('build/ziran-compile', 'inspect', image, '--graph')
        cases = {'magic': (0, b'ZX00'), 'revision': (4, struct.pack('<I', 99)),
                 'features': (12, struct.pack('<I', 1)),
                 'length': (8, struct.pack('<I', 136)),
                 'initializer': (60, struct.pack('<I', 99)),
                 'instruction': (108, bytes.fromhex('5200ffff'))}
        for name, (offset, replacement) in cases.items():
            bad = work / (name + '.zx')
            bad.write_bytes(data[:offset] + replacement + data[offset + 4:])
            run(consumer, bad, 'invalid')
            result = subprocess.run(['build/ziran-compile', 'inspect', str(bad)],
                                    cwd=ROOT, capture_output=True)
            assert result.returncode != 0, name
        sources = {
            'ts': 'export function probe(): number { let n = 1; for (let i = 0; i < 7; i++) n += 6; return n; }',
            'c': '#include <assert.h>\nint main(void) { int n = 1; for (int i = 0; i < 7; ++i) n += 6; assert(n == 43); return 0; }\n',
        }
        for language, text in sources.items():
            source = work / ('program.' + language)
            source.write_text(text)
            image = work / (language + '.zx')
            run('build/ziran-compile', 'build', source, '-o', image)
            run(consumer, image, 'valid', *(['probe'] if language == 'ts' else []))
            run('build/ziran-compile', 'inspect', image, '--graph')
            if language == 'c':
                run('build/zx-core', image)
        print(run('node', '--experimental-transform-types',
                  'tests/zx-image/portable.ts', work / 'ts.zx', work / 'c.zx').strip())
        print('PASS ZX01: vector, six malformed images, TS/C99 bodies, eager/resident ownership; standalone archive, inspector and core runner')


if __name__ == '__main__':
    main()
