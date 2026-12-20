"""Count ZX01 instruction bytes using validated offsets from the SDK inspector."""

import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess

ROOT = Path(__file__).resolve().parents[3]
REPORT = ROOT / 'tests/benchmarks/suites/zx01-instruction-size.json'
EXAMPLES = ('spec/zx-spec/examples/library.zx', 'site/assets/hello.zx', 'site/assets/guest.zx')
APPS = ('explorer', 'kanban', 'terminal', 'workbook')


def leb_size(word):
    return max(1, (word.bit_length() + 6) // 7)


def aligned(size):
    return (size + 3) & ~3


def measure(compiler, path):
    # Validate the complete image before using its function offsets. Never run it.
    result = subprocess.run([compiler, 'inspect', path, '--details'], stdout=subprocess.PIPE)
    if result.returncode:
        raise SystemExit(f'Inspection failed for {path}')
    detail = json.loads(result.stdout)
    data = path.read_bytes()
    digest = hashlib.sha256(data).hexdigest()
    if detail['format'] != 'ZX01' or detail['sha256'] != digest:
        raise ValueError(f'{path}: image changed after inspection')

    original = headers = operands = small8 = small16 = adds = instructions = 0
    add_widths = {4: 0, 6: 0, 10: 0}
    # All three proposals add one u32 body length per function for skipping.
    width = variable = short = 4 * detail['functions']
    for function in detail['functionTable']:
        size = function['size']
        words = struct.unpack_from(f'<{size // 4}I', data, function['offset'])
        # module, name, signature, captures, number of blocks
        pos = 5
        for _ in range(words[4]):
            pos += 1 + words[pos]  # Block parameters retain their current encoding.
            count = words[pos]
            pos += 1
            start = pos
            instructions += count
            block_width = block_variable = block_short = 0
            for _ in range(count):
                header = words[pos]
                pos += 1
                op, kind, n = header & 255, (header >> 8) & 255, header >> 16
                if op >= 128 or kind >= 32:
                    raise ValueError(f'{path}: opcode or type exceeds the short model')
                header_size = 4
                if n == 0xffff:
                    n = words[pos]
                    pos += 1
                    header_size += 4
                args = words[pos:pos + n]
                pos += n
                largest = max(args, default=0)
                step = 1 if largest < 256 else 2 if largest < 65536 else 4
                operands += n
                headers += header_size
                small8 += sum(value < 256 for value in args)
                small16 += sum(value < 65536 for value in args)
                if op == 12 and kind == 4:  # add.i32 in the ZX01 wire table
                    if n != 2:
                        raise ValueError(f'{path}: invalid add.i32 arity')
                    adds += 1
                    add_widths[2 + n * step] += 1
                block_width += 4 + (4 if n >= 0x3fff else 0) + n * step
                block_variable += header_size + sum(map(leb_size, args))
                block_short += 2 + (leb_size(n) if n >= 3 else 0) + n * step
            original += 4 * (pos - start)
            width += aligned(block_width)
            variable += aligned(block_variable)
            short += aligned(block_short)
        if pos * 4 != size:
            raise ValueError(f'{path}: function boundary mismatch at {function["offset"]}')
    if original != headers + 4 * operands:
        raise ValueError(f'{path}: instruction accounting mismatch')
    other = len(data) - original
    return digest, dict(bytes=len(data), instructions=instructions, header_bytes=headers,
                        operands=operands, below_256=small8, below_65536=small16,
                        add_i32=adds, add_4_bytes=add_widths[4], add_6_bytes=add_widths[6],
                        add_10_bytes=add_widths[10], common_width=other + width,
                        unsigned_leb128=other + variable, short_header=other + short)


def group(compiler, paths):
    totals = {}
    inputs = {}
    for path in paths:
        digest, counts = measure(compiler, path)
        inputs[path.relative_to(ROOT).as_posix()] = digest
        for key, value in counts.items():
            totals[key] = totals.get(key, 0) + value
    return {'inputs': inputs, 'totals': totals}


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
        'applications': [ROOT / f'site-kryon/live/{app}/index-web.zx' for app in APPS],
    }
    result = {name: group(compiler, paths) for name, paths in groups.items()}
    if args.json:
        print(json.dumps(result, indent=2))
        return
    saved = json.loads(REPORT.read_bytes())
    for name, actual in result.items():
        if actual != saved[name]:
            raise SystemExit(f'{name}: inputs or measured totals changed. Inspect --json output.')
        print(f'{name}: {len(actual["inputs"])} images matched', actual['totals'])


if __name__ == '__main__':
    main()
