#!/usr/bin/env python3
"""Render the C99 core modules directory with six-language examples and real APIs."""
from html import escape
import json
import os
import re
from statistics import median
import subprocess
import sys
from tempfile import TemporaryDirectory

from site_header import site_header
from site_core_links import REPORTS
from site_core_docs import CATEGORIES, EXAMPLES, NOTES, PYTHON_ADAPTERS
from site_assets import SITE, version_assets

ROOT = SITE.parent
sys.path.insert(0, str(ROOT / 'tools'))
from core_modules import CORE, LANGUAGES, catalog, inspect, library_examples

GIT = 'https://git.waozi.xyz/ziran/'
SDK = GIT + 'ziran/src/branch/master/'
BENCH = SDK + 'tests/benchmarks/core/'

EXAMPLE_TABS = [
    ('ts', 'TypeScript', 'main.ts', 'typescript'),
    ('js', 'JavaScript', 'main.js', 'javascript'),
    ('c99', 'C99', 'main.c', 'c'),
    ('lua', 'Lua', 'main.lua', 'lua'),
    ('python', 'Python', 'main.py', 'python'),
    ('java', 'Java', 'Main.java', 'java'),
]

CATEGORY_ORDER = [
    'Encoding & crypto',
    'Data formats',
    'Math & time',
    'Text & UI',
    'Vision & codes',
    'Network & system',
]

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


def slugify(text):
    return re.sub(r'[^a-z0-9]+', '-', text.lower()).strip('-')


def parse_c_header(source):
    """Extract real C99 typedef enums/structs and function prototypes from a pinned header."""
    cleaned = re.sub(r'/\*.*?\*/', '', source, flags=re.S)
    cleaned = re.sub(r'//[^\n]*', '', cleaned)
    types = []
    errors = []
    functions = []
    seen_funcs = set()

    # Extract top-level typedef enum / typedef struct / enum blocks (skip large lookup tables).
    i = 0
    n = len(cleaned)
    while i < n:
        m = re.match(r'\s*(typedef\s+(?:struct|enum|union)|enum)\b', cleaned[i:])
        if m:
            start = i + m.start(1)
            brace = cleaned.find('{', start)
            semi = cleaned.find(';', start)
            if brace != -1 and (semi == -1 or brace < semi):
                depth = 0
                j = brace
                while j < n:
                    if cleaned[j] == '{':
                        depth += 1
                    elif cleaned[j] == '}':
                        depth -= 1
                        if depth == 0:
                            end = cleaned.find(';', j)
                            if end != -1:
                                block = cleaned[start:end + 1].strip()
                                if len(block) <= 1400 and block.count('\n') <= 32:
                                    types.append(block)
                                    if 'enum' in m.group(1) and any(
                                        tok in block.lower()
                                        for tok in ('err', 'fail', 'invalid', 'bad_', 'limit', 'status')
                                    ):
                                        errors.append(block)
                                i = end + 1
                                break
                    j += 1
                else:
                    i = brace + 1
                continue
        next_nl = cleaned.find('\n', i)
        i = n if next_nl == -1 else next_nl + 1

    # Extract top-level function definitions and prototypes outside braces.
    depth = 0
    buf = []
    for line in cleaned.splitlines():
        stripped = line.strip()
        if not stripped or stripped.startswith('#'):
            if depth == 0:
                buf.clear()
            continue
        if depth == 0:
            buf.append(stripped)
            joined = ' '.join(buf)
            if '{' in stripped or ';' in stripped:
                head = joined.split('{', 1)[0].split(';', 1)[0].strip()
                if (
                    '(' in head
                    and ')' in head
                    and not head.startswith(('typedef', 'struct', 'enum', 'union', 'if', 'for', 'while', 'switch', 'return'))
                    and '=' not in head.split('(', 1)[0]
                ):
                    sig = re.sub(r'\s+', ' ', head).strip() + ';'
                    if sig not in seen_funcs and len(sig) <= 220:
                        seen_funcs.add(sig)
                        functions.append(sig)
                buf.clear()
        depth += line.count('{') - line.count('}')
        if depth < 0:
            depth = 0

    return {'types': types, 'errors': errors, 'functions': functions}


