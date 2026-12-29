"""Build /ui, the chooser page for every UI framework with a live example."""

import json
import re
import socket
import subprocess
import sys
import time
import urllib.request

from html import escape
from string import Template

import site_cui
import site_mui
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

# One sentence per framework without a preview is not needed: every card
# carries a live, render-checked preview, so there are no blurb-only panels.


def live_frameworks() -> set[str]:
    """Frameworks whose preview page builds and actually renders.

    Serves the built site, loads each preview page in headless Chromium and
    waits for its preview iframe to report ready. A framework earns a card
    only through this check, so cards cannot appear without a working
    live example.
    """
    with socket.socket() as probe:
        probe.bind(('127.0.0.1', 0))
        port = probe.getsockname()[1]
    server = subprocess.Popen(
        [sys.executable, '-m', 'http.server', str(port), '--bind', '127.0.0.1',
         '--directory', str(SITE)],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        base = f'http://127.0.0.1:{port}'
        for _ in range(50):
            try:
                urllib.request.urlopen(f'{base}/styles.css', timeout=1).read(64)
                break
            except OSError:
                time.sleep(0.2)
        else:
            raise SystemExit('the preview check server did not start')
        pages = [page for _, page in PREVIEW_PAGES.values()]
        check = subprocess.run(
            ['node', str(ROOT / 'scripts/ui_preview_check.mjs'), base, *pages],
            capture_output=True, text=True)
        if check.returncode != 0:
            raise SystemExit(f'preview render check failed: {check.stderr.strip() or check.stdout.strip()}')
        ready = {line.split()[1] for line in check.stdout.splitlines() if line.startswith('READY ')}
        live = {name for name, (_, page) in PREVIEW_PAGES.items() if page in ready}
        missing = sorted(PREVIEW_PAGES.keys() - live)
        if missing:
            raise SystemExit('Preview failed for ' + ', '.join(missing) + '\n' + check.stderr.strip())
        return live
    finally:
        server.terminate()
        server.wait(timeout=5)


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
        source = site_cui.examples({item['id'] for item in inventory['features'] if not item['id'].startswith('upstream/')})[demo][0]
        library = 'cui'
    variants = language_examples(library, {demo: source})[demo]
    return [('TypeScript', 'main.tsx', source), ('JavaScript', 'main.jsx', variants['js']),
            ('Lua', 'main.lua', variants['lua']), ('C', 'main.c', variants['c'])]


def codes(names):
    return {name: (framework_code(name) if name in FRAMEWORK_FILES
                   else gallery_code(name) if name in ('mui', 'cui') else [])
            for name in names}


# A small visual index of the interactions in the actual previews.
GLYPHS = {
    'react': 'M3 6h18v12H3z M3 12h18 M10 6v6 M15 12v6',
    'mui': 'M3 3h7v7H3z M14 3h7v7h-7z M3 14h7v7H3z M14 17.5a3.5 3.5 0 1 0 7 0 3.5 3.5 0 1 0-7 0',
    'cui': 'M2 12h4l3-9 5 18 3-9h5',
    'three': 'M12 2 21 7v10l-9 5-9-5V7z M3 7l9 5 9-5 M12 12v10',
    'love': 'M4 12a8 8 0 1 0 16 0 8 8 0 1 0-16 0 M2 18 22 6 M10 12a2 2 0 1 0 4 0 2 2 0 1 0-4 0',
    'xterm': 'M3 5l7 7-7 7 M12 19h9',
    'raylib': 'M4 19V5h6v14z M10 10l6-6 4 4-10 10 M10 14h11v6H7',
    'raygui': 'M3 6h6m4 0h8M3 12h11m4 0h3M3 18h3m4 0h11M9 4h4v4H9z M14 10h4v4h-4z M6 16h4v4H6z',
}


def card(name, label, scope, first):
    return f'''<button type="button" role="tab" id="ui-tab-{name}" class="ui-card" data-framework="{name}"
  aria-selected="{str(first).lower()}" aria-controls="ui-panel-{name}" tabindex="{0 if first else -1}"
  aria-label="{escape(f"{label}: {scope}")}">
  <svg width="26" height="26" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.7"
       stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="{GLYPHS[name]}"/></svg>
  <span class="ui-card-text">
    <span class="ui-card-name">{escape(label)}</span>
  </span>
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
            f'aria-label="{escape(FRAMEWORKS[name][0])} example language">{"".join(tabs)}</div>'
            f'<div class="code-tabs-actions"><button type="button" class="code-tab-btn" data-copy>Copy</button></div></div>\n'
            f'  <div class="code-tab-panels">{"".join(panels)}</div>\n'
            f'</div>')


# Label, one-line scope and the pinned upstream reference for each card.
FRAMEWORKS = {
    'react': ('React', 'React API', 'https://react.dev/reference/react', '19.3.1'),
    'react-dom': ('React DOM', 'Browser DOM exports', 'https://react.dev/reference/react-dom', '19.3.1'),
    'react-native': ('React Native', 'Native component exports', 'https://reactnative.dev/docs/components-and-apis', '0.88.1'),
    'mui': ('MUI', 'Material UI components', 'https://mui.com/material-ui/all-components/', '9.6.0'),
    'cui': ('CUI', 'Ziran CUI binding', 'https://yappologistic.github.io/CUI/#/', '28f933b6'),
    'three': ('Three.js', 'Three.js API', 'https://threejs.org/docs/', '0.180.0'),
    'love': ('LÖVE', 'LÖVE API', 'https://love2d.org/wiki/love', '11.5'),
    'tkinter': ('Tkinter', 'Tkinter & ttk', 'https://docs.python.org/3.13/library/tkinter.html', 'CPython 3.13.5'),
    'xterm': ('xterm.js', 'xterm.js terminal API', 'https://xtermjs.org/docs/api/terminal/classes/terminal/', '6.0.0'),
    'libgdx': ('libGDX', 'libGDX core API', 'https://javadoc.io/doc/com.badlogicgames.gdx/gdx/1.14.2/index.html', '1.14.2'),
    'raylib': ('raylib', 'raylib C API', 'https://www.raylib.com/cheatsheet/cheatsheet.html', '6.2'),
    'raygui': ('raygui', 'raygui C API', 'https://github.com/raysan5/raygui/blob/5.0/src/raygui.h', '5.0'),
    'direct2d': ('Direct2D', 'Direct2D and DirectWrite C API', 'https://learn.microsoft.com/en-us/windows/win32/direct2d/reference', '14.0.0'),
    'html': ('HTML', 'HTML engine', 'https://html.spec.whatwg.org/', 'Living Standard'),
    'css': ('CSS', 'CSS engine', 'https://www.w3.org/TR/css/', 'CSS 2.2'),
}


def panel(name, label, scope, url, version, sources, first):
    actions = []
    if name in LINKS:
        href, text = LINKS[name]
        actions.append(f'<a class="ui-action" href="{href}">{text} <span aria-hidden="true">→</span></a>')
    if name in COMPONENT_LINKS:
        href, text = COMPONENT_LINKS[name]
        actions.append(f'<a href="{href}">{text}</a>')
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
    sample = code_tabs(name, sources) if sources else ''
    body = f'<div class="ui-detail-grid">{stage}{sample}</div>'
    return f'''<section class="ui-detail" role="tabpanel" id="ui-panel-{name}" aria-labelledby="ui-tab-{name}"{"" if first else " hidden"}>
  <div class="ui-detail-head">
    <div>
      <h2>{escape(label)}</h2>
      <p class="ui-scope">{escape(scope)}</p>
    </div>
    <div class="ui-links">{"".join(actions)}</div>
  </div>
  {body}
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
        <h1>Live <em>UI gallery</em></h1>
        <p>Try a demo. Read the code. Switch frameworks.</p>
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
      --tint: color-mix(in srgb, var(--site-accent) 9%, var(--site-surface));
    }
    .ui-page {
      width: min(1160px, calc(100% - 32px));
    }
    body #main.ui-page .ui-hero {
      padding-block: clamp(1.25rem, 3vw, 2rem) 0;
      border: 0;
    }
    .ui-hero h1 { margin-bottom: 0.65rem; }
    .ui-hero p { margin-bottom: 0; color: var(--muted); }
    .ui-chooser {
      display: grid;
      grid-template-columns: repeat(8, minmax(0, 1fr));
      gap: clamp(5px, 0.8vw, 10px);
    }
    .ui-card {
      display: grid;
      place-items: center;
      gap: 0.4rem;
      padding: 0.85rem 0.1rem;
      font-size: 0.95rem;
      font-weight: 700;
      background: var(--surface);
      border: 1px solid var(--line);
      border-radius: 14px;
    }
    .ui-card svg { color: var(--site-accent); }
    .ui-card:nth-child(3n + 1):not([aria-selected="true"]) svg { color: var(--rust); }
    .ui-card:focus-visible { outline: 3px solid var(--site-accent); outline-offset: 2px; }
    @media (prefers-reduced-motion: no-preference) {
      .ui-card:hover { transform: translateY(-3px); }
    }
    @media (max-width: 800px) {
      .ui-chooser { grid-template-columns: repeat(4, minmax(0, 1fr)); }
      .ui-card { font-size: clamp(0.75rem, 3.4vw, 0.9rem); padding-block: 0.55rem; }
      .ui-card svg { width: 22px; height: 22px; }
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
    live = live_frameworks()
    names = [name for name in ORDER if name in live]
    cards = '\n'.join(card(name, FRAMEWORKS[name][0], FRAMEWORKS[name][1], index == 0)
                       for index, name in enumerate(names))
    sources = codes(names)
    panels = '\n'.join(panel(name, *FRAMEWORKS[name], sources[name], index == 0)
                       for index, name in enumerate(names))
    html = PAGE.substitute(
        description='Choose a way to build a UI with Ziran: a live example and code for '
                    'React, MUI, CUI, Three.js, LÖVE, xterm.js, raylib and raygui.',
        header=site_header('/ui'), cards=cards, panels=panels)
    html = html.replace('</head>', STYLES + '\n  </head>', 1)
    (SITE / 'ui.html').write_text(html)
    skipped = [name for name in ORDER if name not in live]
    note = f' (no live preview: {", ".join(skipped)})' if skipped else ''
    print(f'Built the UI chooser with {len(names)} live frameworks{note}')


if __name__ == '__main__':
    build()
