"""Compare single-document filter results before measuring launch-to-exit time."""
import argparse
import json
from pathlib import Path
from statistics import median
import subprocess
import tempfile
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
CASES = [
    ('.', [None, False, 'é', {'x': 1}]),
    ('.a.b', {'a': {'b': 0}}),
    ('.a.b', {}),
    ('.a.b', {'a': None}),
    ('.length', {'length': 42}),
    ('length', []),
    ('add', []),
    ('add', [None, None]),
    ('add', [-3, 1.5, None, 4]),
    ('map(.x)', [{'x': False}, {}, None, {'x': 'λ'}]),
    ('map(.x) | add', [{}, {'x': None}]),
    ('map(.x) | add', [{'x': -3}, {'x': 3}]),
    ('map(.x) | length', [None, {}, {'x': 0}]),
    ('map(select(.))', [False, None, 0, '', [], {}]),
    ('map(select(.a.b)) | length', [{}, {'a': {'b': 0}}, {'a': {'b': False}}]),
    ('.rows | map(select(.ok)) | map(.n) | add', {'rows': [{'ok': True, 'n': 5}, {}]}),
]


def run(commands, query, path, rounds):
    expected = None
    samples = {name: [] for name in commands}
    names = list(commands)
    for turn in range(rounds + 1):
        for name in names:
            start = time.perf_counter_ns()
            raw = subprocess.check_output([*commands[name], query, path], timeout=30)
            elapsed = (time.perf_counter_ns() - start) / 1e6
            result = json.dumps(json.loads(raw), sort_keys=True)
            if expected is None:
                expected = result
            elif result != expected:
                raise ValueError(f'{name} {query}: {result[:100]} != jq {expected[:100]}')
            if turn:
                samples[name].append(elapsed)
        names = names[1:] + names[:1]
    if rounds:
        print(query, ' '.join(f'{name}={median(times):.3f}ms' for name, times in samples.items()))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--kjq', help='also compare this kjq executable')
    parser.add_argument('--rounds', type=int, default=7)
    parser.add_argument('--rows', type=int, default=10000)
    args = parser.parse_args()
    if args.rounds < 0 or not 1 <= args.rows <= 100000:
        parser.error('expected nonnegative rounds and 1..100000 rows')
    with tempfile.TemporaryDirectory() as tmp:
        binary = Path(tmp) / 'filter'
        path = Path(tmp) / 'input.json'
        subprocess.run([ROOT / 'ziran', 'build', HERE / 'filter.ts', '--target', 'native',
                        '-o', binary], cwd=ROOT, check=True)
        commands = {'jq': ['jq', '-c']}
        if args.kjq:
            commands['kjq'] = [args.kjq, '-c']
        commands.update(materialized=[binary, 'materialized'], fused=[binary, 'fused'])
        for query, data in CASES:
            path.write_text(json.dumps(data, ensure_ascii=False), encoding='utf8')
            run(commands, query, path, 0)
        print(f'{len(CASES)} cases passed across {list(commands)}')
        rows = [{'ok': i % 3 != 0, 'n': i % 101 - 50} for i in range(args.rows)]
        path.write_text(json.dumps(rows, separators=(',', ':')), encoding='utf8')
        for query in ['length', 'map(.n)', 'map(.n) | add', 'map(select(.ok)) | length']:
            run(commands, query, path, args.rounds)


if __name__ == '__main__':
    main()