def read_headers(name, manifest, revision):
    """Read and parse public C99 headers declared in the pinned module manifest."""
    include = list(manifest.get('hosts', {}).get('include', []))
    core_file = CORE[name]
    if core_file.endswith('.h') and core_file not in include:
        include.insert(0, core_file)
    parsed = []
    folder = ROOT / 'modules' / name
    for header in include:
        if not header.endswith('.h'):
            continue
        try:
            text = subprocess.check_output(
                ['git', '-C', folder, 'show', f'{revision}:{header}'],
                text=True,
                stderr=subprocess.DEVNULL,
            )
        except subprocess.CalledProcessError:
            continue
        info = parse_c_header(text)
        if info['functions'] or info['types']:
            parsed.append((header, info))
    return parsed


def example_path(name, filename):
    return f'examples/core/{name}/{filename}'


def example_command(name, filename):
    cmd = f'./ziran run {example_path(name, filename)}'
    if name == 'namespace':
        return 'ZX_NAMESPACE_ROOT="$PWD" ' + cmd
    return cmd


def workbench(name):
    _, title, explanation, expected = EXAMPLES[name]
    buttons = []
    panels = []
    for idx, (lang_id, label, filename, prism_lang) in enumerate(EXAMPLE_TABS):
        rel = example_path(name, filename)
        source = (ROOT / rel).read_text().strip()
        cmd = example_command(name, filename)
        adapter = PYTHON_ADAPTERS.get(name, '') if lang_id == 'python' else ''
        note = f'Via Python {adapter} module' if adapter else ''
        selected = 'true' if idx == 0 else 'false'
        tabindex = '0' if idx == 0 else '-1'
        hidden = '' if idx == 0 else ' hidden'
        buttons.append(
            f'<button type="button" role="tab" id="tab-{lang_id}" '
            f'aria-selected="{selected}" aria-controls="panel-{lang_id}" '
            f'tabindex="{tabindex}" data-lang="{lang_id}" '
            f'data-command="{escape(cmd)}" data-source="{SDK}{escape(rel)}" '
            f'data-file="{escape(filename)}" data-note="{escape(note)}">{label}</button>'
        )
        panels.append(
            f'<div role="tabpanel" id="panel-{lang_id}" aria-labelledby="tab-{lang_id}"{hidden}>'
            f'<pre><code class="language-{prism_lang}">{escape(source)}</code></pre></div>'
        )
    first_cmd = example_command(name, EXAMPLE_TABS[0][2])
    first_src = f'{SDK}{example_path(name, EXAMPLE_TABS[0][2])}'
    return f'''<section id="example" class="workbench-section">
    <div class="section-head"><div><p class="eyebrow">Runnable examples · 6 languages</p>
    <h2>{escape(title)}</h2></div>
    <span class="verified-pill"><span class="check" aria-hidden="true">✓</span> Verified in all 6 frontends</span></div>
    <div class="workbench" data-module="{name}">
      <div class="code-studio">
        <div class="studio-bar">
          <div class="lang-tabs" role="tablist" aria-label="Example language">{''.join(buttons)}</div>
          <div class="studio-actions">
            <button type="button" class="copy-btn" data-copy>Copy</button>
            <a class="source-link" data-source-link href="{first_src}">Source ↗</a>
          </div>
        </div>
        <div class="studio-panels">{''.join(panels)}</div>
      </div>
      <div class="run-panel">
        <div class="run-block">
          <div class="run-label"><span>Run from SDK root</span><span class="adapter-badge" data-lang-note hidden></span></div>
          <pre class="cmd"><code class="language-bash" data-run-cmd>{escape(first_cmd)}</code></pre>
        </div>
        <div class="run-block">
          <div class="run-label"><span>Verified output</span><span class="muted">Identical across all 6 languages</span></div>
          <pre class="result"><code>{escape(expected)}</code></pre>
        </div>
        <p class="example-caption">{escape(explanation)}</p>
      </div>
    </div></section>'''


