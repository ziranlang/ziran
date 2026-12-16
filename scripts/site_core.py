#!/usr/bin/env python3
"""Render the SDK dependency graph and attach separately measured benchmarks."""
from html import escape
import json
import re
from statistics import median
import subprocess
import sys

from site_header import site_header
from site_core_links import REPORTS
from site_core_docs import EXAMPLES, NOTES, EXAMPLE_SOURCES
from site_assets import SITE, version_assets

ROOT = SITE.parent
sys.path.insert(0, str(ROOT / 'tools'))
from core_modules import CORE, LANGUAGES, catalog, inspect, library_examples

GIT = 'https://git.waozi.xyz/ziran/'
SDK = GIT + 'ziran/src/branch/master/'
BENCH = SDK + 'tests/benchmarks/core/'
# The descriptions name exactly what the direct check and the separate
# adapter client exercise. Neither is an inventory of every public operation.
BENCHMARKS = {
    'bytes': ('Binary formats', 'Base64, IEEE 754 floats, byte order and percent encoding',
              'Checked all 65,536 binary16 bit patterns across byte orders, including NaNs.',
              'struct.pack', 'Pack half, double and single precision numbers in big-endian order.'),
    'color': ('Color conversion', 'RGB, HSV, HLS and YIQ conversion',
              'Round-tripped 1,000 RGB samples through three color spaces within 10⁻¹² per channel.',
              'colorsys.rgb_to_hsv', 'Convert a red-channel gradient to HSV and compare rounded channels.'),
    'crypto': ('Hashing', 'MD5, SHA-1, SHA-2 and HMAC',
               'Compared all 64 bytes of SHA-512 for “abc” with Python hashlib. This is a single test vector.',
               'random.seed', 'Hash Unicode seeds and draw a 32-bit value from each resulting random stream.'),
    'csv': ('Delimited text', 'CSV and TSV parsing, quoting and formatting',
            'Called the C parser directly in ZX and verified quoted commas, doubled quotes, CRLF and a trailing empty field.',
            'csv.reader', 'Read four fields per record, including embedded commas and doubled quotes.'),
    'math': ('Linear algebra', 'Matrix products, LU factorization, QR and SVD',
             'Checked determinants and solved 65 two-by-two systems with pivoted LU within 10⁻¹⁰.',
             'numpy.linalg.det', 'Calculate and round determinants for a series of three-by-three matrices.'),
    'statistics': ('Statistical methods', 'Covariance, density kernels and MT19937',
                   'Checked a symmetric correlation matrix with perfect negative correlation and the first MT19937 word for seed 42.',
                   'statistics.covariance', 'Calculate sample covariance for paired observations and compare the scaled results.'),
    'text': ('Text processing', 'URI resolution, UTF-8, regular expressions and string building',
             'Checked URI component boundaries and resolved a path containing both parent and current directory segments.',
             'urllib.parse.urljoin', 'Resolve relative references with a query and fragment against an HTTPS base.'),
    'time': ('Calendar arithmetic', 'Gregorian dates, weekdays and ordinal conversion',
             'Round-tripped all 3,652,059 dates in years 1–9999 and checked their weekdays and Unix day offsets.',
             'datetime.date', 'Compare March 1 ordinals and weekdays at 25-year intervals starting in 1800.'),
    'zip': ('Compression', 'DEFLATE, gzip and CRC-32 checksums',
            'Verified the CRC-32 check value for “123456789” in one pass and in two successive chunks.',
            'zlib.crc32', 'Compute the CRC-32 checksum of a nine-byte message with different starting values.')
}


def links(names):
    def anchor(name):
        url = '/core/' + name if name in CORE else (
            '/coverage/' + REPORTS[name] if name in REPORTS else GIT + name)
        return f'<a href="{url}">{escape(name)}</a>'
    return ' '.join(map(anchor, names))


