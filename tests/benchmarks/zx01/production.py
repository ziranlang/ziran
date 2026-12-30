"""Measure shipped ZX01 images through the production inspector."""

import argparse
import gzip
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import sys
import zlib

ROOT = Path(__file__).resolve().parents[3]
REPORT = ROOT / 'tests/benchmarks/suites/zx01-production.json'
EXAMPLES = ('spec/zx-spec/examples/library.zx', 'website/site/assets/hello.zx', 'website/site/assets/guest.zx')
APPS = ('explorer', 'kanban', 'terminal', 'workbook')
FUNCTION_FIELDS = 20  # module, name, signature, captures and block count


def uleb_size(value):
    return max(1, (value.bit_length() + 6) // 7)

# The SDK wire suite owns the span check: function and instruction records
# must tile the bytes exactly, with only zero block padding between them.
sys.path.insert(0, str(ROOT / 'tests/zx-image'))
from wire_framing import inspect_graph  # noqa: E402


def measure(compiler, path):
    data = path.read_bytes()
    magic, revision, size, features = struct.unpack_from('<4sIII', data)
    # Parents and Lines are optional tables in both compact revisions.
    if magic != b'ZX01' or revision not in (1, 2) or size != len(data) or features & ~(16 | 32) != 7:
        raise ValueError(f'{path}: not a current ZX01 image')
    graph = inspect_graph(compiler, path)
    counts = dict(bytes=len(data), gzip_9=len(gzip.compress(data, 9, mtime=0)),
                  functions=len(graph['functions']), function_bytes=0, length_words=0,
                  function_fields=0, block_fields=0, instructions=0, instruction_bytes=0,
                  header_bytes=0, count_bytes=0, operand_bytes=0, operands=0,
                  block_padding=0, width_1=0, width_2=0, width_4=0, distance_pairs=0,
                  add_i32=0, add_4_bytes=0, add_6_bytes=0, add_10_bytes=0)
    for function in graph['functions']:
        counts['function_bytes'] += function['size']
        counts['length_words'] += 4
        counts['function_fields'] += FUNCTION_FIELDS
        for block in function['blocks']:
            # Feature 7: canonical ULEB32 counts and one byte per register type.
            counts['block_fields'] += (uleb_size(len(block['parameters'])) +
                                       len(block['parameters']) +
                                       uleb_size(len(block['instructions'])))
            end = None
            for item in block['instructions']:
                at, span = item['offset'], item['size']
                header = data[at] | data[at + 1] << 8
                width = 1 << (header >> 12 & 3)
                prefix = 2
                if header >> 14 == 3:
                    while data[at + prefix] & 128:
                        prefix += 1
                    prefix += 1
                operands = len(item['operands'])
                if span - prefix != operands * width:
                    raise ValueError(f'{path}: operand span differs at byte {at}')
                counts['instructions'] += 1
                counts['instruction_bytes'] += span
                counts['header_bytes'] += 2
                counts['count_bytes'] += prefix - 2
                counts['operand_bytes'] += span - prefix
                counts['operands'] += operands
                counts[f'width_{width}'] += 1
                if 12 <= item['opcode'] <= 26:
                    counts['distance_pairs'] += 1
                if item['op'] == 'add' and item['type'] == 'i32':
                    counts['add_i32'] += 1
                    counts[f'add_{span}_bytes'] += 1
                end = at + span
            counts['block_padding'] += -end % 4
    fields = (counts['length_words'] + counts['function_fields'] + counts['block_fields'] +
              counts['instruction_bytes'] + counts['block_padding'])
    if fields != counts['function_bytes']:
        raise ValueError(f'{path}: function accounting differs by {counts["function_bytes"] - fields}')
    return hashlib.sha256(data).hexdigest(), counts


def group(compiler, paths):
    totals, inputs, images = {}, {}, {}
    for path in paths:
        digest, counts = measure(compiler, path)
        name = path.relative_to(ROOT).as_posix()
        inputs[name] = digest
        images[name] = counts
        for key, value in counts.items():
            totals[key] = totals.get(key, 0) + value
    return {'inputs': inputs, 'images': images, 'totals': totals}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--compiler', type=Path, default=ROOT / 'build/ziran-compile')
    parser.add_argument('--json', action='store_true', help='Print a new measurement without comparison')
    args = parser.parse_args()
    compiler = args.compiler.resolve()
    if not compiler.is_file():
        parser.error(f'Build the SDK compiler first. Missing {compiler}')
    groups = {
        'examples': [ROOT / name for name in EXAMPLES],
        'applications': [ROOT / f'../../kryon/website/live/{app}/index-web.zx' for app in APPS],
    }
    result = {'zlib': zlib.ZLIB_RUNTIME_VERSION,
              'sdk': subprocess.check_output(['git', '-C', ROOT, 'rev-parse', 'HEAD'], text=True).strip(),
              'repositories': {name: subprocess.check_output(
                  ['git', '-C', ROOT / name, 'rev-parse', 'HEAD'], text=True).strip()
                  for name in ('src/compiler', 'zx-runtime', 'spec/zx-spec', 'website', '../../kryon/website')},
              'compiler_sha256': hashlib.sha256(compiler.read_bytes()).hexdigest()}
    result.update({name: group(compiler, paths) for name, paths in groups.items()})
    if args.json:
        print(json.dumps(result, indent=2))
        return
    saved = json.loads(REPORT.read_bytes())
    for name in ('zlib', *groups):
        actual = result[name]
        if actual != saved[name]:
            raise SystemExit(f'{name}: inputs or measured totals changed. Inspect --json output.')
    for name in groups:
        print(f'{name}: {len(result[name]["inputs"])} images matched', result[name]['totals'])


if __name__ == '__main__':
    main()
