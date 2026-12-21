#!/usr/bin/env python3
"""Publish a measured conformance sample separately from registered inventory counts."""

from collections import Counter
from datetime import datetime
from hashlib import sha256
from html import escape
import json
from pathlib import Path
import re
import sys

import coverage_profiles
from site_coverage import write_page

ROOT = Path(__file__).resolve().parent.parent
SITE = ROOT / 'site'
MANIFEST = ROOT / 'tests/coverage/conformance/sources.json'
LABELS = {
    'test262': 'Test262 · JavaScript',
    'typescript': 'Microsoft TypeScript',
    'html': 'WPT · HTML references',
    'css': 'WPT · CSS colors',
    'random': 'Randomized programs',
    'interactions': 'Feature interactions',
    'invalid': 'Invalid TypeScript',
}


def validate(report):
    if not report['stable'] or report['sources'] != json.loads(MANIFEST.read_text()):
        raise ValueError('Changed inputs or mismatched upstream pins')
    datetime.fromisoformat(report['measured'])
    for key in ('seed', 'limit', 'iterations', 'modified'):
        if type(report[key]) is not int or report[key] < 0:
            raise ValueError(f'Invalid {key}')
    if not re.fullmatch('[a-f0-9]{64}', report['inputs']):
        raise ValueError('Missing measurement fingerprint')
    suites = {s['name']: s for s in report['suites']}
    if suites.keys() != LABELS.keys() or len(suites) != len(report['suites']):
        raise ValueError('Missing, duplicate or unknown suite')
    for key, suite in suites.items():
        results = suite['results']
        counts = Counter(row['status'] for row in results)
        eligible = suite['eligible']
        selected = min(eligible, report['limit'] or eligible) if key in ('typescript', 'test262') else eligible
        recorded = Counter({'pass': suite['passed'], 'fail': suite['failed'],
                            'unresolved': suite['unresolved']})
        if (not results or len(results) != selected or selected != suite['selected']
                or len({row['id'] for row in results}) != selected
                or suite['total'] != eligible + sum(suite['excluded'].values())
                or counts != recorded):
            raise ValueError(f'Inconsistent totals for {key}')
        for row in results:
            if (key == 'test262' and row['status'] != 'unresolved'
                    and not re.fullmatch(r'[1-9][0-9]*', str(row.get('expected', '')))):
                raise ValueError(f'Missing reference assertions for {row["id"]}')
            if row['status'] != 'pass':
                continue
            if key in ('random', 'interactions', 'test262'):
                if row['backends'] != dict(zx='pass', portable='pass', native='pass'):
                    raise ValueError(f'Missing runtime evidence for {row["id"]}')
            if key in ('typescript', 'invalid') and row['expected'] != row['observed']:
                raise ValueError(f'Diagnostic mismatch for {row["id"]}')
    if suites['random']['selected'] != report['iterations']:
        raise ValueError('Incomplete randomized run')
    return suites