def reference(name, manifest, examples, api, revision):
    featured, title, explanation, result = EXAMPLES[name]
    path = EXAMPLE_SOURCES.get(name, f'examples/core/{name}.ts')
    source = (ROOT / path).read_text().strip()
    command = f'./ziran run {path}'
    if name == 'namespace':
        command = 'ZX_NAMESPACE_ROOT="$PWD" ' + command
    rows = []
    for entry, paths in sorted(examples, key=lambda pair: pair[0] != f'{name}/{featured}'):
        module, key = entry.split('/')
        file = manifest['entries'][key]['source']
        url = f'{GIT}{module}/src/commit/{revision}/{file}'
        values = api[entry]['values']
        signatures = '\n'.join(values)
        names = ', '.join(v.split(':', 1)[0] for v in values)
        types = '\n\n'.join(api[entry]['types'])
        definitions = (f'<details><summary>Type definitions</summary><pre><code class="language-typescript">{escape(types)}</code></pre></details>' if types else '')
        languages = ' '.join(f'<a href="{SDK}{escape(paths[lang])}">{label}</a>' for lang, label in LANGUAGES.items())
        opened = ' open' if key == featured else ''
        rows.append(f'''<details class="entry" id="api-{key}"{opened}>
        <summary><code>{entry}</code><span>{escape(names)}</span></summary>
        <p>{escape(NOTES[entry])}</p>
        <pre class="signatures"><code class="language-typescript">{escape(signatures)}</code></pre>
        {definitions}<p><a href="{url}">Source · {escape(file)} ↗</a></p>
        <div class="tags">Examples {languages}</div></details>''')
    return f'''<section id="example"><p class="eyebrow">Worked example · TypeScript</p><h2>{escape(title)}</h2>
    <div class="walkthrough"><div><pre><code class="language-typescript">{escape(source)}</code></pre>
    <a href="{SDK}{path}">Open source ↗</a> · <a href="#api">API reference ↓</a></div>
    <div><h3>Run from the SDK root</h3><pre><code class="language-bash">{escape(command)}</code></pre>
    <h3>Expected output</h3><pre class="result"><code>{escape(result)}</code></pre><p>{escape(explanation)}</p></div></div></section>
    <section id="api" class="reference"><h2>API reference</h2>
    <p class="muted">TypeScript signatures for the shared SDK. Open an entry for its types, source and examples in six languages.</p>
    {''.join(rows)}</section>'''


def check_examples():
    import os
    from tempfile import TemporaryDirectory
    for name, (_, _, _, expected) in EXAMPLES.items():
        with TemporaryDirectory() as root:
            result = subprocess.run(['./ziran', 'run', EXAMPLE_SOURCES.get(name, f'examples/core/{name}.ts')], cwd=ROOT,
                                    env={**os.environ, 'ZX_NAMESPACE_ROOT': root},
                                    stdout=subprocess.PIPE, text=True, check=True, timeout=120)
            if result.stdout != expected + '\n':
                raise ValueError(f'{name} example produced {result.stdout!r}, expected {expected!r}')
            print(f'{name} example passed', flush=True)


def page(name, title, description, body):
    path = '/core' + ('/' + name if name else '')
    output = SITE / (path[1:] + '.html')
    output.parent.mkdir(exist_ok=True)
    script = '' if name else '<script defer src="/assets/core.js"></script>'
    output.write_text(f'''<!doctype html>
<html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="color-scheme" content="light dark"><meta name="description" content="{escape(description)}">
<link rel="canonical" href="https://ziran-lang.org{path}">
<link rel="icon" href="/assets/logo-capybara.png" type="image/png"><title>{escape(title)} · Ziran</title>
<script src="/assets/header.js"></script><link rel="stylesheet" href="/assets/header.css">
<link rel="stylesheet" href="/assets/coverage.css"><link rel="stylesheet" href="/assets/core.css">{script}
</head><body><a class="skip" href="#main">Skip to content</a>{site_header(path)}
<main id="main">{body}</main>
<footer><a href="/coverage">Compatibility coverage</a><a href="/modules">Module inventory</a>
<a href="/assets/core-results.json" download>Download measurements</a><a href="#main">Back to top ↑</a></footer>
</body></html>''')
    return output


def timing(row, key):
    return median(row['timings'][key]['samples_ms'])


