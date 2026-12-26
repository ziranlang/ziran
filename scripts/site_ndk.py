"""Validate the measured API 35 inventory and render the native API checks."""

from collections import Counter, defaultdict
from hashlib import sha256
from html import escape
import sys
import json
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HERE = ROOT / 'tests/coverage/compatibility'
REPORT = ROOT / 'site/assets/android-ndk-coverage.json'

sys.path.insert(0, str(HERE))
try:
    import ndk_behavior as behavior
    import ndk_targets as targets
finally:
    sys.path.pop(0)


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
    abis = report['abis']
    if abis not in (list(targets.HOST), [*targets.HOST, targets.ARM]):
        raise ValueError('Invalid set of measured NDK targets')
    device = report['device']
    if ((targets.ARM in abis) != bool(device) or
            (device and (device['abi'] != 'armeabi-v7a' or device['model'] != 'Moto e6 play'))):
        raise ValueError('Missing or inconsistent physical ARM reference')
    if (any(report['inputs'][abi] != targets.ARCHIVES[abi] for abi in abis)
            or report['artifacts']['calls.c'] != sha256(behavior.program().encode()).hexdigest()
            or any(len(report['artifacts'][key]) != 64 for key in [*abis, 'calls.zx', 'calls'])):
        raise ValueError('NDK reference archives or probes changed')
    outputs = {key: {} for key in [*abis, 'zx', 'native']}
    for row in rows:
        if row['status'] == 'untested':
            continue
        abi = row['id'].split('/')[0]
        name = row['id'].split(':')[1].split('@@')[0]
        if abi not in abis or name in outputs[abi] or set(row['executors']) != {'zx', 'native'}:
            raise ValueError(f'Inconsistent NDK measurements for {abi}/{name}')
        outputs[abi][name] = row['reference']
        for backend, result in row['executors'].items():
            values = list(map(float, result['values']))
            if outputs[backend].setdefault(name, values) != values:
                raise ValueError(f'Inconsistent {backend} output for {name}')
    names = {name for name, _, _ in behavior.cases()}
    if any(set(table) != names for table in outputs.values()):
        raise ValueError('Incomplete NDK calls')
    reconstructed = behavior.compare_targets(dict(symbols=entries, total=len(entries)), outputs, abis)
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
            details.append(f'<tr><th scope="row">{escape(abi)}/{escape(symbol)}</th><td>{args}</td>{results}</tr>')
    summary = ''.join(f'<tr><th scope="row">{escape(abi)}</th><td>{counts["pass"]:,}</td>'
                      f'<td>{counts["fail"]:,}</td><td>{counts["untested"]:,}</td></tr>'
                      for abi, counts in sorted(groups.items()))
    device = report['device']
    phone = (f' ARMv7 runs the same static probe on a Moto e6 play with Android API {int(device["api"])}.'
             if device else '')
    option = ' --moto' if device else ''
    return (f'<section id="android-ndk"><h1>Android NDK</h1><div class="standards-grid">{card}</div>'
            '<p>The inventory counts each symbol per library and ABI at API 35. '
            'On Linux x86-64, the ZX interpreter and native compiler each run the same C99 program '
            f'as 32-bit and 64-bit x86 static NDK references.{phone} Tests include number parsing, '
            'UTF-8 conversions, memory operations, reseeding, nonlocal jumps, floating-point classification, '
            'file operations, redirected streams, formatted output, UTC dates, '
            'clock and signal behavior, floating-point state and math results converted '
            'to double. Dynamic linking and Android framework behavior remain untested.</p>'
            '<div class="table-wrap"><table class="inventory"><thead><tr><th>ABI</th><th>Passed</th>'
            f'<th>Failing</th><th>Untested</th></tr></thead><tbody>{summary}</tbody></table></div>'
            '<h2 id="android-ndk-features">Measured symbols</h2><div class="table-wrap">'
            '<table class="inventory"><thead><tr><th>ABI, library and symbol</th><th>Inputs</th>'
            f'<th>ZX</th><th>Native</th></tr></thead><tbody>{"".join(details)}</tbody></table></div>'
            '<p><a href="/assets/android-ndk-coverage.json" download>Download the inventory and measured values</a></p>'
            f'<details><summary>Reproduce</summary><pre><code>npm run coverage:android-ndk --{option}\n'
            f'python3 tests/benchmarks/coverage/android_ndk.py{option}</code></pre></details></section>')
