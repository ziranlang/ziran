#!/usr/bin/env python3
"""Check native filter parity on Kova's pinned kjq inventory."""
import argparse
from collections import Counter
import gzip
import hashlib
import json
from pathlib import Path
from statistics import median
import subprocess
import sys
import tempfile
import time
from urllib.request import urlopen

from coverage import REJECTIONS, values
from run import build

REVISION = 'a87368788c7b9ce06e9c97bafcc8ffee9ce283d9'
URL = (f'https://raw.githubusercontent.com/kovalang-org/kova/{REVISION}/'
       'bench/results/build-vs-run/kjq.json.gz')
SHA256 = '7f54df8bae674094683ceab072bd0bf2d86f369964748e59a2008004e8764e8f'

# Original argv, stdin and invocation count, in archive order.
CASES = {
    'empty': (['-n', 'empty'], '', 512),
    'bf-fib': (['-sRrf', '$CACHE/src/jaq-6ff4cef8c8ed6ad4bcf6684771e5776786896cfc/examples/bf.jq', '$CACHE/src/jaq-6ff4cef8c8ed6ad4bcf6684771e5776786896cfc/examples/fib.bf'], '', 1),
    'defs': (['-n', '-f', '$WORK/defs.jq'], '', 1),
    'upto': (['def upto($max): if . < $max then ., (.+1 | upto($max)) end; . as $max | 0 | [upto($max)] | length'], '8192\n', 1),
    'reduce-update': (['reduce range(.) as $x ([[]]; .[0] += [$x]) | length'], '16384\n', 1),
    'reverse': (['[range(.)] | reverse | length'], '1048576\n', 1),
    'sort': (['[range(.) | -.] | sort | length'], '1048576\n', 1),
    'group-by': (['[range(0; .)] | group_by(. % 2) | length'], '1048576\n', 1),
    'min-max': (['[range(.)] | min, max | length'], '1048576\n', 1),
    'add': (['[range(.) | [.]] | add | length'], '1048576\n', 1),
    'kv': (['[range(.) | {(tostring): .}] | add | length'], '131072\n', 1),
    'kv-update': (['[range(.) | {(tostring): .}] | add | .[] += 1 | length'], '131072\n', 1),
    'kv-entries': (['[range(.) | {(tostring): .}] | add | with_entries(.value += 1) | length'], '131072\n', 1),
    'ex-implode': (['[limit(.; repeat("a"))] | add | explode | implode | length'], '1048576\n', 1),
    'reduce': (['reduce range(.) as $x ([]; . + [$x + .[-1]]) | length'], '1048576\n', 1),
    'try-catch': (['[range(.) | try error catch .] | length'], '1048576\n', 1),
    'repeat': (['[limit(.; repeat(1))] | length'], '1048576\n', 1),
    'from': (['[limit(.; 0 | recurse(.+1))] | length'], '1048576\n', 1),
    'last': (['last(range(.)) | length'], '1048576\n', 1),
    'pyramid': (['def pyramid($max): def rec: if . < $max then ., (.+1 | rec), . end; rec; . as $max | 0 | [pyramid($max)] | length | length'], '524288\n', 1),
    'tree-contains': (['nth(.; 0 | recurse([., .])) | [contains(.)] | length'], '23\n', 1),
    'tree-flatten': (['nth(.; 0 | recurse([., .])) | flatten | length'], '17\n', 1),
    'tree-update': (['nth(.; 0 | recurse([., .])) | (.. | scalars) |= .+1 | length'], '17\n', 1),
    'tree-paths': (['nth(.; 0 | recurse([., .])) | [paths] | length'], '17\n', 1),
    'to-fromjson': (['[range(.) | tojson] | join(",") | "[" + . + "]" | fromjson | length'], '65536\n', 1),
    'ack': (['def ack($m; $n):\n  if $m == 0 then $n + 1\n  elif $n == 0 then ack($m-1; 1)\n  else ack($m-1; ack($m; $n-1))\n  end;\nack(3; .) | length'], '7\n', 1),
    'range-prop': (['# verifies that for a range of inputs,\n# range($from; $upto; $by) yields\n# max(0, ⌈($upto - $from) / $by⌉) outputs\n# (if $by is not 0 and $upto, $from, and $by are integer)\n[\n  { from: 1, upto: range(-.; .), by: range(-.; .) | select(. != 0) } |\n  ([range(.from; .upto; .by)] | length) ==\n  ([(.upto - .from) / .by | ceil, 0] | max)\n] | length'], '128\n', 1),
    'cumsum': (['[foreach range(.) as $x (0; . + $x)] | length'], '1048576\n', 1),
    'cumsum-xy': (['[foreach range(.) as $x (0; . + $x; $x, .)] | length'], '1048576\n', 1),
    'str-slice': (['"a" * . | [range(length) as $x | .[$x:], .[:-$x]] | length'], '8192\n', 1),
    'zq-tiny': (['.a', '$CACHE/src/zq-794f544380df7be5ffae9ac192dbfffd5392580c/benchmarks/data/tiny.json'], '', 100),
    'zq-id': (['-c', '.id', '$WORK/huge.jsonl'], '', 1),
    'zq-complex': (['-c', '{id: .id, mod3: (.id % 3), big: (.id > 7500000), kind: (.values // .meta // .data // "none" | type)}', '$WORK/huge.jsonl'], '', 1),
    'zq-select': (['-c', 'select(.id > 750000) | .id', '$WORK/huge.jsonl'], '', 1),
    'zq-select-wide': (['-c', 'select(.id > 75000)', '$WORK/huge_wide.jsonl'], '', 1),
    'blood-levels': (['-r', '.level', '$WORK/events.ndjson'], '', 1),
    'blood-select': (['-c', 'select(.status >= 400) | {id, level, ms}', '$WORK/events.ndjson'], '', 1),
    'blood-array': (['-r', '.[] | select(.status >= 500) | .id', '$WORK/array15m.json'], '', 1),
}


