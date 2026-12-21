"""Compile the live Material examples and render one document per component."""

from html import escape
from string import Template
import json
import os
from pathlib import Path
import re
from tempfile import TemporaryDirectory

from site_gallery import ASSETS, ROOT, Gallery, compile_preview, gallery_runtimes, language_examples, slug, source_panel

EXAMPLES = ROOT / 'examples/material-gallery'
TEMPLATES = ROOT / 'scripts/mui'
CATEGORIES = {
    'Inputs': ('Buttons, selection controls and text fields.', 'M5 4v7m0 4v5M12 4v3m0 4v9M19 4v9m0 4v3M2 11h6v4H2zM9 7h6v4H9zM16 13h6v4h-6z'),
    'Data display': ('Tables, lists, avatars and typography.', 'M3 4h18v16H3zM3 9h18M3 14h18M10 9v11'),
    'Feedback': ('Alerts, dialogs and progress indicators.', 'M3 4h18v13H9l-5 4v-4H3zM12 7v4m0 3h.01'),
    'Surfaces': ('Cards, panels, elevation and app bars.', 'm2 8 10-5 10 5-10 5zM2 12l10 5 10-5M2 16l10 5 10-5'),
    'Navigation': ('Tabs, menus, drawers and steps.', 'm3 10 18-7-7 18-3-8z'),
    'Layout': ('Grids, containers and spacing.', 'M3 3h7v8H3zM14 3h7v4h-7zM3 15h7v6H3zM14 11h7v10h-7z'),
    'Utilities': ('Transitions, overlays and global styles.', 'm8 6-6 6 6 6m8-12 6 6-6 6M14 3l-4 18'),
}


def app_entry(name):
    return f'''const render = createRoot({name});
export default (
  <window title="Material UI" w={{800}} h={{600}} bg="#ffffff">
    <main className="mui preview">{{render()}}</main>
  </window>
);
'''


def snippet(name, components, body):
    """Make a standalone entry for a directory in the current SDK examples folder."""
    hooks = 'createRoot, useState' if 'useState(' in body else 'createRoot'
    return f'''import {{ {', '.join(components)} }} from "../../modules/mui/material";
import {{ {hooks} }} from "../../modules/react";
import "./preview.css";

{body}

{app_entry(name)}'''


def collect(staging):
    inventory = json.loads((ROOT / 'tests/coverage/mui/inventory.json').read_text())
    features = {item['id'] for item in inventory['features'] if item['category'] == 'Components'}
    demos = {}
    used = set()
    imports = []
    # Each exported, zero-argument view is one copyable example. Only a
    # top-level closing brace ends the body in the formatted source files.
    view = re.compile(r'^export function (\w+)\(\) \{.*?^\}', re.M | re.S)
    for category in [*CATEGORIES, 'Theme']:
        module = EXAMPLES / category.lower().replace(' ', '-')
        source = module.with_suffix('.tsx').read_text()
        names = []
        for match in view.finditer(source):
            name, body = match[1], match[0]
            components = sorted(set(re.findall(r'<([A-Z]\w*)\b', body)))
            if name in demos or not components:
                raise ValueError(f'Invalid gallery entry {name}')
            names.append(name)
            used.update(components)
            demos[name] = dict(category=category, components=components,
                               source=snippet(name, components, body))
        path = json.dumps(os.path.relpath(module, staging))
        imports.append(f'import {{ {", ".join(names)} }} from {path};')
    if used != features:
        raise ValueError(f'Material inventory and examples differ: {sorted(used ^ features)}')
    showcase = EXAMPLES / 'showcase'
    imports.append('import { Showcase } from ' + json.dumps(os.path.relpath(showcase, staging)) + ';')
    return demos, imports, len(used)


def build():
    with TemporaryDirectory(prefix='ziran-material-') as staging:
        # Relative imports must resolve from the directory the compiler sees,
        # not from a symlinked TMPDIR path.
        staging = os.path.realpath(staging)
        demos, imports, count = collect(staging)
        # A single shared ZX image, one isolated document per visible example.
        # The gallery sets the document ID before the first render.
        entry = Path(staging) / 'gallery.tsx'
        entry.write_text('\n'.join(imports) + f'''
import {{ createRoot }} from "{os.path.relpath(ROOT / 'modules/react', staging)}";
import "{os.path.relpath(ASSETS / 'mui-preview.css', staging)}";
import "{os.path.relpath(EXAMPLES / 'showcase.css', staging)}";
const views: Record<string, () => JSX.Element> = {{ Showcase, {', '.join(demos)} }};
function Gallery(): JSX.Element {{
  const name = document.querySelector("html")!.id;
  return views[name]();
}}
const render = createRoot(Gallery);
export default <window title="mui" bg="#ffffff"><main className="mui preview">{{render()}}</main></window>;
''')
        runtime = compile_preview('mui', entry)
    render_pages(demos, count, runtime)
    (ASSETS / 'mui-runtime/examples.json').unlink(missing_ok=True)


def label(name):
    return {'Fab': 'Floating Action Button', 'NoSsr': 'No SSR', 'CssBaseline': 'CSS Baseline',
            'ScopedCssBaseline': 'Scoped CSS Baseline', 'SvgIcon': 'SVG Icon'}.get(
        name, re.sub(r'([a-z])([A-Z])', r'\1 \2', name))


def link(name, active='', text=None):
    current = ' aria-current="page"' if name == active else ''
    return f'<a href="/mui/{slug(name)}"{current}>{text or label(name)}</a>'


