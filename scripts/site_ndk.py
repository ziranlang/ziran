"""Validate the measured API 35 inventory and render the native API checks."""

from collections import Counter, defaultdict
from hashlib import sha256
from html import escape
import importlib.util
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HERE = ROOT / 'tests/coverage/compatibility'
REPORT = ROOT / 'site/assets/android-ndk-coverage.json'


def validate(report):
    pin = json.loads((HERE / 'android-ndk.json').read_text())
    rows = report['results']
    entries = [row['id'] for row in rows]
    if (report['name'] != 'android-ndk' or any(report[key] != value for key, value in pin.items())
            or len(entries) != pin['total'] or len(set(entries)) != len(entries)
            or sha256(('\n'.join(entries) + '\n').encode()).hexdigest() != pin['sha256']):
        raise ValueError('Incomplete or changed NDK inventory')

    # Recompute statuses from each executor's measured values and the original
    # argument vectors. Importing the comparison code never builds or runs a probe.
    spec = importlib.util.spec_from_file_location('ndk_behavior', HERE / 'ndk_behavior.py')
    behavior = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(behavior)
    if (any(report['inputs'][key] != value for key, value in behavior.ARCHIVES.items())
            or report['artifacts']['calls.c'] != sha256(behavior.program().encode()).hexdigest()):
        raise ValueError('NDK reference archives or probes changed')
    outputs = {'reference': {}, 'zx': {}, 'native': {}}
    for row in rows:
        if row['status'] == 'untested':
            continue
        name = row['id'].split(':')[1].split('@@')[0]
        if set(row['executors']) != {'zx', 'native'}:
            raise ValueError(f'Incomplete NDK measurements for {name}')
        outputs['reference'][name] = row['reference']
        for backend, result in row['executors'].items():
            outputs[backend][name] = list(map(float, result['values']))
    reconstructed = behavior.compare(dict(symbols=entries, total=len(entries)), outputs)
    if json.loads(json.dumps(reconstructed)) != rows:
        raise ValueError('NDK outcomes disagree with the measured calls')
    totals = Counter(row['status'] for row in rows)
    if (totals['pass'], totals['fail'], totals['untested']) != (
            report['verified'], report['failed'], report['untested']):
        raise ValueError('NDK totals disagree with the measured calls')


def read_report():
    report = json.loads(REPORT.read_text())
    validate(report)
    return report


def content(report, scorecard):
    counts = report['verified'], report['failed'], report['untested']
    card = scorecard('android-ndk', 'Android NDK', counts, scope='Native C APIs')
    groups = defaultdict(Counter)
    details = []
    for row in report['results']:
        abi, symbol = row['id'].split('/', 1)
        groups[abi][row['status']] += 1
        if row['status'] != 'untested':
            args = ' · '.join(escape(value) if row['relative_tolerance'] == 0 else f'({escape(value)})'
                              for value in row['arguments'])
            results = ''.join('<td>' + ('Passed' if row['executors'][key]['passed'] else 'Failed') + '</td>'
                              for key in ('zx', 'native'))
            details.append(f'<tr><th scope="row">{escape(symbol)}</th><td>{args}</td>{results}</tr>')
    summary = ''.join(f'<tr><th scope="row">{escape(abi)}</th><td>{counts["pass"]:,}</td>'
                      f'<td>{counts["fail"]:,}</td><td>{counts["untested"]:,}</td></tr>'
                      for abi, counts in sorted(groups.items()))
    return (f'<section id="android-ndk"><h1>Android NDK</h1><div class="standards-grid">{card}</div>'
            '<p>The inventory counts each symbol per library and ABI at API 35. '
            'On Linux x86-64, the ZX interpreter and native compiler each run the same C99 program '
            'as the static NDK reference. Checks cover character classification, strings, memory, '
            'integer arithmetic and finite math results converted to double. Device behavior and dynamic linking remain untested.</p>'
            '<div class="table-wrap"><table class="inventory"><thead><tr><th>ABI</th><th>Passed</th>'
            f'<th>Failing</th><th>Untested</th></tr></thead><tbody>{summary}</tbody></table></div>'
            '<h2 id="android-ndk-features">Measured functions</h2><div class="table-wrap">'
            '<table class="inventory"><thead><tr><th>Library and function</th><th>Inputs</th>'
            f'<th>ZX</th><th>Native</th></tr></thead><tbody>{"".join(details)}</tbody></table></div>'
            '<p><a href="/assets/android-ndk-coverage.json" download>Download the inventory and measured values</a></p>'
            '<details><summary>Reproduce</summary><pre><code>npm run coverage:android-ndk\n'
            'python3 tests/benchmarks/coverage/android_ndk.py</code></pre></details></section>')
