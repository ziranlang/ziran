"""Validate and present the measured subset of the pinned Windows inventory."""

from hashlib import sha256
from html import escape
import importlib.util
import json
from pathlib import Path
import site_evidence

ROOT = Path(__file__).resolve().parents[1]
SUITE = ROOT / 'tests/coverage/compatibility'
REPORT = ROOT / 'tests/benchmarks/coverage/windows.json'
SOURCE = 'https://git.waozi.xyz/ziran/ziran/src/branch/master/tests'


def validate(report):
    pin = json.loads((SUITE / 'windows.json').read_text())
    if report['name'] != 'windows' or any(report[key] != value for key, value in pin.items()):
        raise ValueError('Windows measurement does not match the MinGW inventory')
    spec = importlib.util.spec_from_file_location('windows_behavior', SUITE / 'windows_behavior.py')
    behavior = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(behavior)
    for file in (*behavior.PROBE_FILES, SUITE / 'windows_behavior.py', behavior.DIRECT2D / 'reference.txt'):
        if report['inputs'][str(file.relative_to(ROOT))] != sha256(file.read_bytes()).hexdigest():
            site_evidence.changed(str(REPORT.relative_to(ROOT)), f'Windows measurement uses a different {file.name}')
    expected = behavior.reference()
    if report.get('imports') != sorted(expected) or not report.get('wine_version'):
        raise ValueError('Incomplete Windows import or Wine evidence')
    seen = set()
    passed = 0
    for row in report['results']:
        symbol = row['id']
        if symbol in seen or symbol not in expected or row['expected'] != expected[symbol]:
            raise ValueError(f'Unexpected Windows evidence for {symbol}')
        seen.add(symbol)
        if set(row['backends']) != set(behavior.BACKENDS):
            raise ValueError(f'Incomplete Windows backend set for {symbol}')
        for result in row['backends'].values():
            values = result['observations']
            if values.keys() != expected[symbol].keys() or result['passed'] is not (values == expected[symbol]):
                raise ValueError(f'Inconsistent Windows observations for {symbol}')
        matches = all(result['passed'] for result in row['backends'].values())
        if row['status'] != ('pass' if matches else 'fail'):
            raise ValueError(f'Inconsistent Windows status for {symbol}')
        passed += matches
    if seen != expected.keys():
        raise ValueError('Incomplete Windows evidence')
    total = pin['total']
    counts = passed, len(seen) - passed, total - len(seen), total - passed
    if counts != tuple(report[key] for key in ('verified', 'failed', 'untested', 'missing')):
        raise ValueError('Windows counts disagree with the measured calls')


def read_report():
    report = json.loads(REPORT.read_text())
    validate(report)
    return report


def content(report, scorecard):
    counts = report['verified'], report['failed'], report['untested']
    summary = scorecard('windows', 'Windows', counts, scope='Win32 APIs')
    rows = []
    for row in report['results']:
        archive, function = row['id'].split(':')
        cells = []
        for backend, label in [('zx', 'ZX'), ('portable', 'Portable'), ('native', 'Linux native')]:
            result = row['backends'][backend]
            status = 'Passed' if result['passed'] else 'Failed'
            cells.append(f'<td data-label="{label}">{status}</td>')
        checks = []
        for key, value in row['expected'].items():
            detail = f'<code>{escape(key)} {escape(value)}</code>'
            for backend, result in row['backends'].items():
                observed = result['observations'][key]
                if observed != value:
                    detail += f' · {escape(backend)} observed <code>{escape(observed)}</code>'
            checks.append(f'<li>{detail}</li>')
        rows.append(f'<tr><th scope="row">{escape(function)}<small>{escape(archive)}</small>'
                    f'<details><summary>Expected observations</summary><ul>{"".join(checks)}</ul></details>'
                    f'</th>{"".join(cells)}</tr>')
    return f'''<section id="windows"><h1>Windows APIs</h1>
      <div class="standards-grid">{summary}</div>
      <p>The inventory covers {report['total']:,} imports in {report['groups']:,} x86-64 MinGW-w64
      {escape(report['version'])} archives. Each function counts once per archive. Every unlisted
      entry remains untested.</p>
      <p>The same C99 program runs on three ZX executors. It checks Direct2D and DirectWrite
      factory creation, rotation, skew and matrix inversion against recorded Windows results.
      Additional assertions check object creation and affine transformations. Coordinates are
      rounded to thousandths. Each import must pass every assertion on all three executors.</p>
      <p>The cross-compiled executable imports the functions from their expected DLLs.
      Windows under Wine supplies the MSVCRT character, string, memory, conversion,
      arithmetic and ordering observations. OLE32 activation checks bitmap dimensions and
      rejection of an unsupported interface. These tests do not establish binary compatibility.</p>
      <nav class="report-links"><a href="/coverage/direct2d">Direct2D API coverage</a>
      <a href="{SOURCE}/coverage/direct2d/reference.txt">Windows recording</a>
      <a href="{SOURCE}/coverage/compatibility/windows-msvcrt-wine.txt">MSVCRT Wine recording</a>
      <a href="{SOURCE}/coverage/compatibility/windows-extended-wine.txt">Extended Wine recording</a>
      <a href="{SOURCE}/coverage/compatibility/windows-crt.h">MSVCRT cases</a>
      <a href="{SOURCE}/coverage/compatibility/windows-cases.c">C99 probe</a>
      <a href="{SOURCE}/benchmarks/coverage/windows.json">Results, timings and hashes</a></nav>
      <div class="table-wrap"><table class="inventory" aria-label="Measured Windows imports">
      <thead><tr><th scope="col">Function</th><th scope="col">ZX</th>
      <th scope="col">Portable</th><th scope="col">Linux native</th></tr></thead>
      <tbody>{''.join(rows)}</tbody></table></div>
      <details><summary>Reproduce the checks</summary>
      <pre><code>npm run coverage:windows -- --inventory-only --symbols
npm run coverage:windows -- --windows-samples 9 --report "$TMPDIR/windows.json"</code></pre>
      <a href="{SOURCE}/coverage/compatibility/windows.md">Toolchain and measurement details</a>
      </details></section>'''
