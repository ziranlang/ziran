"""Independently recount saved allocation receipts without compiler execution."""
import hashlib
import json
from pathlib import Path

HERE = Path(__file__).resolve().parent
fixture = json.loads((HERE/'allocation-fixture.json').read_text())
assert fixture['valid'] and fixture['capture']['outputs_match']
oracle = fixture['capture']['meter']
assert (oracle['wrapped_calls'], oracle['free_calls']) == (9, 4)
assert oracle['attributed'] == dict(calls=7, requested=1184115, rounded=1184160)
assert oracle['largest_used'] == 1184176 and oracle['unattributed_rounded'] == 16
for case in ('breeze', 'practice'):
    row = json.loads((HERE/f'allocation-{case}.json').read_text())
    assert row['valid'] and row['unscored'] and row['identity'] == fixture['identity']
    for tool, value in row['identity']['tools'].items():
        assert hashlib.sha256((HERE/tool).read_bytes()).hexdigest() == value
    capture, meter = row['capture'], row['capture']['meter']
    assert capture['private_binaries']['control'] == row['identity']['base']['compiler']
    assert capture['control']['image_sha256'] == capture['metered']['image_sha256']
    assert capture['control']['image_bytes'] == capture['metered']['image_bytes'] > 0
    assert meter['valid'] and meter['fixed_meter_bytes'] == 655360
    total = dict(calls=0, requested=0, rounded=0)
    for key in total:
        total[key] = sum(r[key] for r in meter['resolved_callers'])
    assert total == meter['attributed']
    assert len({r['offset'] for r in meter['resolved_callers']}) == len(meter['callers'])
    assert sorted(meter['callers']) == sorted([r['offset'], r['calls'], r['requested'], r['rounded']]
                                            for r in meter['resolved_callers'])
    assert total['rounded'] + meter['unattributed_rounded'] == meter['largest_used']
    print(case, 'coverage %', round(100*total['rounded']/meter['largest_used'], 3),
          'allocation calls', total['calls'], 'exact inspected image receipt')
print('Fixture, reuse, identities, caller conservation, residuals and image receipts verified.')
