"""Build /ui, the chooser page for every UI framework the coverage suites support."""

import json
import re

from html import escape
from string import Template

import site_cui
import site_compatibility
import site_mui
from site_coverage import API_DOCS, SUITES, catalog_counts, read_snapshot, suite_reference_target
from site_gallery import ROOT, SITE, language_examples
from site_header import site_header

# App frameworks first, engines last, mirroring the coverage UI group.
ORDER = ('react', 'react-dom', 'react-native', 'mui', 'cui', 'three', 'love',
         'tkinter', 'xterm', 'libgdx', 'raylib', 'raygui', 'direct2d', 'html', 'css')

# Suite -> (preview view, page whose freshly built markup pins the runtime URL).
PREVIEW_PAGES = {
    'react': ('react', 'examples/react.html'),
    'three': ('three', 'examples/three.html'),
    'love': ('love', 'examples/love.html'),
    'xterm': ('xterm', 'examples/xterm.html'),
    'raylib': ('raylib', 'examples/raylib.html'),
    'raygui': ('raygui', 'examples/raygui.html'),
    'mui': ('Showcase', 'mui.html'),
    'cui': ('Wave', 'cui.html'),
}

# The example each card opens, the live gallery first: the same pages the
# coverage live examples list, so /ui, /coverage, /mui and /cui agree.
LINKS = {
    'react': ('/examples/react', 'Open the live example'),
    'react-dom': ('/examples/react', 'Live in the React example'),
    'mui': ('/mui#showcase', 'Open Material live'),
    'cui': ('/cui/playground', 'Open the playground'),
    'three': ('/examples/three', 'Open the live example'),
    'love': ('/examples/love', 'Open the live example'),
    'xterm': ('/examples/xterm', 'Open the live example'),
    'raylib': ('/examples/raylib', 'Open the live example'),
    'raygui': ('/examples/raygui', 'Open the live example'),
}

COMPONENT_LINKS = {
    'mui': ('/mui', 'Component pages'),
    'cui': ('/cui', 'Function reference'),
    'html': ('/docs/ui-components', 'Component guide'),
    'css': ('/docs/ui-components', 'Component guide'),
}

FRAMEWORK_FILES = {
    'react': ('frameworks', 'react',
              (('TypeScript', 'tsx', 'main.tsx'), ('JavaScript', 'jsx', 'main.jsx'),
               ('Lua', 'lua', 'main.lua'), ('C', 'c', 'main.c'))),
    'three': ('frameworks', 'three',
              (('TypeScript', 'tsx', 'main.tsx'), ('JavaScript', 'jsx', 'main.jsx'),
               ('Lua', 'lua', 'main.lua'), ('C', 'c', 'main.c'))),
    'xterm': ('frameworks', 'xterm',
              (('TypeScript', 'tsx', 'main.tsx'), ('JavaScript', 'jsx', 'main.jsx'),
               ('Lua', 'lua', 'main.lua'), ('C', 'c', 'main.c'))),
    'love': ('frameworks', 'love',
             (('TypeScript', 'ts', 'main.ts'), ('JavaScript', 'js', 'main.js'),
              ('Lua', 'lua', 'main.lua'), ('C', 'c', 'main.c'))),
    'raylib': ('raylib', 'sample',
               (('TypeScript', 'ts', 'sample.ts'), ('JavaScript', 'js', 'sample.js'),
                ('Lua', 'lua', 'sample.lua'), ('C', 'c', 'sample.c'),
                ('Java', 'java', 'Sample.java'), ('Python', 'py', 'sample.py'))),
    'raygui': ('raygui', 'sample',
               (('TypeScript', 'ts', 'sample.ts'), ('JavaScript', 'js', 'sample.js'),
                ('Lua', 'lua', 'sample.lua'), ('C', 'c', 'sample.c'),
                ('Java', 'java', 'Sample.java'), ('Python', 'py', 'sample.py'))),
}

# One sentence for the frameworks whose detail carries no preview or code.
BLURBS = {
    'react-dom': 'Renders React views to the browser DOM. The React example runs through it on the web.',
    'react-native': 'React components and APIs on native platforms, through the modules/react native bindings.',
    'tkinter': 'Desktop windows and controls from Python, through the Tkinter and ttk bindings.',
    'libgdx': 'Java game scenes and UI through the libGDX core module.',
    'direct2d': 'Direct2D and DirectWrite drawing on Windows through the portable module.',
    'html': 'The native HTML engine the frameworks above render through on the web.',
    'css': 'The CSS engine behind layouts, themes and painting on every target.',
}


