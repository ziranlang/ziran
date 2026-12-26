"""Review accepted and excluded builtin membership captures without compiling."""
import hashlib
import json
from pathlib import Path
import statistics as stats

HERE = Path(__file__).resolve().parent
driver_hash = hashlib.sha256((HERE/'members-pairs.py').read_bytes()).hexdigest()
summary = {}
for name, valid, count in (('practice', True, 16), ('breeze', False, 10),
                           ('breeze-repeat', False, 4)):
    result = json.loads((HERE/f'members-{name}.json').read_text())
    assert result['valid'] == valid
    assert result['identity']['driver'] == driver_hash
    assert result['production_reproduced']
    assert result['binaries']['candidate'] == result['identity']['base']['base']['compiler']
    assert result['fixture'] == '2665 builtin membership comparisons passed'
    rows = result['capture']['rows']
    assert len(rows) == count
    assert len({r['image_sha256'] for r in rows}) == 1
    assert len({r['image_bytes'] for r in rows}) == 1
    for pair in range(-1, count//2-1):
        selected = rows[(pair+1)*2:(pair+2)*2]
        assert {r['pair'] for r in selected} == {pair}
        assert [r['mode'] for r in selected] == (
            ['original', 'candidate'] if pair % 2 == 0 else ['candidate', 'original'])
    assert all(r['exit'] == 0 and r['scored'] == (r['pair'] >= 0) for r in rows)
    if not valid:
        assert result['error_category'] == 'ValueError'
        assert not result['capture'].get('images_match')
        summary[name] = dict(excluded=True, retained_rows=count)
        continue
    assert result['capture']['images_match']
    modes = {}
    for mode in ('original', 'candidate'):
        scored = [r for r in rows if r['scored'] and r['mode'] == mode]
        assert len(scored) == 7
        modes[mode] = dict(
            median_ms=stats.median(r['wall_ns']/1e6 for r in scored),
            p95_ms=max(r['wall_ns']/1e6 for r in scored),
            cpu_ms=stats.median(r['diagnostic_cpu_s']*1000 for r in scored),
            rss_mib=stats.median(r['diagnostic_rss_kib']/1024 for r in scored))
    summary[name] = modes
    print(name, json.dumps(modes, sort_keys=True))
drift = json.loads((HERE/'members-drift.json').read_text())
assert all(drift.values())
assert summary['practice']['candidate']['median_ms'] > summary['practice']['original']['median_ms']
print('30 retained images match within each capture; 2665 membership comparisons per capture.')
print('Practice shows no speed win; both Breeze captures are excluded for dependency drift.')
