"""Recount saved C99 joining results and matched rows; no compiler execution."""
import hashlib
import json
import math
from pathlib import Path
import statistics

HERE = Path(__file__).resolve().parent


def read(name):
    value = json.loads((HERE/name).read_text())
    assert value['valid'], name
    return value


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


before, after = (read('strings-'+mode+'.json') for mode in ('before', 'after'))
assert before['identity']['fixtures'] == after['identity']['fixtures']
assert before['identity']['runner'] == after['identity']['runner']
assert len(before['cases']) == len(after['cases']) == 3
for name, old in before['cases'].items():
    new = after['cases'][name]
    for row in (old, new):
        assert row['exit'] == 0 and row['inspected'] and row['oracle_matches']
    for key in ('image_sha256', 'image_bytes', 'output'):
        assert old[key] == new[key]
print('Three original/current C99 fixtures: exact images and native execution oracles.')

for case in ('breeze', 'practice'):
    capture = read(f'strings-memory-{case}.json')
    assert digest(HERE/'strings-memory.py') == capture['identity']['driver']
    fixture = capture['fixture']['meter']
    assert capture['unscored'] and capture['fixture']['outputs_match']
    assert fixture['attributed'] == dict(calls=7, requested=1184115, rounded=1184160)
    assert fixture['largest_used'] == 1184176 and fixture['unattributed_rounded'] == 16
    app, meter = capture['capture'], capture['capture']['meter']
    assert app['images_match'] and meter['valid'] and meter['fixed_meter_bytes'] == 655360
    assert app['control']['image_sha256'] == app['metered']['image_sha256']
    assert app['private_binaries']['control'] == capture['identity']['allocation']['base']['compiler']
    total = {key: sum(r[key] for r in meter['resolved_callers'])
             for key in ('calls', 'requested', 'rounded')}
    assert total == meter['attributed']
    assert total['rounded']+meter['unattributed_rounded'] == meter['largest_used']
    historical = capture['historical_comparison']
    assert digest(HERE/historical['baseline']) == historical['baseline_sha256']
    assert all(historical[key] for key in ('sources_match', 'references_match', 'images_match'))
    assert not historical['isolated_compiler_change'] and not historical['scored_speedup']
    print(case, 'historical retained arena MiB',
          historical['baseline_arena_used']/2**20, '->', meter['largest_used']/2**20,
          '(compiler epochs differ)')

    pairs = read(f'strings-pairs-{case}.json')
    assert digest(HERE/'strings-pairs.py') == pairs['identity']['driver']
    assert pairs['production_reproduced'] and len(pairs['fixtures']) == 3
    assert pairs['binaries']['candidate'] == pairs['identity']['allocation']['base']['compiler']
    assert all(row['oracle_matches'] for row in pairs['fixtures'].values())
    assert pairs['capture']['images_match']
    rows = pairs['capture']['rows']
    assert len(rows) == 16 and {row['pair'] for row in rows} == set(range(-1, 7))
    assert len({row['image_sha256'] for row in rows}) == 1
    assert len({row['image_bytes'] for row in rows}) == 1
    for pair in range(-1, 7):
        group = [r for r in rows if r['pair'] == pair]
        expected = ['original', 'candidate'] if pair % 2 == 0 else ['candidate', 'original']
        assert [r['mode'] for r in group] == expected
        assert all(r['exit'] == 0 and r['scored'] == (pair >= 0) for r in group)
    for mode in ('original', 'candidate'):
        selected = [r for r in rows if r['scored'] and r['mode'] == mode]
        wall = sorted(r['wall_ns']/1e6 for r in selected)
        cpu = [r['diagnostic_cpu_s']*1000 for r in selected]
        rss = [r['diagnostic_rss_kib']/1024 for r in selected]
        print(case, mode, 'wall median/p95 ms', statistics.median(wall),
              wall[math.ceil(.95*len(wall))-1], 'CPU median ms', statistics.median(cpu),
              'RSS median MiB', statistics.median(rss))
print('Saved fixture, allocation conservation, image, ordering and matched-row checks passed.')
