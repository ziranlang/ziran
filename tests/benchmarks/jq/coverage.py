"""Measure native filter.ts against upstream jq test records and stock jq."""
import argparse
from collections import Counter
from decimal import Decimal
import json
import os
from pathlib import Path
import subprocess
import tempfile

from run import build


REJECTIONS = {
    'expected a path', 'empty key', 'invalid key', 'unsupported stage',
    'expected object', 'expected array', 'expected number',
}


def records(path):
    with path.open(encoding='utf-8') as source:
        lines = enumerate(source, 1)
        for line, text in lines:
            query = text.strip()
            if not query or query.startswith('#'):
                continue
            block = []
            for _, text in lines:
                if not text.strip() or text.lstrip().startswith('#'):
                    break
                block.append(text.rstrip('\n'))
            if query in ('%%FAIL', '%%FAIL IGNORE MSG'):
                if len(block) != 2:
                    raise ValueError(f'{path}:{line} malformed compile-error case')
                yield line, block[0], None, []
            elif not block:
                raise ValueError(f'{path}:{line} missing input')
            else:
                yield line, query, block[0], block[1:]


def invalid_number(value):
    raise ValueError(value)


def number(text):
    # JSON has one number type. Keep exact decimals and prevent True == 1.
    return ('number', Decimal(text))


def values(lines):
    return [json.loads(line, parse_int=number, parse_float=number,
                       parse_constant=invalid_number) for line in lines]


def compare(binary, mode, path, query, data, expected):
    if data is None:
        return 'unsupported', 'compile diagnostic'
    path.write_text(data + '\n', encoding='utf-8')
    result = subprocess.run([binary, mode, query, path], capture_output=True, timeout=5)
    if result.returncode:
        error = result.stderr.decode(errors='replace').partition('\n')[0]
        if result.returncode == 1 and error.removeprefix('ziran: Error: ') in REJECTIONS:
            return 'unsupported', error
        if result.returncode != 1 or not error.startswith('ziran: Error: jq: '):
            return 'fail', f'exit {result.returncode} {error}'
    reference = subprocess.run(['jq', '-c', query, path], capture_output=True, timeout=5)
    # Some fixtures emit a prefix and then deliberately raise a runtime error.
    # Require both the complete prefix and the same diagnostic payload.
    if result.returncode:
        diagnostic = reference.stderr.decode(errors='replace').rstrip('\n')
        if (reference.returncode != 5 or not diagnostic.startswith('jq: error (at ')
                or diagnostic.partition('): ')[2] != error.removeprefix('ziran: Error: jq: ')):
            return 'fail', f'unexpected native error {error}, jq {diagnostic[:120]}'
    elif reference.returncode:
        return 'fail', f'jq exit {reference.returncode} {reference.stderr[:120]!r}'
    actual = values(result.stdout.splitlines())
    if actual != values(reference.stdout.splitlines()) or actual != values(expected):
        return 'fail', f'native {result.stdout[:120]!r} jq {reference.stdout[:120]!r} fixture {str(expected)[:120]}'
    return 'pass', ''


def report(name, counts):
    print(f'{name} pass={counts["pass"]} fail={counts["fail"]} '
          f'unsupported={counts["unsupported"]} total={sum(counts.values())}')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('files', nargs='+', type=Path)
    parser.add_argument('--mode', choices=['fused', 'materialized'], default='fused')
    parser.add_argument('--verbose', action='store_true')
    args = parser.parse_args()
    # Upstream date fixtures use the C locale for month and weekday names.
    os.environ["LC_ALL"] = "C"
    print(subprocess.check_output(['jq', '--version'], text=True).strip(), args.mode)
    total = Counter()
    with tempfile.TemporaryDirectory() as directory:
        binary = Path(directory) / 'filter'
        path = Path(directory) / 'input.json'
        build(binary, 0)
        for file in args.files:
            counts = Counter()
            for line, query, data, expected in records(file):
                try:
                    status, detail = compare(binary, args.mode, path, query, data, expected)
                except (ValueError, subprocess.TimeoutExpired) as error:
                    status, detail = 'fail', str(error)
                counts[status] += 1
                if args.verbose or status == 'fail':
                    print(f'{file.name}:{line} {status} {query[:100]!r} {detail[:400]}')
            if not counts:
                parser.error(f'{file} has no records')
            report(file.name, counts)
            total.update(counts)
    report('TOTAL', total)
    return int(bool(total['fail']))


if __name__ == '__main__':
    raise SystemExit(main())
