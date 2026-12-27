"""Compare single-document filter results before measuring launch-to-exit time."""
import argparse
import json
import os
import re
from pathlib import Path
from statistics import median
import subprocess
import tempfile
import time

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
CASES = [
    ('group_by(.k), unique_by(.k), sort_by(.k)',
     [{'k': k, 'id': i} for i, k in enumerate([2, 1, 2, [1], 1, 2, [1], {}, {}])]),
    ('group_by(.), unique_by(.)', [False, '0', 0, None, True, 'false', 0, False, None]),
    ('group_by(.[]), unique_by(.[])', [[1], [], [1, 2], [1], [], [1, 2]]),
    ('group_by(.n % 2) | map(length)', [{'n': i} for i in range(21)]),
    ('min_by(.n), max_by(.n)', []),
    ('min_by(.n), max_by(.n)', [{'n': 1, 'id': i} for i in range(3)]),
    ('min_by(.n), max_by(.n)', [{}, {'n': False}, {'n': [0]}, {'n': None}]),
    ('min_by(.[]), max_by(.[])', [[1, 2], [], [1], [1, 3]]),
    ('min_by(empty), max_by(empty)', [3, 2, 1]),
    ('min_by(.), max_by(.)', [None, False, True, 2, 's', [], {}]),
    ('min_by(.[0]), max_by(.[0])', [[3], [1], [2]]),
    ('sort_by(.n)', [{'n': 2}, {'n': 1, 'i': 1}, {'n': 1, 'i': 2}]),
    ('reduce .[] as $x ([[],[]]; .[1] += [$x])', [4, -3, 9]),
    ('reduce .[] as $x ([.]; .[0] += [$x]), .', [4, -3, 9]),
    ('reduce .[] as $x ([]; . + [$x + .[-1]])', [1, 4, -3, 9]),
    ('reduce .[] as $x ([[]]; .[0] += [$x])', [1, 4, -3, 9]),
    ('reduce .[] as $x ([]; . + [.])', [1, 2, 3]),
    ('[foreach .[] as $x ([]; . + [$x])]', [1, 2, 3]),
    ('[foreach .[] as $x (0; . + $x)]', [1, -1, 3]),
    ('del(.[0], .[-2], .[2])', [1, 2, 3, 4, 5]),
    ('setpath(["a",2]; 4)', None),
    ('[path(.a[0,1])]', None),
    ('[.[] as [$a, $b] | {$a, $b}]', [[1], [2, 3]]),
    ('def twice(f): f | f; twice(.+3)', 5),
    ('@base64 | @base64d', 'λ foo'),
    (r'"answer=\(.n+1)"', {'n': 41}),
    ('[scan("[a-z]+")]', 'a b c'),
    ('[limit(3; range(1000000))]', None),
    ('[nth(2; range(10; -10; -2)), last(range(4))]', None),
    ('[.[] | select(.n >= 2) | {id, twice: (.n * 2)}]', [{'id': 4, 'n': 2}, {'n': 0}]),
    ('[limit(4; 0 | recurse(. + 1))]', None),
    ('[foreach .[] as $x (0; . + $x; $x, .)]', [1, 4, -2]),
    ('reduce .[] as $v ({}; .[$v] += 1)', ['a', 'b', 'a']),
    ('def inc($n): . + $n; map(inc(2))', [1, 4, 7]),
    ('[.[] | try error catch .]', [False, 1, 'hello']),
    ('[paths(scalars)]', [{'a': 3}, [1]]),
    ('(.a[] |= . + 1), .', {'a': [1, 2]}),
    ('group_by(.k) | map(map(.v))', [{'k': 2, 'v': 1}, {'k': 1, 'v': 2}]),
    ('map(."a|b") | add', [{'a|b': 'foo'}, {'a|b': 'bar'}]),
    ('map(.v) | add', [{'v': [1, 2]}, {'v': [3]}]),
    ('map(.v) | add', [{'v': {'a': 4}}, {'v': {'b': 2}}]),
    ('map(.v) | add', [{'v': None}, {'v': -3}, {'v': 3}]),
    ('map(.v) | map(.n) | add', [{'v': {'n': 4}}, {'v': {'n': -2}}]),
    ('[range(2; 8; 2)]', None),
    ('[.[:2], .[-1], .[1:]]', [1, 2, 3]),
    ('sort', [False, 9, '😀', None, '𐀀', '\ue000', 3, True, [], {}, [2], [1, 9], {'x': 2}, {'x': 1}]),
    ('unique', [2, 1, 2, True, False, 1, [0], [0], {'a': 1}, {'a': 1}]),
    ('keys', {'b': 2, 'a': 1}),
    ('keys', [1, 2]),
    ('flatten', [[], 1, [[None]], [2, 3]]),
    ('reverse', [0, 2, 3]),
    ('transpose', [[1], [], [2, 3]]),
    ('type', None),
    ('type', []),
    ('length', -8),
    ('length', {'a': 1}),
    ('length', 'é😀'),
    ('utf8bytelength', 'é😀'),
    ('.[]', [0, False, None, ['é']]),
    ('.[]', []),
    ('map(map(.a.x))', [[{'a': {'x': 7}}, None], [], [{}]]),
    ('map(.a) | map(.x) | add', [{'a': {'x': 42}}, {}, None]),
    ('map(map(select(.ok)))', [[{'ok': False}, {'ok': 0}], [], [None]]),
    ('any', []),
    ('all', []),
    ('any', [False, None, 0]),
    ('all', [0, '', {}, []]),
    ('map(.ok) | any', [None, {}, {'ok': False}]),
    ('map(.ok) | all', [{'ok': True}, {'ok': 0}, {}]),
    ('map(.ok) | all', [{'ok': ''}, {'ok': []}]),
    ('map(.constructor)', [{}, {'constructor': 7}]),
    ('map(.toString)', [None, {}, {'toString': 'text'}]),
    ('map(select(.ok)) | map(.n)', [{'ok': 0}, {'ok': '', 'n': 1}, {'ok': False}]),
    ('map(select(.ok)) | map(.n) | add', [{'ok': True}, {}, {'ok': False, 'n': 2}]),
    ('map(select(.a.b)) | map(.n.x) | add', [{'a': {'b': 0}, 'n': {'x': 8}}, {}]),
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
            result = json.dumps([json.loads(line) for line in raw.splitlines()], sort_keys=True)
            if expected is None:
                expected = result
            elif result != expected:
                raise ValueError(f'{name} {query}: {result[:100]} != jq {expected[:100]}')
            if turn:
                samples[name].append(elapsed)
        names = names[1:] + names[:1]
    if rounds:
        print(query, ' '.join(f'{name}={median(times):.3f}ms' for name, times in samples.items()))


def build(binary, rounds):
    command = [ROOT / 'ziran', 'build', HERE / 'filter.ts', '--target', 'native', '-o', binary]
    env = dict(os.environ, ZIRAN_BUILD_TIMINGS='1')
    totals = []
    links = []
    for turn in range(rounds + 1):
        start = time.perf_counter_ns()
        result = subprocess.run(command, cwd=ROOT, env=env, text=True, stderr=subprocess.PIPE)
        elapsed = (time.perf_counter_ns() - start) / 1e6
        if result.returncode:
            raise RuntimeError(result.stderr)
        if turn:
            timing = re.search(r'native-llvm: .* link=([0-9.]+)s link_reused=1', result.stderr)
            if not timing:
                raise ValueError(f'unchanged build did not reuse the LLVM link: {result.stderr}')
            totals.append(elapsed)
            links.append(float(timing[1]) * 1000)
    if rounds:
        print(f'{rounds} unchanged builds: median {median(totals):.1f}ms, '
              f'including {median(links):.1f}ms for LLVM link reuse')


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--kjq', help='also compare this kjq executable')
    parser.add_argument('--rounds', type=int, default=7)
    parser.add_argument('--build-rounds', type=int, default=0)
    parser.add_argument('--rows', type=int, default=10000)
    args = parser.parse_args()
    if min(args.rounds, args.build_rounds) < 0 or not 1 <= args.rows <= 100000:
        parser.error('expected nonnegative rounds and 1..100000 rows')
    with tempfile.TemporaryDirectory() as tmp:
        binary = Path(tmp) / 'filter'
        path = Path(tmp) / 'input.json'
        build(binary, args.build_rounds)
        commands = {'jq': ['jq', '-c']}
        if args.kjq:
            commands['kjq'] = [args.kjq, '-c']
        commands.update(materialized=[binary, 'materialized'], fused=[binary, 'fused'])
        for query, data in CASES:
            path.write_text(json.dumps(data, ensure_ascii=False), encoding='utf8')
            run(commands, query, path, 0)
        print(f'{len(CASES)} cases passed across {list(commands)}')
        # zq-tiny from Kova's build_vs_run suite, timed per invocation here.
        path.write_bytes(b'{"a":1}\n')
        run(commands, '.a', path, args.rounds)
        rows = [{'ok': i % 3 != 0, 'n': i % 101 - 50} for i in range(args.rows)]
        path.write_text(json.dumps(rows, separators=(',', ':')), encoding='utf8')
        for query in ['length', 'map(.n)', 'map(.n) | add', 'map(select(.ok)) | length',
                      'map(.ok) | any', 'map(.ok) | all', 'map(select(.ok)) | map(.n) | add']:
            run(commands, query, path, args.rounds)

        path.write_text(json.dumps([{'a': row} for row in rows], separators=(',', ':')), encoding='utf8')
        for query in ['map(.a.n) | add', 'map(.a) | map(.n) | add']:
            run(commands, query, path, args.rounds)
        path.write_text(json.dumps([{'n': (i * 997) % 10007, 'i': i} for i in range(args.rows)]))
        run(commands, 'min_by(.n), max_by(.n)', path, args.rounds)
        run(commands, 'group_by(.n % 2) | map(length)', path, args.rounds)
        groups = [rows[i:i + 4] for i in range(0, len(rows), 4)]
        path.write_text(json.dumps(groups, separators=(',', ':')), encoding='utf8')
        run(commands, 'map(map(.n))', path, args.rounds)


if __name__ == '__main__':
    main()
