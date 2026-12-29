"""Mode-specific x86 inventory and reusable coverage reports for native APIs."""
from collections import Counter
from html import escape

MODES = {'x86-64': 64, 'x86-32': 32, 'x86-16': 16}
TOTALS = {64: 4690, 32: 4169, 16: 4169}
REFERENCE = 'https://github.com/icedland/iced/blob/v1.21.0/src/UnitTests/Intel/Encoder/OpCodeInfos.txt'
STATES = ('pass', 'fail', 'untested')


def validate(suite):
    features, results = suite['features'], suite['results']
    observed = {row['id']: row['status'] for row in results}
    if not features or len({f['id'] for f in features}) != len(features) or len(observed) != len(results):
        raise ValueError('Empty inventory or duplicate feature or case ID')
    if set(observed.values()) - {'pass', 'fail'} or set(observed) != {c for f in features for c in f['cases']}:
        raise ValueError('Invalid or missing case evidence')
    for feature in features:
        states = [observed[c] for c in feature['cases']]
        status = 'untested' if not states else 'fail' if 'fail' in states else 'pass'
        if feature['status'] != status:
            raise ValueError(f'Unsupported result for {feature["id"]}')
    suite['categories'] = sorted({row['category'] for row in features})
    suite['summary'] = {'features': len(features)}


def report(site, catalog, key, suite, category, title, scope, reference, note, command, *, related=(), details=''):
    validate(suite)
    counts = site.catalog_counts(key, suite)
    catalog[key] = site.catalog_card(key, title, counts, category=category, scope=scope,
        examples=site.examples_link(key),
        tag_anchor=site.reference_tag_anchor(key, reference, title), url='/coverage/' + key,
        link=lambda state, text: site.evidence_ui.link(key, text, state=state),
        blob=' '.join((key, title, category, scope, site.REFERENCE_TAGS[key])))
    links = ''.join(f'<a href="{escape(url)}">{escape(label)}</a>' for label, url in related)
    rows = []
    for group in suite['categories']:
        totals = Counter(f['status'] for f in suite['features'] if f['category'] == group)
        cells = ''.join(f'<td data-label="{label}">{site.evidence_ui.count(key, totals[s], state=s, category=group)}</td>'
                        for s, label in zip(STATES, ('Passed', 'Failing', 'Untested')))
        rows.append(f'<tr><th scope="row">{escape(group)}</th>{cells}</tr>')
    content = f'''<section><div class="suite-overview"><div><h1>{escape(title)}</h1>
      <p><strong>{counts[0]:,} / {sum(counts):,} passed</strong> · {escape(scope)} · {escape(suite['utc'])}</p>
      <p>{escape(note)}</p>
      <nav class="report-links"><a href="/coverage?category={category}">{category}</a>
      <a href="{escape(reference)}">{escape(site.REFERENCE_TAGS[key])} reference</a>{links}</nav></div>
      {site.coverage_ring(key, title, counts)}</div>
      <div class="table-wrap"><table class="inventory"><thead><tr><th scope="col">Group</th>
      <th scope="col">Passed</th><th scope="col">Failing</th><th scope="col">Untested</th></tr></thead>
      <tbody>{''.join(rows)}</tbody></table></div>
      {site.explorer(key, suite, {}, label=title, units='entries')}
      {details}<h2>Reproduce locally</h2><pre><code>{escape(command)}</code></pre></section>'''
    site.write_page(key, title + ' coverage', scope, content, {key: suite, 'groups': {}})
    return counts


def render(site, catalog, key, suite):
    bits = MODES[key]
    if suite['bits'] != bits or len(suite['features']) != TOTALS[bits]:
        raise ValueError(f'Incomplete x86 inventory for {bits}-bit mode')
    for row in suite['features']:
        if row['cases'] and row['cases'] != [row['id'] + '/' + s for s in ('AT&T', 'Intel')]:
            raise ValueError('Each tested form needs both syntaxes')
    note = ('Each entry counts one instruction form defined for this mode by iced-x86 1.21.0. '
            'A pass requires both AT&T and Intel syntax to produce the reference opcode and operands. '
            'For forms without a single decoded instruction, the emitted bytes must match the independent encoder. '
            'Each test samples one operand combination and checks the object without executing the instruction. '
            'A memory operand distinguishes direction when available. EVEX and MVEX cases specify the encoding explicitly. Unnamed KNC operations use the opcode suffix from iced.')
    if bits != 64:
        note += (f' Every source starts in .code{bits} mode inside an ELF64 object. A rejected mode directive '
                 'fails the build before the instruction is reached. This test does not measure ELF32 linking.')
    if not suite['results']:
        note += ' This mode has inventory data only. No assembly results have been recorded.'
    return report(site, catalog, key, suite, 'Assembly', f'x86 · {bits}-bit', 'Instruction forms',
                  REFERENCE, note, 'uv run --no-project --with iced-x86==1.21.0 --with pyelftools==0.32 python -B tests/coverage/assembly/run.py')


def refresh(site, catalog):
    for key in MODES:
        render(site, catalog, key, site.read_snapshot(key)[key])