def verify():
    with urlopen(URL, timeout=20) as response:
        raw = response.read()
    if hashlib.sha256(raw).hexdigest() != SHA256:
        raise ValueError('unexpected archive digest')
    cases = json.loads(gzip.decompress(raw))['cases']
    inventory = {name: (case['args'], case['stdin'], case['count'])
                 for name, case in cases.items()}
    if len(inventory) != 38 or list(inventory.items()) != list(CASES.items()):
        raise ValueError('inventory differs from pinned archive')
    print('verified 38 cases', REVISION, file=sys.stderr)


def workload(name, size, original):
    argv, stdin, _ = CASES[name]
    if stdin:
        if original:
            return 'original', argv[0], stdin
        cap = 2 if name == 'ack' else 6 if name.startswith('tree-') else size
        if name == 'range-prop':
            cap = min(cap, 12)
        return 'scaled', argv[0], f'{min(size, cap)}\n'
    if name == 'zq-tiny':
        return 'original', argv[0], '{"a":1}\n'
    if name == 'empty':
        return 'adapted', argv[1], 'null\n'
    if not original and name.startswith(('zq-', 'blood-')) and name != 'blood-array':
        # Exercise the original thresholds on both sides with bounded JSONL.
        rows = []
        for i in range(size):
            row = {'id': [i, 75000, 75001, 750000, 750001, 7500001][i % 6],
                   'status': [200, 399, 400, 500][i % 4], 'level': ['info', 'warn'][i % 2], 'ms': i}
            if i % 4 != 3:
                row[['values', 'meta', 'data'][i % 4]] = [[i], {'x': i}, i][i % 4]
            if name == 'zq-select-wide':
                row['padding'] = 'z' * 1024
            rows.append(json.dumps(row, separators=(',', ':')))
        return 'synthetic-jsonl', argv[1], '\n'.join(rows) + '\n'
    if name == 'blood-array' and not original:
        rows = [{'id': i, 'status': [200, 499, 500, 503][i % 4]} for i in range(size)]
        return 'synthetic', argv[1], json.dumps(rows)
    return None