def navigation(groups, current):
    selected = ' aria-current="page"' if not current else ''
    parts = [f'<a href="/mui"{selected}>Overview</a>', link('Theme', current, 'Theme editor'),
             '<div class="kicker">Components</div>']
    for category, members in groups.items():
        expanded = ' open' if current in members or current == category else ''
        parts.append(f'<details{expanded}><summary>{category}</summary>')
        parts.append(link(category, current, f'All {category.lower()}'))
        parts.extend(link(name, current) for name in sorted(members))
        parts.append('</details>')
    parts.append('<a class="evidence" href="/coverage/mui">Test results ↗</a>')
    return '\n'.join(parts)


def render_pages(demos, count, runtime):
    descriptions = json.loads((TEMPLATES / 'components.json').read_text())
    groups = {category: [] for category in CATEGORIES}
    pages = {}
    for view, notes in descriptions.items():
        demo = demos[view]
        for name, note in notes.items():
            if name in pages or name not in demo['components']:
                raise ValueError(f'Invalid component page for {name} in {view}')
            groups[demo['category']].append(name)
            pages[name] = (view, note)
    if len(pages) != count or set(descriptions) != demos.keys() - {'ThemePreview'}:
        raise ValueError('Every Material component and example needs a page')

    example = Template((TEMPLATES / 'example.html').read_text())
    theme = (TEMPLATES / 'theme.html').read_text()
    preview = (ASSETS / 'mui-preview.css').read_text()
    gallery = Gallery('mui', 'Material UI', 'component', lambda name: navigation(groups, name))
    write = gallery.write

    cards = []
    home = '<div class="crumb"><a href="/mui">Material UI</a>'
    for category, members in groups.items():
        note, icon = CATEGORIES[category]
        cards.append(f'''<a class="category" href="/mui/{slug(category)}">
          <div><svg viewBox="0 0 24 24"><path d="{icon}"/></svg><span>{len(members)} components</span></div>
          <h3>{category} <span>→</span></h3><p>{note}</p></a>''')
        examples = ''.join(
            f'''<article class="demo"><div class="preview" data-view="{view}" data-runtime="{runtime}"
              data-title="{label(next(iter(notes)))}"><span role="status">Loading preview…</span></div>
              <div class="demo-links">{''.join(link(name) for name in notes)}</div></article>'''
            for view, notes in descriptions.items() if demos[view]['category'] == category)
        write(category, category, note, f'''{home} / Components</div><h1>{category}</h1>
              <p class="lead">{note}</p><div class="demos">{examples}</div>''')
    overview = Template((TEMPLATES / 'overview.html').read_text())
    showcase_source = (EXAMPLES / 'showcase.tsx').read_text()
    public_source = showcase_source.replace('"../../modules/', '"ziran/')
    react = showcase_source.replace('"../../modules/react"', '"react"').replace('"../../modules/mui/material"', '"@mui/material"')
    source = (showcase_source.replace('import { useState }', 'import { createRoot, useState }')
              .replace('export function Showcase()', 'import "./showcase.css";\n\nexport function Showcase()')
              + '\n' + app_entry('Showcase'))
    sources = {name: demo['source'] for name, demo in demos.items()}
    sources['Showcase'] = source
    variants = language_examples('mui', sources)
    setup = ('<span id="entry-note">Save both files in <code>examples/my-demo/</code> of the Ziran SDK and run '
             '<code>./ziran run examples/my-demo/<span id="entry-file">main.tsx</span></code>.</span>')
    stylesheet = preview + '\n' + (EXAMPLES / 'showcase.css').read_text()
    runtimes = gallery_runtimes('mui', runtime, variants, {'showcase.css': stylesheet, 'preview.css': preview})
    showcase = example.substitute(
        layout='', view='Showcase', runtime=runtime,
        customize='<button class="plain" id="customize" aria-expanded="false" aria-controls="options">Customize</button>',
        settings=f'<div id="options" hidden>{theme}</div>',
        source_title='Source',
        # Keep the two displayed TSX components identical apart from imports.
        panel=source_panel('Showcase', public_source, variants['Showcase'], react=react, css='showcase.css', runtimes=runtimes)
              + f'<template id="tsx-entry">{escape(source)}</template>',
        file_note=setup,
        base_css=escape(stylesheet),
        filename='showcase.css', related='')
    write('', 'Components', 'Browse Material UI components, live examples and themes in Ziran.',
          overview.substitute(count=count, cards='\n'.join(cards), showcase=showcase))

    pages['Theme'] = ('ThemePreview', 'Your choices apply to every example in this browser. Copy the CSS to use them in your app.')
    for name, (view, note) in pages.items():
        editor = name == 'Theme'
        demo = demos[view]
        heading = 'Theme editor' if editor else label(name)
        crumb = home + (' / Customization' if editor else ' / ' + link(demo['category']))
        lead = re.match(r'.*?[.!?](?=\s|$)', note)[0]
        intro = f'{crumb}</div><h1>{heading}</h1><p class="lead">{escape(lead)}</p>'
        related = ''
        if not editor:
            siblings = [link(item, text=item) for item in demo['components'] if item != name]
            if siblings:
                related = '<h2>In this example</h2><div class="related">' + ''.join(siblings) + '</div>'
        content = example.substitute(
            layout=' editing' if editor else '', view=view, runtime=runtime,
            customize='' if editor else '<button class="plain" id="customize" aria-expanded="false" aria-controls="options">Customize</button>',
            settings=f'<div id="options" {"" if editor else "hidden"}>{theme}</div>',
            source_title='Source',
            panel=source_panel(name, demo['source'], variants[view], css='preview.css', runtimes=runtimes),
            file_note=setup + ('<a id="theme-download" download="theme.css">Download theme.css ↓</a>' if editor else ''),
            base_css=escape(preview), filename='preview.css', related=related)
        write(name, heading, note, intro + content)

    gallery.finish()
    print(f'Built {len(gallery.paths)} Material pages from {len(descriptions)} examples for {count} components')


if __name__ == '__main__':
    build()
