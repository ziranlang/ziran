"""Adapt measured Linux behavior to the shared coverage cards and explorer."""

from collections import Counter
from hashlib import sha256
from html import escape
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
REPORT = ROOT / 'site/assets/linux-coverage.json'
LABELS = {'64': 'x86_64', '32': 'i386', 'x32': 'x32'}


def read_report():
    report = json.loads(REPORT.read_text())
    pin = json.loads((ROOT / 'tests/coverage/compatibility/linux.json').read_text())
    if any(report[key] != value for key, value in pin.items()):
        raise ValueError('Linux measurement does not match the pinned inventory')
    entries = [row['id'] for row in report['results']]
    digest = sha256(('\n'.join(entries) + '\n').encode()).hexdigest()
    if len(entries) != pin['total'] or len(set(entries)) != len(entries) or digest != pin['sha256']:
        raise ValueError('Incomplete Linux measurement inventory')
    counts = Counter(row['status'] for row in report['results'])
    if set(counts) - {'pass', 'fail', 'untested'} or (
        counts['pass'], counts['fail'], counts['untested']) != (
            report['verified'], report['failed'], report['untested']):
        raise ValueError('Invalid Linux measurement counts')
    if report.get('dispatch_verified', 0) != (pin['total'] if report.get('guest') else 0):
        raise ValueError('Incomplete Linux dispatch measurement')
    for row in report['results']:
        if report.get('dispatch_verified'):
            expected = int(re.search(r'(\d+)\)?$', row['id'])[1])
            if row.get('dispatch') != {'zx': expected, 'native': expected}:
                raise ValueError(f"Wrong syscall number for {row['id']}")
        if row['status'] == 'untested':
            if row['cases']:
                raise ValueError('Untested Linux API has behavior evidence')
            continue
        if set(row['cases']) != {'zx', 'native'} or any(not cases for cases in row['cases'].values()):
            raise ValueError('Linux API is missing an executor result')
        passing = all(case['passed'] for cases in row['cases'].values() for case in cases)
        if passing != (row['status'] == 'pass'):
            raise ValueError('Linux API status disagrees with its evidence')
    return report


def suite(report):
    features, results = [], []
    for row in report['results']:
        cases = []
        if row['cases']:
            # Both executors run the same declared assertions, in source order.
            zx, native = row['cases']['zx'], row['cases']['native']
            if [case['detail'] for case in zx] != [case['detail'] for case in native]:
                raise ValueError('Linux executor cases disagree')
            for index, (left, right) in enumerate(zip(zx, native)):
                case_id = f"{row['abi']}-{row['name']}-{index + 1}"
                cases.append(case_id)
                results.append(dict(id=case_id, status='pass' if left['passed'] and right['passed'] else 'fail',
                                    backends={'zx': 'pass' if left['passed'] else 'fail',
                                              'native': 'pass' if right['passed'] else 'fail'},
                                    detail=left['detail']))
        features.append(dict(id=row['id'], name=row['name'], category=LABELS[row['abi']],
                             url="https://man7.org/linux/man-pages/man2/syscalls.2.html",
                             status=row['status'], cases=cases))
    return dict(features=features, results=results, categories=list(LABELS.values()),
                summary=dict(features=report['total'], backends={
                    backend: dict(passed=sum(result['backends'][backend] == 'pass' for result in results),
                                  failed=sum(result['backends'][backend] == 'fail' for result in results))
                    for backend in report['executors']}))


def content(report, scorecard, explorer):
    counts = (report['verified'], report['failed'], report['untested'])
    summary = scorecard('linux', 'Linux', counts, scope=report['abi'] + ' · ZX + native')
    dispatch = ''
    if report.get('dispatch_verified'):
        # The Linux syscalls(2) manual lists these reserved slots. They stay
        # searchable in the same inventory as current kernel operations.
        reserved = set('afs_syscall break ftime getpmsg gtty idle lock madvise1 mpx phys prof profil '
                       'putpmsg security stty tuxcall ulimit vserver'.split())
        slots = sum(row['status'] == 'untested' and row['name'] in reserved for row in report['results'])
        dispatch = (f'<p><strong>Syscall dispatch passed for all {report["total"]:,} entries (100%).</strong> '
                    'The guest checks which syscall number reaches the kernel from each executor. '
                    'It compares named and numeric calls separately for probe returns. '
                    'The behavior score requires an independent operation for each entry. '
                    'Retired syscall numbers stay in the inventory.</p>')
        if slots:
            dispatch += (f'<p>Of the {report["untested"]:,} untested entries, {slots:,} are '
                         '<a href="https://man7.org/linux/man-pages/man2/syscalls.2.html">reserved slots '
                         'without a standard Linux implementation</a>. The remaining entries include '
                         'retired calls and operations that need a specific kernel configuration or execution context. '
                         '<a href="?state=untested#linux-features">View untested entries by ABI</a>.</p>')
    option = '--linux-guest ' if report.get('guest') else ''
    rows = []
    for abi, label in LABELS.items():
        totals = Counter(row['status'] for row in report['results'] if row['abi'] == abi)
        cells = ''.join(f'<td><a href="?category={label}&amp;state={state}#linux-features">{totals[state]:,}</a></td>'
                        for state in ('pass', 'fail', 'untested'))
        rows.append(f'<tr><th scope="row">{label}</th>{cells}</tr>')
    sources = ''.join(f'<li><a href="https://git.waozi.xyz/ziran/ziran/src/branch/master/{escape(item["path"])}">'
                      f'{escape(item["path"])}</a><code class="digest">{item["sha256"]}</code></li>'
                      for item in report['sources'])
    return (f'<section id="linux"><h1>Linux APIs</h1><div class="standards-grid">{summary}</div>{dispatch}'
            '<p>Passing means the registered behavior checks passed in both ZX execution paths. '
            'Each entry covers only the operations listed for its ABI.</p>'
            '<div class="table-wrap"><table class="inventory"><thead><tr><th scope="col">ABI</th>'
            '<th scope="col">Passed</th><th scope="col">Failing</th><th scope="col">Untested</th>'
            f'</tr></thead><tbody>{"".join(rows)}</tbody></table></div>'
            + explorer('linux', suite(report), {}, label='Linux', units='syscall ABI entries')
            + '<details><summary>Reproduce / source hashes</summary>'
            f'<pre><code>npm run coverage:linux -- {option}--report site/assets/linux-coverage.json\n'
            'python3 scripts/site_coverage.py render</code></pre>'
            f'<p>Kernel {escape(report["host"])} · pinned headers {escape(report["version"])}</p>'
            f'<p><a href="/assets/linux-coverage.json" download>Download measured results</a></p><ul>{sources}</ul>'
            '</details></section>')