def overview(data, graph, manifests):
    consumers = sorted({c for item in graph.values() for c in item['consumers']})
    options = ''.join(f'<option>{escape(c)}</option>' for c in consumers)
    cards = []
    for name in CORE:
        intro = escape(manifests[name]['description'])
        users = graph[name]['consumers']
        title = escape(EXAMPLES[name][1])
        cards.append(f'''<a class="module" href="/core/{name}" data-consumers="{' '.join(users)}">
          <div class="module-name"><h2>{name}</h2><span aria-hidden="true">↗</span></div>
          <p>{intro}</p>
          <div class="probe">{title}</div></a>''')
    return page('', 'Core modules', 'Browse shared C99 modules, runnable examples and SDK API references.', f'''
    <header class="intro-band"><div><p class="eyebrow">Ziran SDK · C99</p><h1>Core modules</h1>
    <p>Explore {len(CORE)} shared C99 modules. Open a module for a runnable example, API signatures and source code.</p></div>
    <div class="route"><p class="eyebrow">One shared implementation</p>
    <div><a href="/coverage/struct">struct</a><a href="/coverage/numpy">NumPy</a></div>
    <svg viewBox="0 0 240 30" width="240" height="30" aria-hidden="true"><path d="M60 0v6q0 8 8 8h104q8 0 8-8V0M120 14v15m-5-5 5 5 5-5" fill="none" stroke="currentColor" stroke-width="1.5"/></svg>
    <a href="/core/bytes">bytes · IEEE 754</a></div></header>
    <div class="controls"><h2>Shared implementations</h2>
    <div class="selection" hidden><label for="consumer">Used by</label><select id="consumer"><option value="">All packages</option>{options}</select>
    <output id="count" aria-live="polite">{len(CORE)} modules</output></div></div>
    <div class="directory">{''.join(cards)}</div>
    <section class="notes contribute"><h2>Adding a module</h2>
    <p>Start with the <a href="{SDK}modules/compatibility.md">contributor guide</a>. Dependencies come from SDK manifests and source imports. The {len(data['cases'])} benchmark reports compare the same ZX image on Linux and in Chromium.</p>
    <p>Benchmarks from {data['measured'][:10]} UTC · <a href="{BENCH}">Measurement method and source</a></p></section>''')


def detail(name, data, graph, manifest, docs, revision):
    users = graph['consumers']
    reports = sorted({REPORTS[u] for u in users + [name] if u in REPORTS})
    related = ' '.join(f'<a href="/coverage/{key}">{key}</a>' for key in reports)
    connections = f'''<section class="connections"><div><h2>Used by {len(users)} {'package' if len(users)==1 else 'packages'}</h2>
    <div class="tags">{links(users) or 'No SDK packages import this module directly.'}</div></div>
    <div><h2>Direct dependencies</h2><div class="tags">{links(graph['requires']) or 'No other SDK module required.'}</div></div></section>
    <section class="notes"><h2>Related compatibility reports</h2><div class="tags">{related or '<a href="/coverage">All compatibility reports</a>'}</div></section>'''
    file = CORE[name]
    if name not in BENCHMARKS:
        intro = manifest['description']
        return page(name, f'{name} · Core modules', intro, f'''
        <header class="intro-band"><div><a href="/core">← Core modules</a>
        <h1>{name}</h1><p>{escape(intro)}</p></div><div class="source"><p class="eyebrow">C99 source</p>
        <a href="{GIT}{name}/src/branch/master/{file}">{file} ↗</a>
        <a href="{GIT}{name}/src/branch/master/zx-package.json">Package manifest ↗</a></div></header>
        {docs}{connections}''')
    row = data['cases'][name]
    topic, scope, direct, client, workload = BENCHMARKS[name]
    intro = manifest['description']
    measured_revision = data['revisions'][name]
    source = f'{GIT}{name}/src/commit/{revision}/{file}'
    reference = f'CPython {data["python"]}' + (f' + NumPy {data["numpy"]}' if name == 'math' else '')
    check = 'direct-csv.c' if name == 'csv' else 'direct.c'
    times = {'ZX interpreter':timing(row,'zx'), 'CPython':timing(row,'reference')}
    bars = ''.join(f'<div class="bar"><span>{label}</span><div><i style="width:{100 * ms / max(times.values()):.3f}%"></i></div><b>{ms:.2f} ms</b></div>' for label,ms in times.items())
    return page(name, f'{name} · Core modules', intro, f'''
    <header class="intro-band"><div><a href="/core">← Core modules</a>
    <h1>{name}</h1><p>{escape(intro)}</p></div><div class="source"><p class="eyebrow">Benchmark · {topic}</p>
    <a href="{source}">{file} ↗</a><a href="{GIT}{name}/commit/{revision}">Revision {revision[:9]}</a></div></header>
    {docs}
    <div class="panels"><section><h2>Correctness</h2><p>{escape(scope)}</p>
    <h3><span class="check">✓</span> Direct {'C99 on ZX' if name=='csv' else 'native C99'} check</h3><p>{direct}</p>
    <h3><span class="check">✓</span> <code>{client}</code></h3><p>{workload}</p>
    <p>All 16 outputs matched {reference} on Linux ZX and in Chromium {data['browser']} using the same image.</p>
    <details><summary>Show the 16 matching outputs</summary><pre>{escape(row['stdout'])}</pre></details>
    <p class="sources"><a href="{BENCH}{check}">Direct check</a> · <a href="{BENCH}clients/{name}.py">Python workload</a></p></section>
    <section><h2>Client performance</h2><p class="muted">Median launch to exit · lower is faster</p>
    <div class="bars">{bars}</div>
    <p>Nine fresh Linux processes per runtime, including startup, imports and the full workload. Compilation is excluded.</p>
    <dl><div><dt>ZX peak RSS</dt><dd>{row['timings']['zx']['peak_rss_kib']/1024:.2f} MiB</dd></div>
    <div><dt>CPython peak RSS</dt><dd>{row['timings']['reference']['peak_rss_kib']/1024:.2f} MiB</dd></div>
    <div><dt>ZX object allocations</dt><dd>{row['heap']['allocated_objects']:,}</dd></div>
    <div><dt>ZX peak objects</dt><dd>{row['heap']['peak_objects']:,}</dd></div></dl>
    <small>Memory covers the whole client process. ZX object counts come from a separate profiling run.</small></section></div>
    {connections}
    <section class="notes"><h2>Benchmark environment</h2>
    <p>{data['measured'][:10]} UTC · Linux {data['machine']} · {escape(data['cpu'])} · <a href="{BENCH}">Method</a> · <a href="{GIT}{name}/commit/{measured_revision}">Measured revision {measured_revision[:9]}</a></p>
    <details><summary>ZX image SHA-256</summary><code>{row['image_sha256']}</code></details></section>''')


