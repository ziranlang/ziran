#!/usr/bin/env python3
"""Exercise the wire-only C99 consumer; no runtime archive is linked into it."""
import ast
import json
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile
from descriptor_fixtures import check as check_descriptors
from ssa_fixtures import check as check_ssa, words
from capability_fixtures import check as check_capabilities
from memory_operand_fixtures import check as check_memory_operands
from signature_fixtures import check as check_signatures, image as reference_library
from intrinsic_fixtures import check as check_intrinsics
from metadata_fixtures import fixtures as metadata_fixtures

ROOT = Path(__file__).resolve().parents[2]
NONE = 0xffffffff

# Reference library offsets named by docs/zx/image.md. Each reader reports
# them independently; the callers compare before mutating these bytes.
TEXT_PADDING = 25  # after the one ASCII unit of module name `m`
INITIALIZER = 60  # second word of the module record at byte 56
FUNCTION = 80  # function byte length, excluding itself
FUNCTION_SIZE = 28  # length word plus the 24 bytes it counts
RETURN = 106  # after the two-byte block prefix, with no block padding

# A compact instruction header is one little-endian u16: opcode bits 0..6,
# result type bits 7..11, width code bits 12..13, count code bits 14..15.
TYPE_BITS = 31 << 7
WIDTH_AND_COUNT_BITS = 15 << 12


def run(*args, env=None):
    result = subprocess.run([str(arg) for arg in args], cwd=ROOT, env=env,
                            capture_output=True, text=True, timeout=300)
    if result.returncode:
        raise RuntimeError(f'{args}: {result.stdout[-2000:]}{result.stderr[-2000:]}')
    return result.stdout


def reference_vector():
    """Return the specification's reference library after checking its sources agree."""
    spec = (ROOT / 'docs/zx/image.md').read_text().split('## Reference vector', 1)[1]
    vector = bytes.fromhex(re.search(r'```hex\n(.*?)```', spec, re.S)[1])
    assert vector == reference_library(), 'reference vector differs from independent producer'
    assert vector == (ROOT / 'spec/zx-spec/examples/library.zx').read_bytes()
    assert struct.unpack_from('<4I', vector) == (0x3130585a, 1, len(vector), 7)
    assert vector[RETURN:RETURN + 2] == bytes.fromhex('5200')
    return vector


def reference_mutations(reference):
    """Yield every malformed reference library that all readers must reject."""
    cases = {
        'magic': (0, b'ZX00'),
        'revision': (4, words(99)),
        'size': (8, words(len(reference) + 4)),
        'features-0': (12, words(0)),
        'features-1': (12, words(1)),
        'features-2': (12, words(2)),
        'features-3': (12, words(3)),
        'features-4': (12, words(4)),
        'features-5': (12, words(5)),
        'features-6': (12, words(6)),
        'features-8': (12, words(8)),
        'text-count-overflow': (16, words(NONE)),
        'text-size-overflow': (20, words(NONE)),
        'text-padding': (TEXT_PADDING, b'\x01'),
        'initializer': (INITIALIZER, words(99)),
        'unknown-op': (RETURN, b'\x7f'),
        'unknown-type': (RETURN + 1, b'\x0f'),
        'block-padding-2': (RETURN + 2, b'\x01'),
        'block-padding-3': (RETURN + 3, b'\x01'),
    }
    for size in (0, 20, 23, 25, 28, 32, 56, 0xfffffffc):
        cases[f'function-length-{size}'] = (FUNCTION, words(size))
    # Replace the whole instruction area while keeping both outer lengths. The
    # resource count after it must never supply missing count or operand bytes.
    for name, raw in (('width-code-3', '5230'), ('empty-width-2', '5210'),
                      ('empty-width-4', '5220'), ('count-truncated', '52c0'),
                      ('operand-truncated', '5260')):
        cases[name] = (RETURN, bytes.fromhex(raw))
    for name, (offset, replacement) in cases.items():
        yield name, reference[:offset] + replacement + reference[offset + len(replacement):]
    for size in range(len(reference)):
        data = bytearray(reference[:size])
        if size >= 12:
            struct.pack_into('<I', data, 8, size)
        yield f'truncated-{size}', bytes(data)
    trailing = bytearray(reference + b'\0\0\0\0')
    struct.pack_into('<I', trailing, 8, len(trailing))
    yield 'trailing', bytes(trailing)