def preview(name):
    """The pinned runtime URL and view from the freshly built live page."""
    view, page = PREVIEW_PAGES[name]
    match = re.search(rf'data-view="{view}" data-runtime="([^"]+)"', (SITE / page).read_text())
    if not match:
        raise ValueError(f'{page} pins no {view} preview runtime')
    runtime = match[1]
    if not (SITE / runtime.split('?')[0].lstrip('/')).is_file():
        raise ValueError(f'{page} runtime {runtime} is missing from site assets')
    return view, runtime


def framework_code(name):
    """The committed multi-language example entry for a framework suite."""
    folder, stem, languages = FRAMEWORK_FILES[name]
    prefix = ROOT / 'examples' / folder
    entries = []
    for label, extension, filename in languages:
        source = prefix / (f'{stem}.{extension}' if extension != 'java' else 'Sample.java')
        entries.append((label, filename, source.read_text()))
    return entries


def gallery_code(name):
    """One gallery demo rebuilt into the gallery's four languages."""
    if name == 'mui':
        demo = 'ButtonVariants'
        module = ROOT / 'examples/material-gallery/inputs.tsx'
        body = re.search(rf'^export function {demo}\(\) \{{.*?^\}}', module.read_text(), re.M | re.S)[0]
        components = sorted(set(re.findall(r'<([A-Z]\w*)\b', body)))
        source = site_mui.snippet(demo, components, body)
        library = 'mui'
    else:
        demo = 'Wave'
        inventory = json.loads((ROOT / 'tests/coverage/cui/inventory.json').read_text())
        source = site_cui.examples({item['id'] for item in inventory['features']})[demo][0]
        library = 'cui'
    variants = language_examples(library, {demo: source})[demo]
    return [('TypeScript', 'main.tsx', source), ('JavaScript', 'main.jsx', variants['js']),
            ('Lua', 'main.lua', variants['lua']), ('C', 'main.c', variants['c'])]


def codes():
    return {name: (framework_code(name) if name in FRAMEWORK_FILES
                   else gallery_code(name) if name in ('mui', 'cui') else [])
            for name in ORDER}


def ring(name, label, counts):
    """The standard pass ring, sized for a chooser card."""
    passed, failed, untested = counts
    total = sum(counts)
    share, fail = 100 * passed / total, 100 * failed / total
    percent = f'{round(share, 1):g}'
    if percent == '100' and passed < total:
        percent = '&gt;99.9'
    elif percent == '0' and passed:
        percent = '&lt;0.1'
    return f'''<svg class="ui-ring" viewBox="0 0 36 36" role="img" aria-labelledby="{name}-ring-title">
  <title id="{name}-ring-title">{escape(label)} · {passed:,} passed, {failed:,} failing, {untested:,} untested</title>
  <circle class="ring-track" cx="18" cy="18" r="15.92" pathLength="100" />
  <circle class="ring-pass" cx="18" cy="18" r="15.92" pathLength="100" stroke-dasharray="{share:.4g} 100" transform="rotate(-90 18 18)" />
  <circle class="ring-fail" cx="18" cy="18" r="15.92" pathLength="100" stroke-dasharray="{fail:.4g} 100" stroke-dashoffset="{-share:.4g}" transform="rotate(-90 18 18)" />
  <text class="ring-value" x="18" y="21.5" text-anchor="middle">{percent}%</text>
</svg>'''


def card(name, label, scope, counts, first):
    passed, failed, untested = counts
    described = f'{label}: {passed:,} passed, {failed:,} failing, {untested:,} untested'
    return f'''<button type="button" role="tab" id="ui-tab-{name}" class="ui-card" data-framework="{name}"
  aria-selected="{str(first).lower()}" aria-controls="ui-panel-{name}" tabindex="{0 if first else -1}"
  aria-label="{escape(described)}">
  {ring(name, label, counts)}
  <span class="ui-card-text" aria-hidden="true">
    <span class="ui-card-name">{escape(label)}</span>
    <span class="ui-card-scope">{escape(scope)}</span>
  </span>
  <span class="ui-card-counts" aria-hidden="true"><i class="swatch pass"></i>{passed:,}<i class="swatch fail"></i>{failed:,}<i class="swatch untested"></i>{untested:,}</span>
</button>'''


