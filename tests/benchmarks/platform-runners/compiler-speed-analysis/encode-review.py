"""Validate retained raw encoder evidence and print per-arm medians."""
import gzip
import hashlib
import json
from pathlib import Path
from statistics import median

HERE = Path(__file__).resolve().parent
ARMS = ('baseline', 'scalar', 'optimized')
CASES = ('py', 'lua', 'react', 'material-gallery', 'mui', 'practice', 'breeze')


def key(row):
    return row['case'], row['attempt'], row['trial'], row['arm'], row['profiled']


def validate():
    manifest = json.loads((HERE / 'encode-manifest.json').read_text())
    assert set(manifest['cases']) in (set(CASES), set(CASES) - {'breeze'})
    for name in ('encode-measure.py', 'encode-control.patch'):
        path = HERE / name
        assert hashlib.sha256(path.read_bytes()).hexdigest() == manifest['files'][str(path.relative_to(HERE.parents[3]))]
    rows = {}
    with (HERE / 'encode-rows.jsonl').open() as stream:
        for line in stream:
            row = json.loads(line)
            assert key(row) not in rows
            assert row['wall_ns'] > 0 and row['rss_kib'] > 0 and row['image_bytes'] > 0
            assert row['user_s'] + row['system_s'] > 0
            rows[key(row)] = row
    with gzip.open(HERE / 'encode-profiles.jsonl.gz', 'rt') as stream:
        for line in stream:
            capture = json.loads(line)
            row = rows[key(capture)]
            assert row['profiled'] and 'phases' not in row
            report = capture['report']
            assert report['compiler_profile'] == 1 and not report['incomplete'] and not report['abandoned_scopes']
            records = report['records']
            assert sum(r['self_ns'] for r in records) + report['unscoped_ns'] == report['elapsed_ns']
            assert all(0 <= r['self_ns'] <= r['inclusive_ns'] <= report['elapsed_ns'] for r in records)
            assert [r['count'] for r in records if r['phase'] == 'encode.control'] == [ARMS.index(row['arm']) + 1]
            row['phases'] = {r['phase']: r['inclusive_ns'] / 1e6 for r in records if r['phase'].startswith('encode')}
    assert all(row['profiled'] == ('phases' in row) for row in rows.values())
    if 'breeze' not in manifest['cases']:
        assert [key(r) for r in rows.values() if r['case'] == 'breeze'] == [
            ('breeze', 0, 0, arm, True) for arm in ('baseline', 'scalar')]
        print('Excluded incomplete Breeze capture (two profiles).')
    assert all(r['case'] in CASES for r in rows.values())
    for case, attempts in manifest['cases'].items():
        successful = [index for index, attempt in enumerate(attempts) if attempt['verified']]
        assert len(successful) == 1, case
        index, = successful
        accepted = attempts[index]
        assert accepted['stable_modules'] and not accepted['changed_files'] and accepted['modules']
        samples = [r for r in rows.values() if r['case'] == case and r['attempt'] == index]
        assert len(samples) == 30 and len({(r['image_sha256'], r['image_bytes']) for r in samples}) == 1
        for arm in ARMS:
            quiet = [rows[case, index, trial, arm, False] for trial in range(7)]
            profiles = [rows[case, index, trial, arm, True]['phases'] for trial in range(3)]
            yield dict(case=case, arm=arm, wall_ms=median(r['wall_ns'] for r in quiet) / 1e6,
                       cpu_ms=median(r['user_s'] + r['system_s'] for r in quiet) * 1000,
                       rss_kib=median(r['rss_kib'] for r in quiet),
                       **{phase: median(p[phase] for p in profiles)
                          for phase in ('encode', 'encode.counter', 'encode.typed')})


if __name__ == '__main__':
    print('case arm wall_ms cpu_ms rss_kib encode_ms counter_ms typed_ms')
    for result in validate():
        print(*(round(v, 3) if isinstance(v, float) else v for v in result.values()))