def inspect_graph(compiler, image, env=None):
    """Return the production inspector's graph after checking its byte spans.

    Function spans include their length word and tile the function table.
    Instruction spans tile each block, followed by zero to three zero bytes.
    """
    data = image.read_bytes()
    graph = json.loads(run(compiler, 'inspect', image, '--graph', env=env))['graph']
    functions = graph['functions']
    for function, following in zip(functions, functions[1:]):
        assert function['offset'] + function['size'] == following['offset'], following
    for function in functions:
        start, size = function['offset'], function['size']
        assert size % 4 == 0 and struct.unpack_from('<I', data, start)[0] == size - 4, function
        at = start + 24  # length, module, name, signature, captures, block count
        def unsigned():
            nonlocal at
            value = 0
            for shift in range(0, 35, 7):
                byte = data[at]
                at += 1
                assert shift < 28 or byte <= 15
                value |= (byte & 127) << shift
                if byte < 128:
                    assert not shift or byte
                    return value
            raise AssertionError('invalid block count')

        for block in function['blocks']:
            parameters = unsigned()
            assert parameters == len(block['parameters'])
            at += parameters  # one byte per existing type ID
            assert unsigned() == len(block['instructions'])
            for item in block['instructions']:
                assert item['offset'] == at and item['size'] >= 2, (at, item)
                header = int.from_bytes(data[at:at + 2], 'little')
                assert header & 127 == item['opcode'], item
                at += item['size']
            padding = -at % 4
            assert data[at:at + padding] == bytes(padding), (function['name'], at)
            at += padding
        assert at == start + size, function
    return graph


def graph_instructions(graph):
    """Map each instruction start to the production inspector's view of it."""
    return {item['offset']: item
            for function in graph['functions']
            for block in function['blocks']
            for item in block['instructions']}


def operand_position(data, offset, index):
    """Return the byte position and shared width of one stored operand."""
    header = int.from_bytes(data[offset:offset + 2], 'little')
    width = 1 << (header >> 12 & 3)
    position = offset + 2
    if header >> 14 == 3:
        # Skip the shortest unsigned LEB128 count of three or more operands.
        while data[position] & 128:
            position += 1
        position += 1
    return position + index * width, width


