"""Independently audit accepted counter-column image and timing evidence."""
import gzip
import json
from pathlib import Path
import statistics

HERE = Path(__file__).resolve().parent


def read(name):
    path = HERE / name
    with (gzip.open(path, 'rt') if name.endswith('.gz') else path.open()) as stream:
        capture = json.load(stream)
    assert capture['valid'] and not capture.get('changed') and not capture.get('error')
    return capture


def main():
    images = {}
    diagnostic = None
    for name, count in [('counter-breeze.json.gz', 12), ('counter-practice.json.gz', 12),
                        ('counter-practice-repeat.json.gz', 16)]:
        capture = read(name)
        rows = capture['rows']
        assert len(rows) == count
        binary = capture['files']['build/ziran-compile']
        diagnostic = binary if diagnostic is None else diagnostic
        assert diagnostic == binary
        assert capture['compiler_diff']
        keys = None
        timed = {}
        phases = {}
        for row in rows:
            case = row['case']
            assert images.setdefault(case, row['sha256']) == row['sha256']
            if 'profile' not in row:
                timed.setdefault(row['pair'], {})[row['mode']] = row
                continue
            q = row['profile']
            assert not q['incomplete'] and not q['abandoned_scopes']
            assert sum(r['self_ns'] for r in q['records']) + q['unscoped_ns'] == q['elapsed_ns']
            current = [(r['phase'], r['module'], r['calls'], r['count']) for r in q['records']]
            keys = current if keys is None else keys
            assert keys == current
            value, = [r['inclusive_ns'] / 1e6 for r in q['records'] if r['phase'] == 'encode.counter']
            phases.setdefault(row['pair'], {})[row['mode']] = value
        delta = []
        for pair in timed.values():
            assert set(pair) == {'scalar', 'parallel'}
            delta.append(pair['parallel']['ms'] - pair['scalar']['ms'])
        for pair in phases.values():
            assert set(pair) == {'scalar', 'parallel'} and pair['parallel'] < pair['scalar']
        print(name, 'pairs', len(delta), 'wall wins', sum(d < 0 for d in delta),
              'median paired delta ms', round(statistics.median(delta), 3), 'phase pairs', phases)
    production = None
    for case in ('breeze', 'practice'):
        capture = read('counter-production-' + case + '.json.gz')
        row, = capture['rows']
        assert row['sha256'] == images[case] and capture['production']
        binary = capture['files']['build/ziran-compile']
        production = binary if production is None else production
        assert production == binary
    fixtures = read('counter-languages.json')
    final = read('counter-production-languages.json')
    assert len(fixtures['rows']) == 18 and len(final['rows']) == 9
    assert fixtures['compiler'] == diagnostic and final['compiler'] == production
    expected = {}
    for row in fixtures['rows']:
        assert expected.setdefault(row['ext'], row['sha256']) == row['sha256']
    assert len(expected) == 9
    for row in final['rows']:
        assert row['sha256'] == expected[row['ext']]
    print('Both apps and nine language inputs match original, compressed and production images.')
    print('No aggregate full-build speedup asserted; profiler-disabled wall comparisons remain mixed.')


if __name__ == '__main__':
    main()