def reference(name, manifest, examples, api, revision, headers):
    featured = EXAMPLES[name][0]
    total_fns = 0
    total_types = 0
    rows = []
    for entry, paths in sorted(examples, key=lambda pair: pair[0] != f'{name}/{featured}'):
        module, key = entry.split('/')
        file = manifest['entries'][key]['source']
        url = f'{GIT}{module}/src/commit/{revision}/{file}'
        info = api[entry]
        values = info['values']
        fns = info.get('functions', [])
        consts = info.get('constants', [])
        types = info.get('types', [])
        errors = info.get('errors', [])
        total_fns += len(fns) + len(consts)
        total_types += len(types)

        signatures = '\n'.join(values)
        names = ', '.join(v.split(':', 1)[0] for v in values)
        search_text = f'{entry} {names} {NOTES[entry]}'.lower()
        definitions = (
            f'<div class="api-sub"><h3>Types</h3>'
            f'<pre><code class="language-typescript">{escape(chr(10).join(types))}</code></pre></div>'
            if types else ''
        )
        error_block = (
            '<div class="api-sub"><h3>Errors &amp; failure results</h3><ul class="error-list">'
            + ''.join(f'<li><code>{escape(err)}</code></li>' for err in errors)
            + '</ul></div>'
            if errors else ''
        )
        languages = ' '.join(
            f'<a href="{SDK}{escape(paths[lang])}">{label}</a>'
            for lang, label in LANGUAGES.items()
        )
        opened = ' open' if key == featured or len(examples) <= 2 else ''
        count_label = f'{len(values)} export' + ('' if len(values) == 1 else 's')
        rows.append(f'''<details class="entry" id="api-{key}" data-api-search="{escape(search_text)}"{opened}>
        <summary><div class="entry-title"><code>{entry}</code><span class="entry-count">{count_label}</span></div>
        <span class="entry-symbols">{escape(names)}</span></summary>
        <div class="entry-body">
          <p class="entry-note">{escape(NOTES[entry])}</p>
          <div class="api-sub"><h3>Exports</h3>
          <pre class="signatures"><code class="language-typescript">{escape(signatures)}</code></pre></div>
          {definitions}{error_block}
          <div class="entry-footer">
            <a class="source-pill" href="{url}">Source · {escape(file)} ↗</a>
            <div class="tags"><span class="tags-label">Test clients</span>{languages}</div>
          </div>
        </div></details>''')

    api_controls = ''
    if len(rows) > 1:
        api_controls = (
            '<div class="api-toolbar">'
            '<input type="search" id="api-filter" placeholder="Filter entries or symbols…" aria-label="Filter API entries">'
            '<button type="button" id="api-toggle">Expand all</button>'
            '</div>'
        )

    header_section = ''
    if headers:
        header_cards = []
        for header_name, info in headers:
            h_url = f'{GIT}{name}/src/commit/{revision}/{header_name}'
            parts = []
            if info['types']:
                parts.append(
                    '<h4>C types &amp; enums</h4>'
                    f'<pre><code class="language-c">{escape(chr(10).join(info["types"]))}</code></pre>'
                )
            if info['functions']:
                parts.append(
                    '<h4>C functions</h4>'
                    f'<pre><code class="language-c">{escape(chr(10).join(info["functions"]))}</code></pre>'
                )
            fn_count = len(info['functions'])
            ty_count = len(info['types'])
            meta = []
            if fn_count:
                meta.append(f'{fn_count} fn' + ('' if fn_count == 1 else 's'))
            if ty_count:
                meta.append(f'{ty_count} type' + ('' if ty_count == 1 else 's'))
            header_cards.append(
                f'<details class="entry header-entry" id="header-{slugify(header_name)}">'
                f'<summary><div class="entry-title"><code>{escape(header_name)}</code>'
                f'<span class="entry-count">{escape(" · ".join(meta))}</span></div>'
                f'<span class="entry-symbols">#include &quot;{escape(header_name)}&quot;</span></summary>'
                f'<div class="entry-body">{"".join(parts)}'
                f'<div class="entry-footer"><a class="source-pill" href="{h_url}">Header · {escape(header_name)} ↗</a></div>'
                f'</div></details>'
            )
        header_section = (
            f'<section id="headers" class="reference"><div class="section-head">'
            f'<div><p class="eyebrow">Native C99 interface</p><h2>C99 headers</h2></div>'
            f'<span class="muted">{len(headers)} public header{"s" if len(headers) != 1 else ""}</span></div>'
            f'{"".join(header_cards)}</section>'
        )

    api_section = (
        f'<section id="api" class="reference">'
        f'<div class="section-head"><div><p class="eyebrow">Generated from pinned exports</p>'
        f'<h2>API reference</h2></div>'
        f'<span class="muted">{len(rows)} {"entry" if len(rows) == 1 else "entries"} · '
        f'{total_fns} exports · {total_types} types</span></div>'
        f'{api_controls}{"".join(rows)}</section>'
    )
    return workbench(name) + api_section + header_section


