"""Validate measured behavior profiles and render their independent scorecards."""

from collections import Counter
from datetime import datetime
from hashlib import sha256
from html import escape
import json
from pathlib import Path
import re
import sys
from urllib.parse import urlencode

SITE = Path(__file__).resolve().parents[1] / 'site'
REPORT = SITE / 'assets/behavior.json'
STATES = ('pass', 'fail', 'unresolved')
DIFFERENCES = {
    'extra-rejection': 'Ziran rejected a valid program',
    'missed-rejection': 'Ziran accepted an invalid program',
    'first-code': 'Different first error code',
    'no-code': 'Rejection without a TypeScript code',
    'full-list': 'Same first code, different errors or locations',
    'interrupted': 'Checker interrupted',
}


def diagnostic_difference(row):
    """Classify each failed program once, using the complete reference observation."""
    expected, observed = (row[key].split()[0] for key in ('expected', 'observed'))
    if observed == 'timeout' or observed.startswith('signal-'):
        return 'interrupted'
    if expected == 'accept':
        return 'extra-rejection'
    if observed == 'accept':
        return 'missed-rejection'
    if not re.fullmatch(r'TS[0-9]+', observed):
        return 'no-code'
    return 'full-list' if expected == observed else 'first-code'


def compare(previous, current, measured):
    """Compare the same case on the same targets. A missing observation is never a pass."""
    before = {row['id']: row for row in previous}
    after = {row['id']: row for row in current}
    common, regressed, recovered = 0, [], []
    for key in sorted(after.keys() & before.keys()):
        old, new = before[key], after[key]
        if (old.get('backends', {}).keys() != new.get('backends', {}).keys()
                or old.get('expected') != new.get('expected')
                or 'unresolved' in (old['status'], new['status'])):
            continue
        common += 1
        if old['status'] != new['status']:
            (regressed if new['status'] == 'fail' else recovered).append(key)
    return dict(previous=measured, compared=common, regressed=regressed, recovered=recovered,
                added=len(after.keys() - before.keys()), removed=len(before.keys() - after.keys()))


def validate(suite):
    name = suite['name']
    if (not re.fullmatch('[a-z][a-z0-9-]*', name) or not suite['title'].strip()
            or not suite['scope'].strip() or not suite['results']
            or not re.fullmatch('[a-f0-9]{40}', suite['base'])
            or datetime.fromisoformat(suite['measured']).tzinfo is None):
        raise ValueError(f'Missing profile provenance for {name}')
    inputs = suite['inputs']
    hashes = [item['sha256'] for item in inputs] if isinstance(inputs, list) else inputs.values()
    if not inputs or any(not re.fullmatch('[a-f0-9]{64}', digest) for digest in hashes):
        raise ValueError(f'Invalid input fingerprints for {name}')
    ids = set()
    for row in suite['results']:
        key = row['id']
        if not key.strip() or key in ids or not row['detail'].strip():
            raise ValueError(f'Duplicate or incomplete result in {name}: {key}')
        ids.add(key)
        targets = row['backends']
        states = set(targets.values())
        status = 'fail' if 'fail' in states else 'unresolved' if 'unresolved' in states else 'pass'
        if (not targets or not states.issubset(STATES) or status != row['status']
                or any(not target.strip() for target in targets)):
            raise ValueError(f'Inconsistent target outcomes in {name}: {key}')


def load():
    suites = json.loads(REPORT.read_text())['suites']
    for suite in suites:
        validate(suite)
    by_name = {s['name']: s for s in suites}
    if len(by_name) != len(suites) or not suites:
        raise ValueError('Missing or duplicate behavior profiles')
    return by_name


def update(paths):
    suites = load() if REPORT.exists() else {}
    seen = set()
    for path in paths:
        report = json.loads(path.read_text())
        if report.get('changed') or report.get('stable') is False:
            raise ValueError(f'Inputs changed while measuring {path.name}')
        for raw in report['suites']:
            suite = {**raw, 'measured': report['measured'], 'base': report['base'],
                     'inputs': raw.get('inputs', report.get('inputs', report.get('sources')))}
            for field in ('reference', 'browser', 'artifacts'):
                if field in report:
                    suite[field] = report[field]
            validate(suite)
            name = suite['name']
            if name == 'diagnostics':
                for row in suite['results']:
                    if row['status'] == 'fail':
                        row['difference'] = diagnostic_difference(row)
            if name in seen:
                raise ValueError(f'Duplicate profile {name}')
            seen.add(name)
            old = suites.get(name)
            if old:
                if suite['measured'] == old['measured'] and suite == {k:v for k,v in old.items() if k != 'comparison'}:
                    continue
                if datetime.fromisoformat(suite['measured']) <= datetime.fromisoformat(old['measured']):
                    raise ValueError(f'Stale or conflicting measurement for {name}')
                if all(old.get(field) == suite.get(field) for field in ('reference', 'browser')):
                    suite['comparison'] = compare(old['results'], suite['results'], old['measured'])
            suites[name] = suite
    if not seen:
        raise ValueError('No measured profiles')
    payload = {'suites': [suites[k] for k in sorted(suites)]}
    REPORT.write_text(json.dumps(payload, indent=2, ensure_ascii=False) + '\n')


def link(name, label, state='all', target=None):
    params = {'suite': name, 'state': state}
    if target:
        params['target'] = target
    return f'<a href="/coverage/behavior?{escape(urlencode(params))}#observations">{escape(label)}</a>'