def render(report, suites, digest):
    def eligible_link(key, label):
        targets = {'test262': '/coverage/javascript#javascript-features',
                   'typescript': '/coverage/typescript#typescript-features'}
        return f'<a href="{targets[key]}">{label}</a>' if key in targets else label

    def row(key, title):
        suite = suites[key]
        def link(state, value):
            if not value:
                return '0'
            return (f'<a href="/coverage/conformance?suite={key}&amp;state={state}#conformance-cases">'
                    f'{value:,}</a>')
        failures = suite['failed']
        counts = coverage_profiles.counts(suite)
        return f'''<tr>
          <th scope="row">{title}</th>
          <td data-label="Total">{eligible_link(key, format(counts['total'], ','))}</td>
          <td data-label="Passed" class="success-count">{link('pass', counts['passed'])}</td>
          <td data-label="Failing" class="{'failure-count' if failures else 'muted'}">{link('fail', failures)}</td>
          <td data-label="Untested" class="uncertain-count">{counts['untested']:,}</td>
        </tr>'''

    def link(key, text):
        pin = report['sources'][key]
        return f'<a href="https://github.com/{pin["repo"]}/tree/{pin["revision"]}">{text}</a>'

    def profile(key):
        suite = suites[key]
        return (f"{suite['total']:,} files scanned, {suite['total'] - suite['eligible']:,} outside "
                f"the profile and {suite['eligible'] - suite['selected']:,} eligible files outside this sample. "
                + eligible_link(key, 'Inspect the full inventory.'))

    options = ''.join(f'<option value="{key}">{name}</option>' for key, name in LABELS.items())
    rows = ''.join(row(key, name) for key, name in LABELS.items())
    channels = sum(r.get('comparison') == 'channels' for r in suites['css']['results'])
    mismatches = Counter()
    for result in suites['typescript']['results']:
        if result['status'] != 'fail':
            continue
        if 'observed' not in result:
            mismatches['no compiler result'] += 1
        elif result['expected'] == 'accept':
            mismatches['unexpected rejections'] += 1
        elif result['observed'] == 'accept':
            mismatches['unexpected acceptances'] += 1
        else:
            mismatches['different or missing error codes'] += 1
    breakdown = ', '.join(f'{n:,} {label}' for label, n in mismatches.most_common())
    note = f'<p><strong>TypeScript mismatches</strong> · {breakdown}.</p>' if breakdown else ''
    js = suites['test262']
    engine = report['sources']['test262']
    core_cases = sum(r.get('reference') == 'core-js' for r in js['results'])
    # Reports measured before the additional engines were pinned omit them.
    other_engines = (f" Bun {engine['bun']} and engine262 {engine['engine262']} establish the count "
                     f"of files V8 does not complete ({sum(r.get('reference') in ('jsc', 'engine262') for r in js['results']):,} selected)."
                     if 'bun' in engine else '')
    rejected = sum('compiler' in r.get('backends', {}) for r in js['results'] if r['status'] == 'fail')
    if js['failed']:
        note += (f'<p><strong>Test262 failures</strong> · {rejected:,} during compilation, '
                 f'{js["failed"] - rejected:,} after compilation.</p>')
    timestamp = escape(report['measured'])
    return f'''<section id="conformance" aria-labelledby="conformance-title">
      <div class="section-head">
        <h1 id="conformance-title">Independent conformance tests</h1>
        <p>Local tests · <time datetime="{timestamp}">{timestamp[:10]}</time> · Seed {report['seed']}</p>
      </div>
      <p>These samples measure behavior separately from the <a href="/coverage">feature inventories</a>.
        The <a href="/coverage/behavior">behavior report</a> includes full eligible TypeScript results, diagnostic positions and additional runtime profiles.
        Untested includes unselected files, excluded files and cases without a usable reference.</p>
      <div class="table-wrap">
        <table id="conformance-summary" aria-label="Conformance results by test profile">
          <thead><tr><th scope="col">Test profile</th><th scope="col">Total</th><th scope="col">Passed</th><th scope="col">Failing</th><th scope="col">Untested</th></tr></thead>
          <tbody>{rows}</tbody>
        </table>
      </div>
      {note}
      <details class="conformance-method">
        <summary>Selection and scoring</summary>
        <ul>
          <li>{link('test262', 'Test262')} · {profile('test262')} The reference uses Node.js {engine['node']} and isolated realms for cross-realm tests.{other_engines} Cases using the core-js {engine['coreJs']} reference for <code>Math.sumPrecise</code> or <code>Iterator.prototype.chunks</code> are labeled in the explorer ({core_cases:,} selected). Each Ziran target must complete the same number of SameValue assertions in a strict function wrapper. Failures include unsupported syntax and missing host features.</li>
          <li>{link('typescript', 'TypeScript')} · {profile('typescript')} Standalone files are rechecked in strict ESNext mode. Ziran must agree with TypeScript {report['sources']['typescript']['version']} on acceptance or the first error code. The invalid input cases use the same rule.</li>
          <li>{link('wpt', 'Web Platform Tests (WPT)')} · Each HTML and CSS tree file, including support files, counts once as untested. Parser probes count separately and never imply a full WPT file passed. Native parsers check decoded text for every named reference and validity in seven CSS color files. {channels} color cases also check RGBA channels with a tolerance of one step on the 0–255 scale. Browser layout and CSS serialization are outside this run.</li>
          <li>Randomized programs and fixed interactions compare output with Node.js {escape(report['node'])}. Compiler rejections count as failures. Executable cases must match on ZX, native and portable runtimes.</li>
        </ul>
        <p class="muted">This local build included {report['modified']} changed or untracked input paths. The report records its input fingerprint, pinned revisions and exclusions.</p>
      </details>
      <details id="conformance-cases">
        <summary>Explore cases and failures</summary>
        <div class="toolbar">
          <label>Find a case<input type="search" id="conformance-query" placeholder="Case, error code or output" /></label>
          <label>Test profile<select id="conformance-suite"><option value="all">All profiles</option>{options}</select></label>
          <label>Result<select id="conformance-state"><option value="issues">Failed or unresolved</option><option value="fail">Failed</option><option value="compiler">Failed to compile</option><option value="runtime">Failed after compilation</option><option value="unresolved">Unresolved</option><option value="pass">Passed</option><option value="all">All results</option></select></label>
          <button id="conformance-reset" type="button">Reset</button>
          <output aria-live="polite" id="conformance-count"></output>
        </div>
        <div class="table-wrap coverage-list" tabindex="0" role="region" aria-label="Filtered conformance cases">
          <table id="conformance-results"><thead><tr><th scope="col">Case</th><th scope="col">Result</th><th scope="col">Evidence</th></tr></thead><tbody></tbody></table>
        </div>
        <noscript>Enable JavaScript to filter cases or download the report below.</noscript>
      </details>
      <a id="conformance-download" href="../assets/conformance.json?v={digest}" download>Download all case results (JSON)</a>
    </section>'''


def publish(path):
    report = json.loads(path.read_text())
    suites = validate(report)
    content = (json.dumps(report, indent=2) + '\n').encode()
    section = render(report, suites, sha256(content).hexdigest()[:12])
    (SITE / 'assets/conformance.json').write_bytes(content)
    write_page('conformance', 'Independent conformance tests',
               'Explore Ziran results for upstream tests, randomized programs and feature interactions.', section)


if __name__ == '__main__':
    publish(Path(sys.argv[1]))
