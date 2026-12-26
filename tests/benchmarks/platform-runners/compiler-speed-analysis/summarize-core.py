"""Summarize accepted captures; diagnostic timings are separate from scores."""
import json
from pathlib import Path
import statistics
import sys

for label in sys.argv[1:]:
    data = json.loads(Path(__file__).with_name(label + '.json').read_text())
    print(label, data['compiler_sha256'])
    for case in sorted({row['case'] for row in data['rows']}):
        plain = [r for r in data['rows'] if r['case'] == case and not r['enabled']]
        profiles = [r['profile'] for r in data['rows'] if r['case'] == case and r['enabled']]
        print(case, 'wall_ms', round(statistics.median(r['wall_seconds'] * 1000 for r in plain), 3),
              'cpu_ms', round(statistics.median((r['user_seconds'] + r['system_seconds']) * 1000 for r in plain), 3))
        for phase in ['c99.names.lookups', 'c99.names.probes', 'c99.preprocess',
                      'c99.lex', 'c99.parse', 'c99.prepare', 'c99.lower']:
            values = [sum(r['count'] if '.names.' in phase else r['self_ns'] / 1e6
                          for r in report['records'] if r['phase'] == phase) for report in profiles]
            print(' ', phase, round(statistics.median(values), 3))
