"""Audit retained profiler captures without accepting invalid performance rows."""
import gzip
import json
from pathlib import Path
import statistics

HERE = Path(__file__).resolve().parent


def audit(name, rows, record_count, image_count, expected_error=None):
    with gzip.open(HERE / name, 'rt') as stream:
        capture = json.load(stream)
    assert not capture['valid'] and len(capture['rows']) == rows
    assert len({row['sha256'] for row in capture['rows']}) == image_count
    assert capture.get('error') == expected_error
    profiles = [row['profile'] for row in capture['rows'] if 'profile' in row]
    keys = [[(r['phase'], r['module'], r['calls'], r['count']) for r in p['records']]
            for p in profiles]
    for profile in profiles:
        assert not profile['incomplete'] and not profile['abandoned_scopes']
        assert sum(r['self_ns'] for r in profile['records']) + profile['unscoped_ns'] == profile['elapsed_ns']
    if image_count == 1:
        assert all(k == keys[0] and len(k) == record_count for k in keys)
        assert capture['changed'] and all(p.startswith('src/compiler/frontends/lua/')
                                          for p in capture['changed'])
    else:
        assert any(k != keys[0] for k in keys[1:])
        assert {Path(p).name for p in capture['changed']} == {'react.c', 'native_registry.h'}
    modes = {}
    for mode in ('linear', 'indexed', 'off'):
        group = [r for r in capture['rows'] if r['mode'] == mode]
        modes[mode] = dict(rows=len(group), **{
            field: statistics.median(r[field] for r in group)
            for field in ('ms', 'cpu_ms', 'rss_kib')})
    return dict(file=name, accepted_performance=False, rows=rows, images=image_count,
                profile_records=record_count if image_count == 1 else 'changed',
                changed=capture['changed'], error=expected_error, modes=modes)


if __name__ == '__main__':
    results = [audit('profile-index-breeze.json.gz', 9, 2483, 1),
               audit('profile-index-practice-retry.json.gz', 9, 1097, 1),
               audit('profile-index-practice.json.gz', 4, None, 2,
                     "AssertionError('image changed')")]
    print(json.dumps(results, indent=2))