def check_examples(only_module=None, skip_network=False):
    checked = 0
    for name, (_, _, _, expected) in sorted(EXAMPLES.items()):
        if only_module and name != only_module:
            continue
        if skip_network and name == 'http':
            continue
        for lang_id, _, filename, _ in EXAMPLE_TABS:
            rel = example_path(name, filename)
            with TemporaryDirectory() as root:
                result = subprocess.run(
                    ['./ziran', 'run', rel],
                    cwd=ROOT,
                    env={**os.environ, 'ZX_NAMESPACE_ROOT': root},
                    stdout=subprocess.PIPE,
                    stderr=subprocess.PIPE,
                    text=True,
                    timeout=120,
                )
                if result.returncode != 0:
                    raise RuntimeError(
                        f'{name}/{lang_id} ({rel}) exited {result.returncode}: {result.stderr.strip()}'
                    )
                if result.stdout != expected + '\n':
                    raise ValueError(
                        f'{name}/{lang_id} ({rel}) produced {result.stdout!r}, expected {expected!r}'
                    )
                checked += 1
        print(f'{name}: all 6 languages passed', flush=True)
    print(f'Verified {checked} core examples across 6 frontends.', flush=True)


def page(name, title, description, body):
    path = '/core' + ('/' + name if name else '')
    output = SITE / (path[1:] + '.html')
    output.parent.mkdir(exist_ok=True)
    output.write_text(f'''<!doctype html>
<html lang="en"><head>
<meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="color-scheme" content="light dark"><meta name="description" content="{escape(description)}">
<link rel="canonical" href="https://ziran-lang.org{path}">
<link rel="icon" href="/assets/logo-capybara.png" type="image/png"><title>{escape(title)} · Ziran</title>
<script src="/assets/header.js"></script><link rel="stylesheet" href="/assets/header.css">
<link rel="stylesheet" href="/assets/coverage.css"><link rel="stylesheet" href="/assets/core.css">
<script defer src="/assets/core.js"></script>
</head><body><a class="skip" href="#main">Skip to content</a>{site_header(path)}
<main id="main">{body}</main>
<footer><a href="/coverage">Compatibility coverage</a><a href="/modules">Module inventory</a>
<a href="/assets/core-results.json" download>Download measurements</a><a href="#main">Back to top ↑</a></footer>
</body></html>''')
    return output


def timing(row, key):
    return median(row['timings'][key]['samples_ms'])