def code_tabs(name, sources):
    """The site's per-block language tab bar, one tab per language."""
    tabs, panels = [], []
    for index, (label, filename, source) in enumerate(sources):
        key = filename.rsplit('.', 1)[1]
        selected = 'true' if index == 0 else 'false'
        tabs.append(f'<button type="button" role="tab" id="ui-code-{name}-{key}" aria-selected="{selected}" '
                    f'aria-controls="ui-code-panel-{name}-{key}" tabindex="{0 if index == 0 else -1}" '
                    f'data-lang="{key}">{label}</button>')
        panels.append(f'<div role="tabpanel" id="ui-code-panel-{name}-{key}" '
                      f'aria-labelledby="ui-code-{name}-{key}" tabindex="0"{"" if index == 0 else " hidden"}>'
                      f'<pre><code class="language-{key}">{escape(source.rstrip())}</code></pre></div>')
    return (f'<div class="code-tabs" data-code-tabs>\n'
            f'  <div class="code-tabs-bar"><div class="code-tab-list" role="tablist" '
            f'aria-label="{escape(SUITES[name][0])} example language">{"".join(tabs)}</div>'
            f'<div class="code-tabs-actions"><button type="button" class="code-tab-btn" data-copy>Copy</button></div></div>\n'
            f'  <div class="code-tab-panels">{"".join(panels)}</div>\n'
            f'</div>')


# The two export inventories have no suite page; the coverage index card carries
# their Details popover, so test results link to the group.
EXPORT_SCOPES = {
    'react-dom': 'Browser DOM exports',
    'react-native': 'Native component exports',
}


def measurements():
    """Label, scope, counts, pinned reference and about text per chooser card."""
    exports = {key: (label, report) for key, label, report in site_compatibility.export_reports()}
    entries = {}
    for name in ORDER:
        page = SITE / 'coverage' / f'{name}.html'
        if page.is_file():
            suite = read_snapshot(name)[name]
            url, version = suite_reference_target(name, suite)
            label, scope = SUITES[name][0], SUITES[name][1].replace('&amp;', '&')
            about, counts = SUITES[name][2], catalog_counts(name, suite)
        else:
            label, report = exports[name]
            scope = EXPORT_SCOPES[name]
            url, version = API_DOCS[name], report['version']
            about = BLURBS[name]
            counts = (len(report['exposed']), report['missing'], 0)
        entries[name] = (label, scope, counts, url, version, about)
    return entries


def panel(name, label, scope, counts, url, version, about, sources, first):
    results = (f'/coverage/{name}' if (SITE / 'coverage' / f'{name}.html').is_file()
               else '/coverage#ui')
    actions = []
    if name in LINKS:
        href, text = LINKS[name]
        actions.append(f'<a class="ui-action" href="{href}">{text} <span aria-hidden="true">→</span></a>')
    if name in COMPONENT_LINKS:
        href, text = COMPONENT_LINKS[name]
        actions.append(f'<a href="{href}">{text}</a>')
    actions.append(f'<a href="{results}">Test results</a>')
    actions.append(f'<a class="card-reference" href="{escape(url)}" '
                   f'title="{escape(f"reference: pinned {version}")}">{escape(version)}<span aria-hidden="true">↗</span></a>')
    stage = ''
    if name in PREVIEW_PAGES:
        view, runtime = preview(name)
        stage = f'''<div class="ui-stage">
  <div class="preview" data-view="{view}" data-runtime="{runtime}" data-title="{escape(label)}">
    <span role="status">Loading preview…</span>
  </div>
  <div class="ui-stage-bar"><span>Live preview</span><button type="button" class="plain" data-reset>Reset</button></div>
</div>'''
    blurb = BLURBS.get(name)
    sample = code_tabs(name, sources) if sources else ''
    if stage or sample:
        body = f'<div class="ui-detail-grid">{stage}{sample}</div>'
    else:
        body = f'<p class="ui-blurb">{escape(blurb or scope)}</p>'
    return f'''<section class="ui-detail" role="tabpanel" id="ui-panel-{name}" aria-labelledby="ui-tab-{name}"{"" if first else " hidden"}>
  <div class="ui-detail-head">
    <div>
      <h2>{escape(label)}</h2>
      <p class="ui-scope">{escape(scope)}</p>
    </div>
    <div class="ui-links">{"".join(actions)}</div>
  </div>
  {body}
  <details class="ui-about">
    <summary>About this measurement</summary>
    <p>{escape(about)}</p>
  </details>
</section>'''