def render():
    data = json.loads((SITE / 'assets/core-results.json').read_text())
    index = subprocess.check_output(['git', 'ls-files', '--stage', '--', 'modules'], cwd=ROOT, text=True)
    pins = {row.split('\t')[1].removeprefix('modules/'): row.split()[1]
            for row in index.splitlines() if row.startswith('160000 ')}
    manifests = catalog(pins)
    examples = library_examples(manifests, core_only=True)
    graph = inspect(manifests, pins=pins)
    entries = {f'{name}/{key}': f"modules/{name}/{row['source']}" for name in CORE
               for key, row in manifests[name]['entries'].items() if row['kind'] == 'library'}
    if CORE.keys() != EXAMPLES.keys() or entries.keys() != NOTES.keys():
        raise ValueError(f'Update worked examples and API notes: {CORE.keys() ^ EXAMPLES.keys()}, {entries.keys() ^ NOTES.keys()}')
    for name, (key, *_) in EXAMPLES.items():
        if f'{name}/{key}' not in entries:
            raise ValueError(f'Unknown featured API: {name}/{key}')
    api = json.loads(subprocess.check_output(['node', 'scripts/site_core_api.mjs'], cwd=ROOT,
                     input=json.dumps({'entries': entries, 'pins': pins}), text=True))
    if data['cases'].keys() != BENCHMARKS.keys() or not BENCHMARKS.keys() <= CORE.keys():
        raise ValueError('Check the core module inventory')
    if REPORTS.keys() - manifests.keys():
        raise ValueError(f'Unknown report consumers: {REPORTS.keys() - manifests.keys()}')
    for name, row in data['cases'].items():
        if (row['image_sha256'] != row['web']['client-web.zx'] or len(row['stdout'].splitlines()) != 16
                or any(len(row['timings'][k]['samples_ms']) != 9 for k in ('zx', 'reference'))):
            raise ValueError(f'Incomplete measurement for {name}')
    pages = [overview(data, graph, manifests)]
    for name in CORE:
        docs = reference(name, manifests[name], examples[name], api, pins[name])
        pages.append(detail(name, data, graph[name], manifests[name], docs, pins[name]))
    sitemap = SITE / 'sitemap.xml'
    xml = re.sub(r'  <url><loc>https://ziran-lang.org/core(?:/[^<]+)?</loc></url>\n', '', sitemap.read_text())
    marker = '  <url><loc>https://ziran-lang.org/modules</loc></url>\n'
    entries = ''.join(f'  <url><loc>https://ziran-lang.org/{p.relative_to(SITE).with_suffix("")}</loc></url>\n' for p in pages)
    if marker not in xml:
        raise ValueError('Missing module inventory in sitemap')
    sitemap.write_text(xml.replace(marker, marker+entries))
    version_assets(pages)
    subprocess.run([ROOT / 'node_modules/.bin/prettier', '--write', *pages], check=True)


if __name__ == '__main__':
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check-examples', action='store_true', help='run every worked example and compare its output')
    if parser.parse_args().check_examples:
        check_examples()
    else:
        render()