def change_text(delta, make_link):
    if not delta:
        return 'No previous comparable run'
    parts = []
    for key, label in [('regressed', 'regressed'), ('recovered', 'recovered')]:
        count = len(delta[key])
        text = f'{count:,} {label}'
        parts.append(make_link(text, key) if count else text)
    return (f'{delta["compared"]:,} comparable cases since {escape(delta["previous"][:10])} · '
            + ' · '.join(parts) + f' · {delta["added"]:,} added · {delta["removed"]:,} removed')


def summary(suites, *, detail=False):
    rows = []
    for name, suite in suites.items():
        counts = Counter(r['status'] for r in suite['results'])
        cells = []
        for state, label in zip(STATES, ['Passed', 'Failed', 'Unresolved']):
            n = counts[state]
            value = link(name, f'{n:,}', state) if n else '0'
            cells.append(f'<td data-label="{label}" class="{state}-count">{value}</td>')
        title = link(name, suite['title'])
        if detail:
            title += f'<small>{escape(suite["scope"])}</small>'
            delta = change_text(suite.get('comparison'), lambda text, key: link(name, text, key))
            title += f'<small>{delta}</small>'
        rows.append(f'<tr><th scope="row">{title}</th>{"".join(cells)}'
                    f'<td data-label="Local run">{suite["measured"][:10]}</td></tr>')
    return f'''<div class="table-wrap"><table class="behavior-summary" aria-label="Behavior profiles">
      <thead><tr><th scope="col">Profile</th><th scope="col">Passed</th><th scope="col">Failed</th>
      <th scope="col">Unresolved</th><th scope="col">Local run</th></tr></thead>
      <tbody>{''.join(rows)}</tbody></table></div>'''


def overview(suites):
    return f'''<section id="behavior" aria-labelledby="behavior-title">
      <div class="section-head"><h2 id="behavior-title">Behavior checks</h2>
      <a href="/coverage/behavior">Explore results and targets →</a></div>
      <p>These are the behavior results linked from the cards above. A program can pass one check and fail another. For example, the TypeScript upstream check compares acceptance or the first error code. Diagnostic accuracy compares every error code and source position in order.</p>
      {summary(suites)}</section>'''


def render(suites, write_page):
    targets = sorted({key for s in suites.values() for row in s['results'] for key in row['backends']})
    target_options = ''.join(f'<option>{escape(key)}</option>' for key in targets)
    options = ''.join(f'<option value="{name}">{escape(s["title"])}</option>' for name,s in suites.items())
    differences = {r.get('difference') for r in suites['diagnostics']['results']}
    categories = ''.join(f'<option value="{key}">{escape(label)}</option>'
                         for key, label in DIFFERENCES.items() if key in differences)
    digest = sha256(REPORT.read_bytes()).hexdigest()[:12]
    content = f'''<section id="behavior">
        <p class="eyebrow"><a href="/coverage">All suites</a> / Local tests</p>
        <h1>Behavior checks</h1>
        <p>Each row counts independent observations. Select a count to see what was measured and which targets ran.
        A case passes when all its recorded targets pass. A missing reference or unavailable target remains unresolved unless another target fails.</p>
        <p>Some profiles reuse inputs at different levels of detail. Their counts overlap with the <a href="/coverage/conformance">conformance samples</a> and inventory checks.</p>
        {summary(suites, detail=True)}
      </section>
      <section id="observations" aria-labelledby="observations-title">
        <h2 id="observations-title">Case evidence</h2>
        <div class="toolbar">
          <label>Find a case<input type="search" id="behavior-query" placeholder="Case, diagnostic or observation" /></label>
          <label>Profile<select id="behavior-suite"><option value="all">All profiles</option>{options}</select></label>
          <label>Target<select id="behavior-target"><option value="all">All targets</option>{target_options}</select></label>
          <label>Result<select id="behavior-state"><option value="all">All results</option>
            <option value="pass">Passed</option><option value="fail">Failed</option><option value="unresolved">Unresolved</option>
            <option value="regressed">Case regressed</option><option value="recovered">Case recovered</option>
            <optgroup label="TypeScript diagnostic differences">{categories}</optgroup></select></label>
          <button type="button" id="behavior-reset">Reset</button>
        </div>
        <p id="profile-scope" class="muted"></p>
        <div class="case-pages"><output id="behavior-count" aria-live="polite">Loading observations…</output>
          <button type="button" id="behavior-prev" disabled>Previous</button>
          <button type="button" id="behavior-next" disabled>Next</button></div>
        <div class="table-wrap coverage-list" tabindex="0" role="region" aria-label="Behavior case results">
          <table id="behavior-results"><thead><tr><th scope="col">Case</th><th scope="col">Targets</th><th scope="col">Observation</th></tr></thead><tbody></tbody></table>
        </div>
        <p><a id="behavior-download" href="/assets/behavior.json?v={digest}" download>Download results, source revisions and input hashes (JSON)</a></p>
        <p class="muted">Target filters use the outcome on that target. Changes compare overall results for the same case ID and target set with usable outcomes in both runs.</p>
        <noscript>Enable JavaScript to filter cases or download the complete report above.</noscript>
      </section><script defer src="../assets/behavior.js"></script>'''
    write_page('behavior', 'Behavior checks',
               'Explore Ziran runtime, rendering, application and compiler observations by target and outcome.', content)


if __name__ == '__main__':
    from site_coverage import render as render_site
    update([Path(path) for path in sys.argv[1:]])
    render_site()