PAGE = Template('''<!doctype html>
<html lang="en">
  <head>
    <meta charset="utf-8" />
    <meta name="viewport" content="width=device-width, initial-scale=1" />
    <meta name="theme-color" content="#ffffff" />
    <meta name="description" content="$description" />
    <title>Ziran UI frameworks</title>
    <link rel="canonical" href="https://ziran-lang.org/ui" />
    <link rel="icon" href="assets/logo-capybara.png" type="image/png" />
    <script src="assets/header.js"></script>
    <link rel="stylesheet" href="assets/header.css" />
    <link rel="stylesheet" href="styles.css" />
    <script defer src="assets/gallery.js"></script>
    <script defer src="assets/ui.js"></script>
  </head>
  <body>
    <a class="skip-link" href="#main">Skip to content</a>
    $header
    <main id="main" class="ui-page">
      <div class="ui-hero">
        <p class="eyebrow">Ziran UI</p>
        <h1>Pick a <em>UI framework</em>.</h1>
        <p>Every framework Ziran supports, live on this page and measured on
          <a href="/coverage#ui">Coverage</a>. Each example ships in six languages.</p>
      </div>
      <div class="ui-chooser" role="tablist" aria-label="UI frameworks">
$cards
      </div>
$panels
      <section class="ui-builtin">
        <h2>Built into the engine</h2>
        <p>Dialogs, popovers, tooltips, virtual lists, a Markdown rich editor and an icon
          sheet live in <a href="https://git.waozi.xyz/ziran/ziran/src/branch/master/modules/ui">modules/ui</a>
          (<a href="/docs/ui-components">guide</a>). The Material theme ships as
          <a href="/mui">ziran/mui</a> with a <a href="/mui/theme">theme editor</a>.</p>
      </section>
    </main>
    <footer>
      <div class="footer-top">
        <a class="brand" href="index.html"><img class="brand-icon" src="assets/logo-capybara.png" alt="" width="36" height="36" /><span>Ziran</span></a>
        <nav aria-label="Footer"><a href="get-started.html">Get started</a><a href="examples.html">Examples</a><a href="ui.html">UI</a><a href="docs.html">Docs</a><a href="coverage.html">Coverage</a><a href="index.html#support">Support</a><a href="showcase.html">Showcase</a><a href="https://git.waozi.xyz/ziran/ziran">Gitea ↗</a></nav>
      </div>
      <div class="footer-bottom"><p>A language for useful software.</p><p>© 2026 Kryon Labs · <a href="https://waozi.xyz/">Made by Waozi</a></p></div>
    </footer>
  </body>
</html>
''')

