"""Summarize fresh pairs, keeping profile timings out of build medians."""
import gzip
import json
from statistics import median
import sys

for path in sys.argv[1:]:
    with gzip.open(path, 'rt') as stream:
        data = json.load(stream)
    print(path, data['valid'], data.get('error'), data['files']['build/ziran-compile'])
    if not data['valid']:
        continue
    rows = data['rows']
    for case in sorted({r['case'] for r in rows}):
        group = [r for r in rows if r['case'] == case]
        image, = {r['sha256'] for r in group}
        print(case, image)
        for mode in ('scalar', 'parallel', 'production'):
            arm = [r for r in group if r['mode'] == mode]
            if not arm:
                continue
            timed = [r for r in arm if 'profile' not in r]
            phases = [v['inclusive_ns']/1e6 for r in arm if 'profile' in r
                      for v in r['profile']['records'] if v['phase'] == 'encode.counter']
            print(mode, 'counter', phases)
            if timed:
                print('wall ms, CPU ms, RSS KiB', [median(r[k] for r in timed)
                                                   for k in ('ms','cpu_ms','rss_kib')])
                print('wall samples', [round(r['ms'], 2) for r in timed])
        by_pair = {(r['pair'], r['mode']): r for r in group if 'profile' not in r}
        for metric in ('ms', 'cpu_ms'):
            diffs = [by_pair[i, 'parallel'][metric] - by_pair[i, 'scalar'][metric]
                     for i in sorted({i for i, mode in by_pair})]
            if diffs:
                print(metric, 'column minus original', [round(v, 2) for v in diffs],
                      'median', round(median(diffs), 2))
