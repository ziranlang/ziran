"""Reconcile phase 01 accepted PSS rows with phase 02 image identities."""
from collections import Counter, defaultdict
import gzip
import json
import statistics

from overlap import HERE, PAGE

BASE = HERE/'results/baseline'
OUT = HERE/'results/overlap'


def category(name):
    if name in ('anonymous', '[heap]', 'kernel-or-stack'):
        return name
    if name in ('werk', 'workbook.zx', 'ziran-ui'):
        return name
    if name.startswith(('libspreadsheet', 'libgoffice', 'libgsf')):
        return 'spreadsheet'
    if name.startswith(('libEGL', 'libGL', 'libdrm', 'libvulkan', 'libcairo', 'libgdk', 'libgtk', 'libX', 'libLLVM')):
        return 'graphics-libraries'
    if '.so' in name:
        return 'other-libraries'
    return 'other'


def audit():
    inputs = json.loads((BASE/'inputs.json').read_text())
    report = json.loads((OUT/'workbook-all.json').read_text())
    for image, name in zip(report['images'], ['workbook.zx','workbook.zx.bin']):
        source = inputs['images'][name]
        assert (image['sha256'], image['bytes']) == (source['sha256'], source['size'])
    assert inputs['page'] == PAGE
    assert inputs['images']['workbook.zx'][str(PAGE)]['aligned'] == report['wire']['aligned_full_pages']
    runs = {r['run']: r for r in map(json.loads, (BASE/'runs.jsonl').open())
            if not r['reject'] and r['run'].split('-')[0] in ('AB','BA','A','B')}
    totals = defaultdict(Counter)
    owners = defaultdict(lambda: defaultdict(set))
    seen = set()
    with gzip.open(BASE/'ledger.jsonl.gz','rt') as ledger:
        for row in map(json.loads, ledger):
            run = row['run']
            if run not in runs or row['checkpoint'] != 'idle':
                continue
            total = totals[run]
            if row['category'] == 'rollup':
                key = run, row['pid'], row['start_ticks']
                assert key not in seen and not row['outside'] and row['exit'] == 0
                seen.add(key)
                total['rollup'] += row['Pss']
                total['rounding_and_drift'] += row['residual']['Pss']
                continue
            kind = category(row['category'])
            total[kind] += row['Pss']
            if row['inode'] and row['Rss']:
                identity = row['device'], row['inode'], row['offset']
                owners[run][identity].add((row['arm'],row['category']))
    samples = defaultdict(list)
    for name, run in runs.items():
        total = totals[name]
        assert total['rollup'] == run['pss']['idle'] and sum(total.values()) == 2*total['rollup']
        shared = {lib for entries in owners[name].values() if len({arm for arm,_ in entries})>1
                  for arm,lib in entries if category(lib) in ('spreadsheet','graphics-libraries')}
        samples[name.split('-')[0]].append(dict(run=name, idle_kib=total, common_backing=sorted(shared)))
    return {order: dict(samples=rows, median_kib=statistics.median(values), spread_kib=max(values)-min(values))
            for order,rows in samples.items() if (values := [r['idle_kib']['rollup'] for r in rows])}


if __name__ == '__main__':
    print(json.dumps(audit(),indent=2))