STYLES = '''
  <style>
    :root {
      --good: #12633b;
      --bad: #a12e32;
      --tint: color-mix(in srgb, var(--site-accent) 9%, var(--site-surface));
    }
    :root[data-theme="dark"] {
      --good: #9ee1b8;
      --bad: #ffb1b4;
    }
    .ui-page {
      width: min(1160px, calc(100% - 32px));
    }
    .ui-hero {
      padding: 2.2rem 0 1.4rem;
    }
    .ui-hero p {
      max-width: 46rem;
    }
    .ui-chooser {
      display: grid;
      grid-template-columns: repeat(auto-fill, minmax(168px, 1fr));
      gap: 10px;
    }
    .ui-card {
      display: grid;
      grid-template-columns: auto 1fr;
      grid-template-areas: "ring text" "counts counts";
      align-items: center;
      gap: 0.1rem 0.7rem;
      padding: 0.75rem 0.85rem;
      text-align: left;
      background: var(--surface);
      border: 1px solid var(--line);
      border-radius: 12px;
      transition: border-color 120ms, background 120ms, transform 120ms;
    }
    .ui-card:hover {
      border-color: var(--rust);
      transform: translateY(-1px);
    }
    .ui-card[aria-selected="true"] {
      background: var(--tint);
      border-color: var(--accent);
      box-shadow: 0 1px 6px color-mix(in srgb, var(--site-ink) 12%, transparent);
    }
    .ui-ring {
      grid-area: ring;
      width: 52px;
      height: 52px;
      overflow: visible;
    }
    .ui-ring circle {
      fill: none;
      stroke-width: 4;
    }
    .ring-track {
      stroke: var(--line);
    }
    .ring-pass {
      stroke: var(--good);
    }
    .ring-fail {
      stroke: var(--bad);
    }
    .ring-value {
      fill: var(--ink);
      font-size: 9.5px;
      font-weight: 700;
      letter-spacing: -0.04em;
      font-variant-numeric: tabular-nums;
    }
    .ui-card-text {
      display: grid;
      gap: 0.05rem;
      min-width: 0;
    }
    .ui-card-name {
      font-weight: 700;
      font-size: 0.98rem;
    }
    .ui-card-scope {
      color: var(--muted);
      font-size: 0.78rem;
      line-height: 1.35;
      display: -webkit-box;
      -webkit-line-clamp: 2;
      -webkit-box-orient: vertical;
      overflow: hidden;
    }
    .ui-card-counts {
      grid-area: counts;
      display: flex;
      align-items: center;
      gap: 0.35rem;
      margin-top: 0.45rem;
      color: var(--muted);
      font-size: 0.8rem;
      font-variant-numeric: tabular-nums;
    }
    .ui-card-counts .swatch {
      margin-inline-start: 0.35rem;
    }
    .ui-card-counts .swatch:first-child {
      margin-inline-start: 0;
    }
    .swatch {
      display: inline-block;
      width: 8px;
      height: 8px;
      border-radius: 2px;
    }
    .swatch.pass {
      background: var(--good);
    }
    .swatch.fail {
      background: var(--bad);
    }
    .swatch.untested {
      background: var(--line);
      border: 1px solid var(--muted);
    }
    .ui-detail {
      margin-top: 1.6rem;
      padding: 1.4rem;
      background: var(--surface);
      border: 1px solid var(--line);
      border-radius: 16px;
    }
    .ui-detail[hidden] {
      display: none;
    }
    .ui-detail-head {
      display: flex;
      flex-wrap: wrap;
      gap: 0.6rem 1.2rem;
      align-items: baseline;
      justify-content: space-between;
      margin-bottom: 1.1rem;
    }
    .ui-detail-head h2 {
      margin-bottom: 0.15rem;
    }
    .ui-scope {
      margin: 0;
      color: var(--muted);
      font-size: 0.95rem;
    }
    .ui-links {
      display: flex;
      flex-wrap: wrap;
      align-items: center;
      gap: 0.35rem 1rem;
      font-size: 0.92rem;
    }
    .ui-links a:not(:hover) {
      text-decoration: none;
    }
    .ui-action {
      font-weight: 650;
    }
    .card-reference {
      color: var(--muted);
      font-size: 0.85rem;
    }
    .ui-detail-grid {
      display: grid;
      grid-template-columns: minmax(300px, 1.05fr) minmax(300px, 1fr);
      gap: 1.1rem;
      align-items: start;
    }
    .ui-detail-grid > .ui-stage:only-child,
    .ui-detail-grid > .code-tabs:only-child {
      grid-column: 1 / -1;
      max-width: 56rem;
    }
    .ui-stage {
      border: 1px solid var(--line);
      border-radius: 12px;
      overflow: hidden;
      background: var(--surface);
    }
    .preview {
      position: relative;
      display: grid;
      align-items: center;
      min-height: 250px;
      background: var(--surface-muted);
    }
    .preview span {
      position: absolute;
      inset: auto 0;
      text-align: center;
      color: var(--muted);
      font-size: 14px;
    }
    .preview iframe {
      display: block;
      visibility: hidden;
      width: 100%;
      height: 250px;
      max-height: 30rem;
      border: 0;
    }
    .preview iframe.ready {
      visibility: visible;
    }
    .ui-stage-bar {
      display: flex;
      align-items: center;
      justify-content: space-between;
      gap: 0.5rem;
      padding: 0.45rem 0.8rem;
      border-top: 1px solid var(--line);
      color: var(--muted);
      font-size: 0.82rem;
    }
    .ui-stage-bar button {
      min-height: 32px;
      padding-inline: 0.6rem;
      border: 1px solid var(--line);
      border-radius: 8px;
      background: var(--surface);
      font-size: 0.82rem;
    }
    .ui-stage-bar button:hover {
      border-color: var(--rust);
      color: var(--accent);
    }
    .code-tabs {
      background: var(--surface);
      border: 1px solid var(--line);
      border-radius: 12px;
      overflow: hidden;
      min-width: 0;
    }
    .code-tabs-bar {
      display: flex;
      align-items: center;
      justify-content: space-between;
      gap: 0.5rem;
      padding: 0.35rem 0.5rem;
      background: var(--surface-muted);
      border-bottom: 1px solid var(--line);
    }
    .code-tab-list {
      display: flex;
      flex-wrap: nowrap;
      overflow-x: auto;
      gap: 0.2rem;
      min-width: 0;
      scrollbar-width: none;
    }
    .code-tab-list::-webkit-scrollbar {
      display: none;
    }
    .code-tab-list [role="tab"] {
      flex: none;
      min-height: 30px;
      padding: 0.24rem 0.62rem;
      border: 1px solid transparent;
      border-radius: 7px;
      background: transparent;
      color: var(--muted);
      font-size: 0.8rem;
      font-weight: 650;
      white-space: nowrap;
    }
    .code-tab-list [role="tab"]:hover {
      color: var(--accent);
      background: color-mix(in srgb, var(--surface) 65%, transparent);
    }
    .code-tab-list [role="tab"]:focus-visible,
    .code-tab-panels [role="tabpanel"]:focus-visible {
      outline: 2px solid var(--accent);
      outline-offset: -2px;
    }
    .code-tab-list [role="tab"][aria-selected="true"] {
      background: var(--surface);
      color: var(--accent);
      border-color: var(--line);
    }
    .code-tabs-actions {
      display: flex;
      flex: none;
    }
    .code-tab-btn {
      min-height: 30px;
      padding: 0.24rem 0.62rem;
      border: 1px solid var(--line);
      border-radius: 7px;
      background: var(--surface);
      color: var(--ink);
      font-size: 0.8rem;
    }
    .code-tab-btn:hover {
      color: var(--accent);
      border-color: var(--rust);
    }
    .code-tab-panels pre {
      margin: 0;
      padding: 0.9rem 1rem;
      overflow-x: auto;
      font-size: 0.82rem;
      line-height: 1.65;
      max-height: 30rem;
      overflow-y: auto;
    }
    .ui-blurb {
      margin: 0;
      color: var(--muted);
      max-width: 44rem;
    }
    .ui-about {
      margin-top: 1.1rem;
      border-top: 1px solid var(--line);
      padding-top: 0.8rem;
    }
    .ui-about summary {
      cursor: pointer;
      color: var(--muted);
      font-size: 0.88rem;
      width: fit-content;
    }
    .ui-about summary:hover {
      color: var(--accent);
    }
    .ui-about p {
      margin: 0.7rem 0 0.2rem;
      color: var(--muted);
      font-size: 0.9rem;
      line-height: 1.6;
      max-width: 52rem;
    }
    .ui-builtin {
      margin: 2.4rem 0 3rem;
      padding: 1.1rem 1.4rem;
      border: 1px solid var(--line);
      border-radius: 16px;
      background: var(--surface-muted);
    }
    .ui-builtin h2 {
      font-size: 1.3rem;
    }
    .ui-builtin p {
      margin: 0.5rem 0 0;
      color: var(--muted);
      max-width: 52rem;
    }
    @media (max-width: 880px) {
      .ui-detail-grid {
        grid-template-columns: 1fr;
      }
      .ui-detail {
        padding: 1rem;
      }
    }
  </style>
'''.strip()


def build():
    results = measurements()
    cards = '\n'.join(card(name, results[name][0], results[name][1], results[name][2], index == 0)
                       for index, name in enumerate(ORDER))
    sources = codes()
    panels = '\n'.join(panel(name, *results[name], sources[name], index == 0)
                       for index, name in enumerate(ORDER))
    html = PAGE.substitute(
        description='Choose a UI framework for your Ziran app: live examples, code in six '
                    'languages and coverage results for React, MUI, CUI, three.js and more.',
        header=site_header('/ui'), cards=cards, panels=panels)
    html = html.replace('</head>', STYLES + '\n  </head>', 1)
    (SITE / 'ui.html').write_text(html)
    print(f'Built the UI chooser with {len(ORDER)} frameworks')


if __name__ == '__main__':
    build()