def overview(data, graph, manifests, api, headers_map):
    consumers = sorted({c for item in graph.values() for c in item['consumers']})
    options = ''.join(f'<option>{escape(c)}</option>' for c in consumers)
    total_entries = sum(
        sum(1 for row in manifests[name]['entries'].values() if row['kind'] == 'library')
        for name in CORE
    )
    total_exports = sum(
        len(api[f'{name}/{key}']['values'])
        for name in CORE
        for key, row in manifests[name]['entries'].items()
        if row['kind'] == 'library'
    )
    lang_pills = ''.join(
        f'<button type="button" class="lang-pref" data-pref-lang="{lang_id}">{label}</button>'
        for lang_id, label, _, _ in EXAMPLE_TABS
    )
    cat_buttons = ['<button type="button" class="chip active" data-category="">All</button>']
    for cat in CATEGORY_ORDER:
        cat_buttons.append(
            f'<button type="button" class="chip" data-category="{escape(cat)}">{escape(cat)}</button>'
        )
    cards = []
    for name in CORE:
        intro = manifests[name]['description']
        users = graph[name]['consumers']
        category = CATEGORIES[name]
        title = EXAMPLES[name][1]
        mod_entries = [
            key for key, row in manifests[name]['entries'].items() if row['kind'] == 'library'
        ]
        symbols = [
            v.split(':', 1)[0]
            for key in mod_entries
            for v in api[f'{name}/{key}']['values']
        ]
        hdr_names = [h for h, _ in headers_map[name]]
        search_blob = ' '.join([name, intro, category, title, *mod_entries, *symbols, *hdr_names, *users]).lower()
        chips = [f'<span>{len(symbols)} {"API" if len(symbols) == 1 else "APIs"}</span>']
        if hdr_names:
            chips.append(f'<span>{len(hdr_names)} C {"header" if len(hdr_names) == 1 else "headers"}</span>')
        if name in BENCHMARKS:
            chips.append('<span class="bench-chip">Benchmarked</span>')
        cards.append(
            f'<a class="module" href="/core/{name}" '
            f'data-consumers="{escape(" ".join(users))}" '
            f'data-category="{escape(category)}" '
            f'data-search="{escape(search_blob)}">'
            f'<div class="module-top"><span class="module-cat">{escape(category)}</span>'
            f'<span class="module-arrow" aria-hidden="true">→</span></div>'
            f'<h2 class="module-name">{name}</h2>'
            f'<p class="module-desc">{escape(intro)}</p>'
            f'<div class="module-example">{escape(title)}</div>'
            f'<div class="module-meta">{"".join(chips)}</div></a>'
        )
    return page('', 'Core modules', 'C99 core modules with verified six-language examples and generated API references.', f'''
    <header class="hero-band">
      <div class="hero-copy">
        <p class="eyebrow">Ziran SDK · C99</p>
        <h1>Core modules</h1>
        <p class="lead">Open any module for verified examples in six languages, real API signatures, error contracts and C99 headers.</p>
      </div>
      <div class="hero-panel">
        <div class="hero-stats">
          <div><strong>{len(CORE)}</strong><span>C99 modules</span></div>
          <div><strong>{total_entries}</strong><span>library entries</span></div>
          <div><strong>{total_exports}</strong><span>typed exports</span></div>
        </div>
        <div class="lang-picker">
          <span class="picker-label">Default example language</span>
          <div class="lang-pills" role="group" aria-label="Preferred example language">{lang_pills}</div>
        </div>
      </div>
    </header>
    <section class="filter-bar" aria-label="Filter core modules">
      <div class="filter-row">
        <label class="search-box">
          <span class="sr-only">Search core modules</span>
          <input type="search" id="core-search" placeholder="Search modules, functions, headers…" autocomplete="off">
          <kbd aria-hidden="true">/</kbd>
        </label>
        <div class="consumer-box">
          <label for="consumer">Used by</label>
          <select id="consumer"><option value="">All packages</option>{options}</select>
        </div>
        <output id="count" aria-live="polite">{len(CORE)} modules</output>
      </div>
      <div class="category-chips" role="group" aria-label="Module category">{''.join(cat_buttons)}</div>
    </section>
    <div class="directory" id="directory">{''.join(cards)}</div>
    <p id="empty-state" class="empty-state" hidden>No modules match the current filter. <button type="button" id="clear-filters">Reset filters</button></p>
    <section class="notes contribute">
      <p>Adding a module: <a href="{SDK}modules/compatibility.md">Contributor guide ↗</a> · Benchmarks ({len(data['cases'])} modules, {data['measured'][:10]} UTC): <a href="{BENCH}">Method &amp; source ↗</a></p>
    </section>''')


