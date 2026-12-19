#!/usr/bin/env python3
"""Exercise the wire-only C99 consumer; no runtime archive is linked into it."""
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def run(*args, env=None):
    result = subprocess.run([str(arg) for arg in args], cwd=ROOT, env=env,
                            capture_output=True, text=True, timeout=300)
    if result.returncode:
        raise RuntimeError(f'{args}: {result.stdout[-2000:]}{result.stderr[-2000:]}')
    return result.stdout


def main():
    cache = Path(os.environ.get('XDG_CACHE_HOME', Path.home() / '.cache')) / 'ziran/tests'
    cache.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='wire-framing-', dir=cache) as directory:
        work = Path(directory)
        env = dict(os.environ, TMPDIR=str(work), ZIRAN_ROOT=str(ROOT))
        executable = work / 'wire-framing'
        cc = os.environ.get('CC', 'cc')
        run(cc, '-std=c99', '-pedantic-errors', '-O1', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer', '-fno-pie', '-no-pie',
            '-Isrc', 'tests/zx-image/wire-framing.c', '-o', executable, env=env)
        # This consumer has no libzx, compiler, context or host-provider linkage.
        undefined = run('nm', '-u', executable, env=env)
        assert not re.search(r'\b(?:zx_|ziran_)\w+', undefined)
        spec = (ROOT / 'docs/zx/image.md').read_text().split('## Reference vector', 1)[1]
        reference = bytes.fromhex(re.search(r'```hex\n(.*?)```', spec, re.S)[1])
        image = work / 'reference.zx'
        image.write_bytes(reference)
        layout = json.loads(run(executable, image, env=env))
        assert layout['modules'] == layout['functions'] == layout['instructions'] == 1
        assert layout['padding'] and layout['instruction']
        cases = {
            'magic': (0, b'ZX00'), 'revision': (4, struct.pack('<I', 99)),
            'size': (8, struct.pack('<I', len(reference) + 4)),
            'features': (12, struct.pack('<I', 1)),
            'text-count-overflow': (16, struct.pack('<I', 0xffffffff)),
            'text-size-overflow': (20, struct.pack('<I', 0xffffffff)),
            'padding': (layout['padding'], b'\x01'),
            'unknown-op': (layout['instruction'], b'\xff'),
            'unknown-type': (layout['instruction'] + 1, b'\xff'),
            'extended-count': (layout['instruction'] + 2, b'\xff\xff'),
            'operand-span': (layout['instruction'] + 2, b'\xfe\xff'),
        }
        malformed = []
        for name, (offset, replacement) in cases.items():
            malformed.append((name, reference[:offset] + replacement + reference[offset + len(replacement):]))
        for size in range(len(reference)):
            data = bytearray(reference[:size])
            if size >= 12:
                struct.pack_into('<I', data, 8, size)
            malformed.append((f'truncated-{size}', data))
        trailing = bytearray(reference + b'\0\0\0\0')
        struct.pack_into('<I', trailing, 8, len(trailing))
        malformed.append(('trailing', trailing))
        for name, data in malformed:
            bad = work / (name + '.zx')
            bad.write_bytes(data)
            result = subprocess.run([executable, bad], cwd=ROOT, env=env,
                                    capture_output=True, text=True, timeout=10)
            assert result.returncode == 1, (name, result.returncode, result.stderr)
            assert result.stderr.startswith('invalid wire framing at byte '), (name, result.stderr)
        # Actual current encoder outputs, including descriptors, calls and loops.
        sources = {
            'c': '#include <assert.h>\nint main(void){int n=1;for(int i=0;i<7;i++)n+=6;assert(n==43);return 0;}\n',
            'ts': 'export function probe(n: number): number { let total=1; for(let i=0;i<n;i++) total+=6; return total; }\n',
        }
        for language, text in sources.items():
            source = work / ('program.' + language)
            source.write_text(text)
            saved = work / (language + '.zx')
            run('build/ziran-compile', 'build', source, '-o', saved, env=env)
            observed = json.loads(run(executable, saved, env=env))
            assert observed['functions'] > 0 and observed['instructions'] > 1
            run('build/ziran-compile', 'inspect', saved, env=env)
        # Include closure is evidence for the remaining split, not a runtime link.
        dependencies = run(cc, '-std=c99', '-Isrc', '-MM', 'tests/zx-image/wire-framing.c', env=env)
        assert 'src/zx/wire.h' in dependencies
        for forbidden in ('image.h', 'ops01.h', 'opcodes.h', 'guard_ids.h',
                          'instructions.def', 'runtime.h'):
            assert 'src/zx/' + forbidden not in dependencies, dependencies
    print(f'PASS independent C99 wire framing: documented vector, {len(malformed)} malformed images, saved C99/TS; ASan/UBSan; no runtime/compiler linkage')


if __name__ == '__main__':
    main()
