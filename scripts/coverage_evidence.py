"""Use one set of feature indices for inventory depth counts and explorer filters."""

from collections import Counter
from functools import lru_cache
import json
from html import escape
from urllib.parse import urlencode

import site_behavior as behavior

RELATED = {
    'html': ('handlers', 'web', 'rendering'),
    'sdk': ('sdk', 'platform', 'checkout'),
    'css': ('properties', 'rendering'),
    'three': ('rendering',),
    'react': ('accessibility', 'reader', 'workflows'),
    'mui': ('accessibility', 'reader', 'workflows'),
    'typescript': ('ts-corpus', 'diagnostics', 'declarations'),
    'javascript': ('async', 'throws', 'parse', 'modules', 'generated'),
}


SAMPLES = {
    'javascript': ('test262', 'interactions', 'random'),
    'typescript': ('typescript', 'invalid'),
    'html': ('html',),
    'css': ('css',),
}


@lru_cache(maxsize=1)
def samples():
    from site_conformance import LABELS, validate
    report = json.loads((behavior.SITE / 'assets/conformance.json').read_text())
    return {key: (LABELS[key], suite) for key, suite in validate(report).items()}


def related_checks(name):
    """Link original observations. Different profiles may check the same program."""
    rows = []

    def row(page, key, title, counts):
        links = []
        for state, label in (('pass', 'passed'), ('fail', 'failed'), ('unresolved', 'unresolved')):
            value = counts[state]
            if not value:
                continue
            fragment = 'observations' if page == 'behavior' else 'conformance-cases'
            target = f'/coverage/{page}?suite={key}&amp;state={state}#{fragment}'
            links.append(f'<a class="{state}-count" href="{target}">{value:,} {label}</a>')
        rows.append(f'<li><span>{escape(title)}</span><span>{" · ".join(links)}</span></li>')

    for key in RELATED.get(name, ()):
        profile = profiles()[key]
        row('behavior', key, profile['title'], Counter(item['status'] for item in profile['results']))
    for key in SAMPLES.get(name, ()):
        title, sample = samples()[key]
        row('conformance', key, title, {'pass': sample['passed'], 'fail': sample['failed'],
                                         'unresolved': sample['unresolved']})
    if not rows:
        return ''
    note = ''
    label = 'profile' if len(rows) == 1 else 'profiles'
    summary = f'{len(rows)} {label}'
    if name == 'typescript':
        failed = [r for r in profiles()['diagnostics']['results'] if r['status'] == 'fail']
        groups = Counter(behavior.diagnostic_difference(r) for r in failed)
        if groups:
            summary = f'<span class="fail-count">{len(failed):,} mismatches</span>'
            links = ''.join(f'<li>{behavior.link("diagnostics", f"{groups[key]:,} · {label}", key)}</li>'
                            for key, label in behavior.DIFFERENCES.items() if groups[key])
            note = (f'<p class="muted">The two compiler checks overlap. These {len(failed):,} '
                    'programs each appear once below, grouped by how Ziran differed from '
                    f'TypeScript.</p><ul>{links}</ul>')
    # A native details element keeps the disclosure keyboard operable without
    # script and collapses every row until the reader asks for it.
    return ('<details class="related-checks">'
            f'<summary>Related checks<span class="related-total">{summary}</span></summary>'
            f'<ul>{"".join(rows)}</ul>{note}</details>')


def link(name, text, **filters):
    query = escape(urlencode(filters))
    return f'<a href="/coverage/{name}?{query}#{name}-features">{escape(text)}</a>'


def count(name, number, label='', **filters):
    text = f'{number:,}{label}'
    return link(name, text, **filters) if number else text