def detail(name, data, graph, manifest, docs, revision, headers):
    users = graph['consumers']
    reports = sorted({REPORTS[u] for u in users + [name] if u in REPORTS})
    related = ' '.join(f'<a href="/coverage/{key}">{key}</a>' for key in reports)
    connections = f'''<section id="consumers" class="connections">
      <div><h2>Used by {len(users)} {'package' if len(users) == 1 else 'packages'}</h2>
      <div class="tags">{links(users) or '<span class="muted">No SDK packages import this module directly.</span>'}</div></div>
      <div><h2>Direct dependencies</h2>
      <div class="tags">{links(graph['requires']) or '<span class="muted">Standalone C99 core.</span>'}</div></div>
    </section>
    <section class="notes"><h2>Related compatibility reports</h2><div class="tags">{related or '<a href="/coverage">All compatibility reports</a>'}</div></section>'''
    file = CORE[name]
    intro = manifest['description']
    category = CATEGORIES[name]
    source_url = f'{GIT}{name}/src/commit/{revision}/{file}'
    manifest_url = f'{GIT}{name}/src/commit/{revision}/zx-package.json'
    jump = [
        '<a href="#example">Examples (6)</a>',
        '<a href="#api">API reference</a>',
    ]
    if headers:
        jump.append(f'<a href="#headers">C99 headers ({len(headers)})</a>')
    if name in BENCHMARKS:
        jump.append('<a href="#benchmarks">Benchmarks</a>')
    jump.append(f'<a href="#consumers">Used by ({len(users)})</a>')

    header_html = f'''<header class="detail-hero">
      <div>
        <div class="crumb-row"><a href="/core">← Core modules</a><span class="module-cat">{escape(category)}</span></div>
        <h1>{name}</h1>
        <p class="lead">{escape(intro)}</p>
        <nav class="jump-nav" aria-label="On this page">{''.join(jump)}</nav>
      </div>
      <div class="source">
        <p class="eyebrow">C99 module · {revision[:9]}</p>
        <a href="{source_url}">{escape(file)} ↗</a>
        <a href="{manifest_url}">zx-package.json ↗</a>
        <a href="{GIT}{name}/commit/{revision}">Pinned commit ↗</a>
      </div>
    </header>'''

    if name not in BENCHMARKS:
        return page(name, f'{name} · Core modules', intro, f'{header_html}{docs}{connections}')

    row = data['cases'][name]
    topic, scope, direct, client, workload = BENCHMARKS[name]
    measured_revision = data['revisions'][name]
    reference_runtime = f'CPython {data["python"]}' + (f' + NumPy {data["numpy"]}' if name == 'math' else '')
    check = 'direct-csv.c' if name == 'csv' else 'direct.c'
    times = {'ZX interpreter': timing(row, 'zx'), 'CPython': timing(row, 'reference')}
    bars = ''.join(
        f'<div class="bar"><span>{label}</span><div><i style="width:{100 * ms / max(times.values()):.3f}%"></i></div><b>{ms:.2f} ms</b></div>'
        for label, ms in times.items()
    )
    bench_html = f'''<section id="benchmarks">
    <div class="section-head"><div><p class="eyebrow">Benchmark · {escape(topic)}</p><h2>Correctness &amp; performance</h2></div>
    <span class="muted">{data['measured'][:10]} UTC · {escape(data['cpu'])}</span></div>
    <div class="panels"><section><h3>Correctness</h3><p>{escape(scope)}</p>
    <h4><span class="check">✓</span> Direct {'C99 on ZX' if name == 'csv' else 'native C99'} check</h4><p>{direct}</p>
    <h4><span class="check">✓</span> <code>{client}</code></h4><p>{workload}</p>
    <p>All 16 outputs matched {reference_runtime} on Linux ZX and in Chromium {data['browser']} using the same image.</p>
    <details><summary>Show the 16 matching outputs</summary><pre>{escape(row['stdout'])}</pre></details>
    <p class="sources"><a href="{BENCH}{check}">Direct check ↗</a> · <a href="{BENCH}clients/{name}.py">Python workload ↗</a></p></section>
    <section><h3>Client performance</h3><p class="muted">Median launch to exit · lower is faster</p>
    <div class="bars">{bars}</div>
    <p>Nine fresh Linux processes per runtime, including startup, imports and the full workload. Compilation is excluded.</p>
    <dl><div><dt>ZX peak RSS</dt><dd>{row['timings']['zx']['peak_rss_kib']/1024:.2f} MiB</dd></div>
    <div><dt>CPython peak RSS</dt><dd>{row['timings']['reference']['peak_rss_kib']/1024:.2f} MiB</dd></div>
    <div><dt>ZX object allocations</dt><dd>{row['heap']['allocated_objects']:,}</dd></div>
    <div><dt>ZX peak objects</dt><dd>{row['heap']['peak_objects']:,}</dd></div></dl>
    <small>Measured revision <a href="{GIT}{name}/commit/{measured_revision}">{measured_revision[:9]}</a> · <a href="{BENCH}">Method</a></small>
    <details><summary>ZX image SHA-256</summary><code>{row['image_sha256']}</code></details></section></div></section>'''
    return page(name, f'{name} · Core modules', intro, f'{header_html}{docs}{bench_html}{connections}')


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
    if CORE.keys() != CATEGORIES.keys():
        raise ValueError(f'Update module categories: {CORE.keys() ^ CATEGORIES.keys()}')
    for name, (key, *_) in EXAMPLES.items():
        if f'{name}/{key}' not in entries:
            raise ValueError(f'Unknown featured API: {name}/{key}')
        for _, _, filename, _ in EXAMPLE_TABS:
            if not (ROOT / example_path(name, filename)).is_file():
                raise ValueError(f'Missing example: {example_path(name, filename)}')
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
    headers_map = {name: read_headers(name, manifests[name], pins[name]) for name in CORE}
    pages = [overview(data, graph, manifests, api, headers_map)]
    for name in CORE:
        docs = reference(name, manifests[name], examples[name], api, pins[name], headers_map[name])
        pages.append(detail(name, data, graph[name], manifests[name], docs, pins[name], headers_map[name]))
    sitemap = SITE / 'sitemap.xml'
    xml = re.sub(r'  <url><loc>https://ziran-lang.org/core(?:/[^<]+)?</loc></url>\n', '', sitemap.read_text())
    marker = '  <url><loc>https://ziran-lang.org/modules</loc></url>\n'
    sitemap_entries = ''.join(f'  <url><loc>https://ziran-lang.org/{p.relative_to(SITE).with_suffix("")}</loc></url>\n' for p in pages)
    if marker not in xml:
        raise ValueError('Missing module inventory in sitemap')
    sitemap.write_text(xml.replace(marker, marker + sitemap_entries))
    version_assets(pages)
    subprocess.run([ROOT / 'node_modules/.bin/prettier', '--write', *pages], check=True)


if __name__ == '__main__':
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check-examples', action='store_true', help='run every six-language example and compare its output')
    parser.add_argument('--module', help='verify only one core module with --check-examples')
    parser.add_argument('--offline', action='store_true', help='skip network examples (http) with --check-examples')
    args = parser.parse_args()
    if args.check_examples:
        check_examples(only_module=args.module, skip_network=args.offline)
    else:
        render()