def operand_mutations(data, offset):
    """Selector, result and count mutations made inside one compact instruction."""
    header = int.from_bytes(data[offset:offset + 2], 'little')
    selector, width = operand_position(data, offset, 0)
    return {
        'selector': (selector, b'\xff' * width),
        'result': (offset, (header & ~TYPE_BITS | 1 << 7).to_bytes(2, 'little')),
        'count': (offset, (header & ~WIDTH_AND_COUNT_BITS).to_bytes(2, 'little')),
    }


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
            '-Isrc/zx', 'tests/zx-image/wire-framing.c', '-o', executable, env=env)
        oracle = work / 'ssa-oracle'
        run(cc, '-std=c99', '-pedantic-errors', '-O1', '-g', '-Wall', '-Wextra', '-Werror',
            '-fsanitize=address,undefined', '-fno-omit-frame-pointer', '-fno-pie', '-no-pie',
            '-Isrc/zx', 'tests/zx-image/ssa.c', '-o', oracle, env=env)
        run(oracle, env=env)
        # This consumer has no libzx, compiler, context or host-provider linkage.
        undefined = run('nm', '-u', executable, env=env)
        assert not re.search(r'\b(?:zx_|ziran_)\w+', undefined)
        compiler = ROOT / 'build/ziran-compile'
        descriptor_cases = check_descriptors(executable, work, production=compiler)
        ssa_cases = check_ssa(executable, work, production=compiler)
        capability_cases = check_capabilities(executable, work, production=compiler)
        memory_operand_cases = check_memory_operands(executable, work, production=compiler)
        signature_cases = check_signatures(executable, work, production=compiler)
        intrinsic_cases = check_intrinsics(executable, work, production=compiler)
        metadata_cases = 0
        metadata_records = []
        for name, valid, data in metadata_fixtures():
            saved = work / f'metadata-{metadata_cases}.zx'
            saved.write_bytes(data)
            for reader in ([executable, saved], [compiler, 'inspect', saved, '--graph']):
                result = subprocess.run(reader, cwd=ROOT, env=env,
                                        capture_output=True, text=True, timeout=30)
                assert result.returncode == (0 if valid else 1), (name, reader, result.stderr)
                assert 'Sanitizer' not in result.stderr, (name, result.stderr)
            record = {'name': name, 'valid': valid, 'file': str(saved)}
            if valid and name.startswith('text-'):
                # The fixture's name retains the original Python string literal,
                # independent of its wire encoder and all production readers.
                record['text'] = ast.literal_eval(name[5:])
            metadata_records.append(record)
            metadata_cases += 1
        metadata_manifest = work / 'metadata.json'
        metadata_manifest.write_text(json.dumps(metadata_records))
        print(run('node', '--experimental-transform-types',
                  'tests/zx-image/metadata.ts', metadata_manifest, env=env).strip())
        reference = reference_vector()
        image = work / 'reference.zx'
        image.write_bytes(reference)
        layout = json.loads(run(executable, image, env=env))
        assert layout['modules'] == layout['functions'] == layout['instructions'] == 1
        assert (layout['padding'], layout['instruction']) == (TEXT_PADDING, RETURN), layout
        malformed = list(reference_mutations(reference))
        for name, data in malformed:
            bad = work / ('reference-' + name + '.zx')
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
            # Both readers count the same compact records.
            graph = inspect_graph(compiler, saved, env)
            assert len(graph_instructions(graph)) == observed['instructions']
        # Current C99 heap/typed-memory output is checked by both readers.
        memory = work / 'memory.zx'
        run('build/ziran-compile', 'build', 'tests/zx-image/wire-memory.c',
            '-o', memory, env=env)
        memory_layout = json.loads(run(executable, memory, env=env))
        inspected = graph_instructions(inspect_graph(compiler, memory, env))
        run('build/zx-core', memory, env=env)
        memory_data = memory.read_bytes()
        memory_cases = 0
        for operation in ('load', 'store', 'memory'):
            offset = memory_layout[operation]
            assert offset > 0, memory_layout
            # The inspector reports the same start and logical selector.
            item = inspected[offset]
            assert item['op'] == operation, item
            header = int.from_bytes(memory_data[offset:offset + 2], 'little')
            assert item['opcode'] == header & 127 and len(item['operands']) >= 1, item
            for name, (at, replacement) in operand_mutations(memory_data, offset).items():
                assert at + len(replacement) <= offset + item['size'], (operation, name, item)
                bad = work / (operation + '-' + name + '.zx')
                bad.write_bytes(memory_data[:at] + replacement + memory_data[at + len(replacement):])
                for reader in ([executable, bad], ['build/ziran-compile', 'inspect', bad]):
                    result = subprocess.run(reader, cwd=ROOT, env=env,
                                            capture_output=True, text=True, timeout=10)
                    assert result.returncode != 0, (operation, name, reader)
                    assert 'Sanitizer' not in result.stderr, result.stderr
                memory_cases += 1
        # Execute exactly the same saved memory body on the TypeScript consumer.
        runner = work / 'memory.mjs'
        runner.write_text('import fs from "node:fs";\n'
                          'import {decode} from ' + json.dumps((ROOT / 'src/zx/format.ts').as_uri()) + ';\n'
                          'import {installReader} from ' + json.dumps((ROOT / 'src/zx/reader.ts').as_uri()) + ';\n'
                          'import {Runtime} from ' + json.dumps((ROOT / 'src/platform/web/runtime.ts').as_uri()) + ';\n'
                          'installReader(fs.readFileSync(' + json.dumps(str(ROOT / 'build/zx-reader.wasm')) + '));\n'
                          'await new Runtime(decode(fs.readFileSync(process.argv[2]))).start();\n')
        run('node', '--experimental-transform-types', runner, memory, env=env)
        # Include closure is evidence for the remaining split, not a runtime link.
        dependencies = run(ROOT / 'tests/standalone-cc', '-std=c99', '-Isrc/zx', '-MM',
                           'tests/zx-image/wire-framing.c', env=env)
        assert 'src/zx/wire.h' in dependencies
        assert 'src/zx/descriptors.h' in dependencies
        assert 'src/zx/ssa.h' in dependencies
        assert 'src/zx/capabilities.h' in dependencies
        for forbidden in ('image.h', 'ops01.h', 'opcodes.h', 'guard_ids.h',
                          'instructions.def', 'runtime.h'):
            assert 'src/zx/' + forbidden not in dependencies, dependencies
    print(f'PASS independent C99 compact wire framing: documented vector, {descriptor_cases} descriptor fixtures, {ssa_cases} SSA fixtures, {capability_cases} capability fixtures, {memory_operand_cases} memory operand fixtures, {signature_cases} signature fixtures, {intrinsic_cases} intrinsic fixtures, {metadata_cases} metadata fixtures, {len(malformed)} malformed frames, {memory_cases} malformed memory shapes, saved C99/TS + core/TypeScript memory execution; ASan/UBSan; no runtime/compiler linkage')


if __name__ == '__main__':
    main()