def groups(name, suite, measured):
    groups = {}
    features = suite['features']

    def select(key, title, condition):
        indices = [i for i, feature in enumerate(features) if condition(feature)]
        if indices:
            groups[key] = {'title': title, 'indices': indices}

    if name == 'css':
        select('supports', 'properties checked by query in this inventory',
               lambda f: f['category'] == 'properties' and f['cases']
               and all(c.startswith(('supports-', 'query-')) for c in f['cases']))
    if name == 'html':
        select('handlers', 'handler declarations', lambda f: f['category'] == 'handlers'
               and f['cases'] and all(c.startswith('handler-content-') for c in f['cases']))
    if name == 'three':
        select('constants', 'constant exports', lambda f: f['category'] == 'Constants')
    if name == 'javascript':
        unresolved = {r['feature'] for r in suite['results'] if r['status'] == 'unresolved'}
        no_assertion = {r['feature'] for r in suite['results'] if str(r.get('expected')) == '0'}
        select('unresolved', 'without a reference result', lambda f: f['id'] in unresolved)
        select('zero', 'with zero reference assertions', lambda f: f['id'] in no_assertion)
        select('unsampled', 'unsampled files', lambda f: f['status'] == 'untested' and f['id'] not in unresolved)
    else:
        select('single', 'with one registered case', lambda f: len(f['cases']) == 1)
    if 'comparison' in measured:
        for key in ('regressed', 'recovered'):
            ids = set(measured['comparison'][key])
            select(key, f'with {key} cases', lambda f: ids.intersection(f['cases']))
    return groups


def depth(name, suite, measured):
    labels = [count(name, len(g['indices']), ' ' + g['title'], depth=key)
              for key,g in groups(name, suite, measured).items() if key not in ('regressed','recovered')]
    return '<p class="depth-links">' + ' · '.join(labels) + '</p>' if labels else ''


@lru_cache(maxsize=1)
def profiles():
    return behavior.load()


def overview(name, suite, measured):
    checks = []
    fidelity = []
    parity = []
    for key in RELATED.get(name, ()):
        if key not in profiles():
            continue
        result = profiles()[key]
        total = len(result['results'])
        passed = sum(row['status'] == 'pass' for row in result['results'])
        group = fidelity if key == 'rendering' else parity if key == 'checkout' else checks
        group.append(behavior.link(key, f'{result["title"]} · {passed:,}/{total:,} passed'))
    if name in ('html','css','javascript','typescript'):
        slug = 'test262' if name == 'javascript' else name
        checks.append(f'<a href="/coverage/conformance?suite={slug}&amp;state=all#conformance-cases">Independent sample</a>')
    related = ' · '.join(checks) if checks else 'No separate behavior profile for this inventory.'
    targets = ', '.join(escape(k) for k in suite['summary'].get('backends', {})) or 'No target breakdown'
    delta = behavior.change_text(measured.get('comparison'), lambda text,key: link(name, text, depth=key))
    return f'''<section class="evidence-depth" aria-label="Evidence beyond the inventory">
      <h2>What the cases cover</h2>
      <p><strong>Inventory targets</strong> · {targets}</p>
      <p><strong>Behavior</strong> · {related}</p>
      <p><strong>Rendering</strong> · {' · '.join(fidelity) or 'No separate pixel comparison.'}</p>
      <p><strong>Platform comparison</strong> · {' · '.join(parity) or 'No separate cross-platform run.'}</p>
      <p><strong>Changes</strong> · {delta}</p></section>'''


def record_comparison(name, data, suite, measured):
    old = data[name]
    baseline = data['measurements'][name]
    if baseline['generated_at'] == measured['generated_at']:
        if 'comparison' in baseline:
            measured['comparison'] = baseline['comparison']
        return
    if (old.get('inventory_version') == suite.get('inventory_version') and
            [s.get('sha256') for s in old['sources']] == [s.get('sha256') for s in suite['sources']]):
        measured['comparison'] = behavior.compare(old['results'], suite['results'], baseline['generated_at'])


def previous_run(name, suite, measured, git):
    """Seed a first comparison from the last distinct published measurement."""
    import json
    from datetime import datetime
    file = f'site/coverage/{name}.html'
    marker = '<script type="application/json" id="snapshot-data">'
    for commit in git('log', '-n', '40', '--format=%H', '--diff-filter=AM', '--', file).splitlines():
        source = git('show', f'{commit}:{file}')
        if marker not in source:
            continue
        old = json.loads(source.split(marker, 1)[1].split('</script>', 1)[0])
        if name not in old.get('measurements', {}):
            continue
        stamp = old['measurements'][name]['generated_at']
        if datetime.fromisoformat(stamp) >= datetime.fromisoformat(measured['generated_at']):
            continue
        record_comparison(name, old, suite, measured)
        return
