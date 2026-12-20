"""Validate local measurements before publication. Preserve archived raw reports."""

from collections import Counter, defaultdict
from datetime import datetime, timezone
from hashlib import sha256
from html import escape
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]
FROZEN = {'java', 'javascript', 'python', 'typescript'}
FRONTENDS = FROZEN | {'c', 'lua'}
OUTCOMES = (('pass', 'passed'), ('fail', 'failed'), ('reject', 'rejected'),
            ('unresolved', 'unresolved'))


def backends(suite):
    # Older snapshots counted every non-failure, including rejection, as passed.
    totals = {}
    fields = dict(OUTCOMES)
    for result in suite['results']:
        for key, state in result.get('backends', {}).items():
            counts = totals.setdefault(key, Counter(passed=0, failed=0))
            counts[fields.get(state, 'unresolved')] += 1
    return {key: dict(value) for key, value in totals.items()}


def backend_table(suite, names, heading, label, count):
    totals = backends(suite)
    if not totals:
        return ''
    columns = [(state, field) for state, field in OUTCOMES
               if any(field in row for row in totals.values())]
    headers = ''.join(f'<th scope="col">{field.title()}</th>' for _, field in columns)
    rows = []
    for key, row in totals.items():
        cells = ''.join(f'<td>{count(suite["name"], row.get(field, 0), outcome=key + ":" + state)}</td>'
                        for state, field in columns)
        rows.append(f'<tr><th scope="row">{escape(names.get(key, key))}</th>{cells}</tr>')
    return (f'<h3>Execution backends</h3><div class="table-wrap"><table aria-label="{label} backend results">'
            f'<thead><tr><th scope="col">{heading}</th>{headers}</tr></thead><tbody>{"".join(rows)}</tbody></table></div>')


def corpus_counts(suite):
    sample = suite['sampling']
    eligible = len(suite['features'])
    excluded = sum(item['count'] for item in suite['excluded'])
    if (sample['eligible'] != eligible or sample['excluded_files'] != excluded
            or sample['selected'] != len(suite['results'])
            or sample['selected'] != min(sample['limit'], eligible)):
        raise ValueError('Inconsistent Test262 sample or exclusion counts')
    return eligible, excluded


def validate_scores(suite):
    name = suite['name']
    results, features, summary = suite['results'], suite['features'], suite['summary']
    inventory = json.loads((ROOT / 'tests/coverage' / name / 'inventory.json').read_text())
    definitions = [{k: v for k, v in f.items() if k not in ('status', 'cases')} for f in features]
    if (definitions != inventory['features'] or suite['sources'] != inventory['sources']
            or suite['excluded'] != inventory['excluded'] or not features or not results):
        raise ValueError(f'{name}: inventory mismatch or no observations')
    if name == 'javascript':
        corpus_counts(suite)
    ids = {f['id'] for f in features}
    cases = defaultdict(list)
    seen = set()
    for row in results:
        if not row['id'] or row['id'] in seen or row['feature'] not in ids:
            raise ValueError(f'{name}: duplicate or unmapped case')
        seen.add(row['id'])
        cases[row['feature']].append(row)
        targets = row.get('backends', {})
        states = set(targets.values())
        negative = name == 'typescript' and targets == {'reference': 'reject', 'ziran': 'reject'}
        required = {'zx', 'native', 'portable'}
        if name in {'java', 'python'}:
            required.add('compile')
        if name == 'python' and 'portable' not in targets:
            required.remove('portable')  # GUI cases run only on ZX and native.
        if name == 'c' and set(targets) == {'compile'}:
            required = {'compile'}  # Compiler diagnostics.
        if name == 'typescript' and 'reference' in targets:
            required = {'reference', 'ziran'}
        if row['status'] == 'pass' and set(targets) != required:
            raise ValueError(f'{name}: missing or unexpected execution targets')
        if (row['status'] not in {'pass', 'fail', 'unresolved'} or
                (row['status'] == 'pass' and states != {'pass'} and not negative)):
            raise ValueError(f'{name}: unsupported outcome for {row["id"]}')
    categories = defaultdict(Counter)
    for feature in features:
        members = cases[feature['id']]
        states = {row['status'] for row in members}
        status = ('untested' if not states - {'unresolved'} else
                  'pass' if states == {'pass'} else 'fail')
        if feature['status'] != status or feature['cases'] != [r['id'] for r in members]:
            raise ValueError(f'{name}: inconsistent feature {feature["id"]}')
        categories[feature['category']][status] += 1
    if set(categories) != set(suite['categories']):
        raise ValueError(f'{name}: category mismatch')
    for key, counts in categories.items():
        expected = dict(total=sum(counts.values()), tested=counts['pass'] + counts['fail'],
                        passing=counts['pass'], failing=counts['fail'], untested=counts['untested'])
        if any(suite['categories'][key].get(k) != v for k, v in expected.items()):
            raise ValueError(f'{name}: inconsistent category {key}')
    outcomes = Counter(r['status'] for r in results)
    untested = sum(c['untested'] for c in categories.values())
    expected = dict(features=len(features), cases=len(results), tested_features=len(features)-untested,
                    untested_features=untested, passed=outcomes['pass'], failed=outcomes['fail'],
                    inventory_complete=all(f['status'] == 'pass' for f in features), backends=backends(suite))
    for key, numerator, denominator in [
            ('tested_feature_percent', len(features) - untested, len(features)),
            ('case_pass_percent', outcomes['pass'], len(results))]:
        expected[key] = round(100 * numerator / denominator, 2)
    if (summary.get('unresolved', 0) != outcomes['unresolved'] or
            any(summary.get(k) != v for k, v in expected.items())):
        raise ValueError(f'{name}: inconsistent summary')


