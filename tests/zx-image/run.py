#!/usr/bin/env python3
"""Current ZX01 conformance through the standalone archive and SDK readers."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
from ssa_fixtures import block, image as ssa_image, op
from wire_framing import (FUNCTION, FUNCTION_SIZE, RETURN, inspect_graph,
                          reference_mutations, reference_vector)

ROOT = Path(__file__).resolve().parents[2]
COMPILER = ROOT / 'build/ziran-compile'
# These run one after another, and one that fails hides none of the others. The web
# header gate and its linked-header host cache use the same feature word.
PROGRAMS = ('tests/zx-image/web-contract.ts',
            'tests/zx-image/wasm_writer.mjs',
            'tests/zx-image/typed_wasm.mjs',
            'tests/zx-image/web_methods.ts',
            'tests/zx-image/web_inputs.ts',
            'tests/zx-image/web_publish.py',
            'tests/zx-image/web_host_cache.ts',
            'tests/zx-image/web_wasm_cache.ts',
            'tests/zx-image/web_input.py',
            'tests/zx-image/lua_coroutine_web.py',
            'tests/zx-image/web_programs.py',
            'tests/zx-image/web_page_scripts.py',
            'tests/zx-image/view_hosts.py',
            'tests/zx-image/view_limit.py')


def run(*args):
    result = subprocess.run([str(arg) for arg in args], cwd=ROOT,
                            capture_output=True, text=True, timeout=1200)
    if result.returncode:
        raise RuntimeError(f'{args}: {result.stdout[-4000:]}{result.stderr[-4000:]}')
    return result.stdout


def main():
    run('make', '-j1', 'runner-portable', 'runner-core', 'build/ziran-compile',
        'build/zx-reader.wasm')
    run('make', '-j1', '-C', 'spec/zx-spec', 'build/zx01-check')
    print(run('python3', '-B', 'tests/compiler/promise_descriptors.py').strip())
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
        guest_image = work / 'lua-guest.zx'
        run(COMPILER, 'encode', 'tests/zx-image/lua-guest.lua', '-o', guest_image)
        run(os.environ.get('CC', 'cc'), '-std=gnu11', '-Isrc',
            'tests/zx-image/lua-guest.c', 'src/zx/context.c',
            'build/libzx.a', '-lm', '-o', guest)
        run(consumer, guest_image, 'providers')
        print(run(guest, guest_image).strip())
        # The published reference library, read from docs/zx/image.md.
        image = work / 'minimal.zx'
        image.write_bytes(reference_vector())
        run(consumer, image, 'valid')
        [function] = inspect_graph(COMPILER, image)['functions']
        assert (function['offset'], function['size']) == (FUNCTION, FUNCTION_SIZE), function
        assert function['blocks'] == [{'parameters': [], 'instructions': [
            {'offset': RETURN, 'size': 2, 'opcode': 82, 'op': 'return',
             'type': 'void', 'operands': []}]}], function
        # The documented (i32, i32) -> i32 block: `0c 82 01 00`, `52 40 02`, one pad byte.
        add = work / 'add.zx'
        add.write_bytes(ssa_image([block([4, 4], op(12, 4, 0, 1), op(82, 0, 2))], [4, 4]))
        run(consumer, add, 'valid')
        instructions = inspect_graph(COMPILER, add)['functions'][1]['blocks'][0]['instructions']
        assert [(i['op'], i['size'], i['operands'], i.get('result')) for i in instructions] == [
            ('add', 4, [0, 1], 2), ('return', 3, [2], None)], instructions
        assert add.read_bytes()[instructions[0]['offset']:][:8] == bytes.fromhex('0c820100 52400200')
        malformed = list(reference_mutations(image.read_bytes()))
        for name, data in malformed:
            bad = work / (name + '.zx')
            bad.write_bytes(data)
            run(consumer, bad, 'invalid')
            result = subprocess.run([COMPILER, 'inspect', bad],
                                    cwd=ROOT, capture_output=True, text=True)
            assert result.returncode != 0, name
        sources = {
            'ts': 'export function probe(): number { let n = 1; for (let i = 0; i < 7; i++) n += 6; return n; }',
            'c': '#include <assert.h>\nint main(void) { int n = 1; for (int i = 0; i < 7; ++i) n += 6; assert(n == 43); return 0; }\n',
        }
        for language, text in sources.items():
            source = work / ('program.' + language)
            source.write_text(text)
            image = work / (language + '.zx')
            run(COMPILER, 'build', source, '-o', image)
            run(consumer, image, 'valid', *(['probe'] if language == 'ts' else []))
            inspect_graph(COMPILER, image)
            if language == 'c':
                run('build/zx-core', image)
        print(run('node', '--experimental-transform-types',
                  'tests/zx-image/portable.ts', work / 'ts.zx', work / 'c.zx').strip())
        print(f'PASS ZX01: reference vector and add block, {len(malformed)} malformed images '
              'rejected by runtime and inspector, inspector byte spans, TS/C99 bodies, '
              'eager/resident ownership; standalone archive, inspector and core runner')

    failures = []
    for program in PROGRAMS:
        runner = ('node', '--experimental-transform-types') if program.endswith(('.ts', '.mjs')) else (sys.executable,)
        try:
            print(run(*runner, program).strip(), flush=True)
        except (RuntimeError, subprocess.TimeoutExpired) as error:
            failures.append(program)
            print(f'FAIL {program}\n{error}', file=sys.stderr, flush=True)
    if failures:
        raise SystemExit(f'FAIL {len(failures)} of {len(PROGRAMS)}: ' + ', '.join(failures))


if __name__ == '__main__':
    main()
