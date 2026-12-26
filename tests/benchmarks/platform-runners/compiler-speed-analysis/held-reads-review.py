"""Audit comparable images, replay effects, memory and cold timings."""
from pathlib import Path
import json
import runpy

HERE = Path(__file__).resolve().parent
report = runpy.run_path(str(HERE / 'type-layout-review.py'))['review']


def read(name):
    return json.loads((HERE / f'held-reads-{name}.json').read_text())


def review(name):
    builds = report(name, load=read, sizes=(208, 208))
    data = read(name)
    rows = data['rows']
    assert rows[16]['arena'] == rows[17]['arena']
    new, old = data['profiles']
    assert [new['mode'], old['mode']] == ['candidate', 'original']
    assert all(row['exit'] == 0 and row['image'] == rows[0]['image'] and row['bytes'] == rows[0]['bytes']
               for row in (old, new))
    a, b = old['rounds'], new['rounds']
    assert len(a) == len(b) > 1
    assert a[0]['block_bytes'] > b[0]['block_bytes'] > 0
    for i, (x, y) in enumerate(zip(a, b)):
        assert x['round'] == y['round'] == i + 1 and x['changed'] == y['changed']
        assert x['get'] == y['get'] and x['index'] == y['index']
        assert x['resolutions'] == x['name']['visits']
        assert y['resolutions'] == (0 if i else x['resolutions'])
        assert y['name']['visits'] == x['name']['visits'] - (x['missing'] if i else 0)
        for key in ('type_changes', 'nullable_changes'):
            assert x['name'][key] == y['name'][key]
    for r in (a, b):
        print('rounds', len(r), 'block bytes', r[0]['block_bytes'], 'resolutions', sum(x['resolutions'] for x in r),
              'diagnostic CPU ms', round(sum(x['cpu_s'] for x in r)*1000, 3))
    for kind in ('name', 'get', 'index'):
        print(kind, sum(x[kind]['visits'] for x in a), [x[kind]['type_changes'] for x in a])
    return builds


if __name__ == '__main__':
    for path in HERE.glob('held-reads-*-drift*.json'):
        rejected = json.loads(path.read_text())
        assert not rejected['valid'] and rejected['changed']
    mismatch = read('practice-mismatch')
    assert not mismatch['valid'] and len({r['image'] for r in mismatch['rows']}) == 2
    assert {r['image'] for r in read('practice-drift2')['rows']} == {mismatch['rows'][-1]['image']}
    for name in ('practice', 'breeze'):
        initial = read(name + '-before')
        assert initial['control'] == initial['reads'] and initial['rounds']
    alias = read('alias')
    assert alias['candidate'] == alias['original'] and alias['candidate']['output'] == 'late2\nlate!\n'
    calls = read('calls')
    assert calls['candidate'] == calls['original'] and calls['candidate']['output'] == 'v2\nv!\nv2\nfixed\n'
    cases = read('fixtures')['cases']
    assert cases['original'] == cases['candidate'] and len(cases['original']) == 46
    assert all(case['passed'] for case in cases['original'].values())
    assert review('practice') == review('breeze')
