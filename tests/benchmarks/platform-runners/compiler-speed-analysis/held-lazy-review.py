"""Validate cold controls and count eliminated type requests from meter deltas."""
import json
from pathlib import Path
import runpy

HERE = Path(__file__).resolve().parent
report = runpy.run_path(str(HERE / 'type-layout-review.py'))['review']


def read(label):
    return json.loads((HERE / f'held-lazy-{label}.json').read_text())


def review(name):
    builds = report(name, load=read, sizes=(208, 208))
    a, b = [r['arena'] for r in read(name)['rows'] if r['metered']]
    calls = a['attributed']['calls'] - b['attributed']['calls']
    assert a['largest_used'] - b['largest_used'] == calls * 208
    assert a['attributed']['requested'] - b['attributed']['requested'] == calls * 208
    print(name, calls, 'fewer requests')
    return builds


if __name__ == '__main__':
    assert not read('input-drift')['valid']
    for path in HERE.glob('held-lazy-breeze-drift*.json'):
        rejected = json.loads(path.read_text())
        assert not rejected['valid'] and rejected['changed']
    calls = read('calls')
    assert calls['candidate'] == calls['original'] and calls['candidate']['output'] == 'v2\nv!\nv2\nfixed\n'
    cases = read('fixtures')['cases']
    assert cases['original'] == cases['candidate'] and len(cases['original']) == 46
    assert all(case['passed'] for case in cases['original'].values())
    practice = review('practice')
    breeze = review('breeze')
    assert practice == breeze
