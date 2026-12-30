"""One Go inventory, backed by independent grammar and package measurements."""
from collections import Counter
from html import escape

import coverage_evidence as evidence
import coverage_validation as validation


def combine(grammar, libraries):
    version = grammar['inventory_version']
    if version != libraries['inventory_version']:
        raise ValueError('Go grammar and standard library versions differ')
    # refresh.go pins standard packages to the toolchain and external modules
    # to their own releases. A stale standard package must never disappear.
    packages = {}
    for source in libraries['sources']:
        path = source['name']
        if '.' in path.partition('/')[0]:
            continue
        if source['version'] != version:
            raise ValueError(f'Go version mismatch for {path}')
        packages[path] = source
    for suite in (grammar, libraries):
        validation.validate_scores(suite)
    features = grammar['features'] + [f for f in libraries['features'] if f['category'] in packages]
    ids = {f['id'] for f in features}
    results = grammar['results'] + [r for r in libraries['results'] if r['feature'] in ids]
    if len(ids) != len(features) or len({r['id'] for r in results}) != len(results):
        raise ValueError('Duplicate Go feature or case')
    tested = sum(f['status'] != 'untested' for f in features)
    cases = Counter(r['status'] for r in results)
    summary = dict(features=len(features), tested_features=tested, untested_features=len(features)-tested,
                   tested_feature_percent=round(100 * tested / len(features), 2), cases=len(results),
                   passed=cases['pass'], failed=cases['fail'], unresolved=cases['unresolved'],
                   case_pass_percent=round(100 * cases['pass'] / len(results), 2),
                   inventory_complete=all(f['status'] == 'pass' for f in features),
                   backends=validation.backends({'results': results}))
    return dict(name='go', inventory_version=version, features=features, results=results,
                summary=summary, sources=grammar['sources'] + list(packages.values()),
                categories={**grammar['categories'], **{k: v for k, v in libraries['categories'].items()
                                                       if k in packages}})


def breakdown(suite, grammar, libraries):
    rows = []
    for key, title, measured in [('grammar', 'Grammar', grammar), ('stdlib', 'Standard library', libraries)]:
        entries = [f for f in suite['features'] if (f['category'] == 'grammar') == (key == 'grammar')]
        passed = sum(f['status'] == 'pass' for f in entries)
        link = evidence.link('go', f'{title} · {passed:,} / {len(entries):,} passed', depth=key)
        rows.append(f'<li>{link} · {escape(measured["generated_at"][:10])}</li>')
    return '<ul class="depth-links">' + ''.join(rows) + '</ul>'