def compare(binary, path, name, query, data, args):
    path.write_text(data, encoding='utf-8')
    commands = {'jq': ['jq', '-c', query, path],
                'native': [binary, args.mode, query, path]}
    if name.startswith(('zq-', 'blood-')) and name not in ('zq-tiny', 'blood-array'):
        commands['native'].insert(1, '--jsonl')
    if name == 'empty':
        commands['jq'] = ['jq', '-n', query]
    if args.kjq:
        commands['kjq'] = [args.kjq, *commands['jq'][1:]]
    timings = {key: [] for key in commands}
    order = list(commands)
    for turn in range(args.rounds + 1):
        for key in order:
            start = time.perf_counter_ns()
            result = subprocess.run(commands[key], capture_output=True, timeout=5)
            elapsed = (time.perf_counter_ns() - start) / 1e6
            if result.returncode:
                error = result.stderr.decode(errors='replace').partition('\n')[0]
                if (key == 'native' and not turn and result.returncode == 1
                        and error.removeprefix('ziran: Error: ') in REJECTIONS):
                    return 'unsupported', error
                return 'fail', f'{key} exit {result.returncode} {error[:160]}'
            output = values(result.stdout.splitlines())
            if not turn and key == 'jq':
                expected = output
            elif output != expected:
                return 'fail', f'{key} differs from jq: {result.stdout[:100]!r}'
            if turn:
                timings[key].append(elapsed)
        order = order[1:] + order[:1]
    return 'pass', ' '.join(f'{k}={median(v):.3f}ms' for k, v in timings.items() if v)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--verify', action='store_true', help='check pinned upstream archive')
    parser.add_argument('--list', action='store_true', help='print original cases and exit')
    parser.add_argument('--case', action='append', choices=CASES)
    parser.add_argument('--original', action='store_true', help='use original sizes for selected cases')
    parser.add_argument('--size', type=int, default=32)
    parser.add_argument('--rounds', type=int, default=0)
    parser.add_argument('--mode', choices=['fused', 'materialized'], default='fused')
    parser.add_argument('--kjq')
    args = parser.parse_args()
    if args.verify:
        verify()
    if args.list:
        print(json.dumps(CASES, indent=2))
        return 0
    if args.original and not args.case:
        parser.error('--original requires explicit --case selection')
    if not 1 <= args.size <= 256 or args.rounds < 0:
        parser.error('size must be 1..256 and rounds must be nonnegative')
    print(REVISION, subprocess.check_output(['jq', '--version'], text=True).strip(),
          args.mode, f'rounds={args.rounds}')
    counts = Counter()
    passed = Counter()
    with tempfile.TemporaryDirectory() as directory:
        binary = Path(directory) / 'filter'
        path = Path(directory) / 'input.json'
        build(binary, 0)
        for name in dict.fromkeys(args.case or CASES):
            job = workload(name, args.size, args.original)
            if job is None:
                label = 'external'
                status, detail = 'unsupported', CASES[name][0][-1]
            else:
                label, query, data = job
                try:
                    status, detail = compare(binary, path, name, query, data, args)
                except (ValueError, subprocess.TimeoutExpired) as error:
                    status, detail = 'fail', str(error)[:160]
                if label == 'scaled':
                    label += f'({data.strip()})'
                if status == 'pass':
                    passed[job[0]] += 1
            counts[status] += 1
            print(name, label, status, detail, flush=True)
    print(f'total={sum(counts.values())}/38 pass={counts["pass"]} '
          f'unsupported={counts["unsupported"]} fail={counts["fail"]}',
          ' '.join(f'{label}_pass={passed[label]}' for label in
                   ('original', 'scaled', 'adapted', 'synthetic', 'synthetic-jsonl')))
    return int(bool(counts['fail']))


if __name__ == '__main__':
    raise SystemExit(main())