def validate(report, suite, baseline, current):
    name = suite['name']
    stamp = datetime.fromisoformat(report['generated_at'])
    if (report['format'] != 1 or stamp.tzinfo is None or stamp > datetime.now(timezone.utc)
            or report['commit'] != baseline['commit'] or name != baseline['suite']
            or baseline != current or not baseline['inputs']):
        raise ValueError(f'{name}: invalid date, stale checkout or changed measurement inputs')
    if name in FROZEN and not suite.get('measurement'):
        raise ValueError(f'{name}: missing frozen artifacts')
    if name in FRONTENDS:
        validate_scores(suite)


def provenance(suite, measured):
    commit = measured['commit']
    inputs = measured.get('inputs', [])

    def changed(item):
        path = (ROOT / item['path']).resolve()
        if not path.is_relative_to(ROOT):
            return True
        return not path.is_file() or sha256(path.read_bytes()).hexdigest() != item['sha256']
    status = 'Saved run · current inputs unverified'
    if any(changed(item) for item in inputs):
        status = 'Stale run · source inputs changed'
    freeze = measured.get('freeze', {})
    artifacts = freeze.get('artifacts', {})
    measurement = suite.get('measurement', {})
    if bool(freeze) != bool(measurement):
        raise ValueError('Incomplete frozen evidence')
    if freeze:
        capture = measurement.get('capture')
        encoded = json.dumps(capture, separators=(',', ':'), ensure_ascii=False).encode()
        if (freeze != {k: v for k, v in measurement.items() if k != 'capture'}
                or capture != dict(suite=suite['name'], commit=commit, inputs=inputs)
                or sha256(encoded).hexdigest() != freeze['capture_sha256']
                or not freeze['artifacts_stable'] or not freeze['validated_before_and_after_freeze']
                or not all(re.fullmatch('[a-f0-9]{64}', v) for v in artifacts.values())):
            raise ValueError(f'Inconsistent frozen evidence for {suite["name"]}')
    tools = ' · '.join(f'{key.title()} <code>{artifacts[key][:12]}</code>' if key in artifacts
                       else f'{key.title()} hash unavailable' for key in ('compiler', 'runner'))
    scope = ''
    if suite['name'] == 'javascript':
        eligible, excluded = corpus_counts(suite)
        total = eligible + excluded
        scope = (f'<p><strong>Test262 · {total:,} JavaScript files</strong><br>'
                 f'{excluded:,} of {total:,} excluded · {eligible:,} eligible for strict SameValue checks · '
                 f'{suite["sampling"]["selected"]:,} selected. The chart covers eligible files only.</p>')
    if suite['name'] == 'typescript':
        scope = '<p>The <a href="/coverage/behavior">diagnostic chart</a> uses a separate saved run.</p>'
    return (f'<p><strong>{status}</strong> · {escape(measured["generated_at"][:10])} · '
            f'<code>{escape(commit[:12])}</code><br>{tools}</p>{scope}'
            '<p>These checks measure behavior. Portable adapter support is unverified. '
            '<a href="/coverage/method">How to read the evidence</a></p>')


def validate_publication(report):
    # Called before registry credentials are read. No network access is needed.
    import site_coverage as site
    suites = report['suites']
    if (len(suites) != len(site.SUITES) or {s['name'] for s in suites} != set(site.SUITES)
            or report['commit'] != site.git('rev-parse', 'HEAD')):
        raise ValueError('Incomplete coverage or stale checkout')
    for suite in suites:
        name = suite['name']
        if suite['summary'].get('backends', {}) != backends(suite):
            raise ValueError(f'{name}: backend totals disagree with observations')
        if name in FRONTENDS:
            frozen = site.validated_capture(suite)
            if name in FROZEN and not frozen:
                raise ValueError(f'{name}: missing frozen artifacts')
            if frozen:
                validate(report, suite, frozen, site.capture(name))
            else:
                # The live C and Lua runners have no artifact freeze. Only their
                # behavior scores can be checked against the clean publish tree.
                validate_scores(suite)
