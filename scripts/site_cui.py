"""Build the CUI reference and live previews from the public binding inventory."""

from html import escape
import json
import os
from pathlib import Path
import re
from string import Template
from tempfile import TemporaryDirectory

from site_gallery import ASSETS, CUI_REFERENCE, ROOT, Gallery, compile_preview, gallery_runtimes, language_examples, slug, source_panel

TEMPLATES = ROOT / 'scripts/cui'
EXAMPLES = ROOT / 'examples/cui-gallery/examples.tsx'
CATEGORIES = {
    'Surface': 'Create a drawing surface and mount it in a Ziran view.',
    'Layout': 'Arrange controls in a stack or a wrapping row.',
    'Content': 'Display headings, live text and a series of values.',
    'Controls': 'Handle actions, edit text and collect input.',
}


def link(name, current=None, title=None):
    active = ' aria-current="page"' if name == current else ''
    path = '/cui/' + slug(name) if name else '/cui'
    return f'<a href="{path}"{active}>{title or name}</a>'


def navigation(groups, current):
    items = [link('', current, 'Overview'), link('Playground', current),
             '<div class="kicker">API reference</div>']
    for category, members in groups.items():
        items.append(f'<details open><summary>{category}</summary>')
        items.append(link(category, current, f'All {category.lower()}'))
        items.extend(link(name, current) for name in members)
        items.append('</details>')
    items.append(f'<a class="evidence" href="{CUI_REFERENCE}">CUI reference ↗</a>')
    items.append('<a class="evidence" href="/coverage/cui">Test results ↗</a>')
    return '\n'.join(items)


def examples(functions):
    # Each named export owns its state and can also run as a standalone entry.
    demos = {}
    for match in re.finditer(r'^export function (\w+)\(.*?^\}', EXAMPLES.read_text(), re.M | re.S):
        name, body = match[1], match[0]
        used = sorted(functions.intersection(re.findall(r'\b(\w+)\(', body)))
        imports = ', '.join(used)
        if len(imports) > 50:
            imports = '\n  ' + ',\n  '.join(used) + '\n'
        else:
            imports = ' ' + imports + ' '
        height = int(re.search(r'height:(\d+)px', body)[1])
        source = f'''import {{{imports}}} from "ziran/cui/cui";

{body}

const content = {name}(() => false);
export default (
  <window title="CUI · {name}" w={{640}} h={{{height}}} bg="#ffffff">
    {{content}}
  </window>
);
'''
        demos[name] = (source, used)
    return demos


def build():
    inventory = json.loads((ROOT / 'tests/coverage/cui/inventory.json').read_text())
    functions = {item['id']: item for item in inventory['features'] if not item['id'].startswith('upstream/')}
    module = ROOT / 'modules/cui'
    bindings = (module / 'cui.d.ts').read_text()
    exported = set(re.findall(r'^export declare function (\w+)\(', bindings, re.M))
    # ZX descriptors keep parameter types and positions. Use the declarations
    # that produced them for the original parameter names in the reference.
    source = (module / 'cui.c').read_text()
    declaration = re.search(r'zxv_type_source\(\s*((?:"(?:[^"\\]|\\.)*"\s*)+)\);', source)
    if not declaration:
        raise ValueError('Missing CUI public type declarations')
    literals = re.findall(r'"(?:[^"\\]|\\.)*"', declaration[1])
    public = ''.join(json.loads(literal) for literal in literals)
    signatures = dict(re.findall(r'^export declare function (\w+)(\(.*?\): [^;]+);', public, re.M))
    notes = json.loads((TEMPLATES / 'functions.json').read_text())
    if not (functions.keys() == notes.keys() == exported == signatures.keys()):
        raise ValueError('CUI pages, coverage inventory and public bindings must agree')
    demos = examples(set(functions))
    variants = language_examples('cui', {name: demo[0] for name, demo in demos.items()})
    with TemporaryDirectory(prefix='ziran-cui-') as directory:
        # Relative imports must resolve from the directory the compiler sees,
        # not from a symlinked TMPDIR path.
        directory = os.path.realpath(directory)
        entry = Path(directory) / 'gallery.tsx'
        path = json.dumps(os.path.relpath(EXAMPLES.with_suffix(''), directory))
        names = ', '.join(demos)
        entry.write_text(f'''import {{ {names} }} from {path};
const views: Record<string, (dark: () => boolean) => JSX.Element> = {{ {names} }};
let preview: JSX.Element | undefined;
function render() {{
  if (!preview) {{
    const name = document.querySelector("html")!.id;
    preview = views[name](() => document.querySelector("body")!.id === "dark");
  }}
  return preview;
}}
export default <window title="cui" bg="#ffffff"><div>{{render()}}</div></window>;
''')
        runtime = compile_preview('cui', entry)

    runtimes = gallery_runtimes('cui', runtime, variants)
    assets = json.loads((module / 'zx-package.json').read_text())['assets']
    notices = [path.read_text() for pattern in assets for path in sorted(module.glob(pattern))]
    (ASSETS / 'cui-runtime/licenses.txt').write_text('\n\n'.join(notices))

    groups = {category: [] for category in CATEGORIES}
    for name, item in functions.items():
        groups[item['category']].append(name)
    gallery = Gallery('cui', 'CUI', 'function', lambda name: navigation(groups, name),
                      stylesheet='cui-gallery.css')
    stage = Template((TEMPLATES / 'stage.html').read_text())
    example = Template((TEMPLATES / 'example.html').read_text())
    cards = []
    for category, members in groups.items():
        note = CATEGORIES[category]
        art = (TEMPLATES / f'{slug(category)}.svg').read_text()
        links = ''.join(link(name) for name in members)
        cards.append(f'''<section class="group {slug(category)}">
          {art}<div><h3>{link(category, title=category + ' <span>→</span>')}</h3>
          <div class="functions">{links}</div></div></section>''')
        rows = ''.join(link(name, title=f'<strong>{name}</strong><span>{escape(notes[name][1])}</span>')
                       for name in members)
        gallery.write(category, category, note, f'''<div class="crumb">{link('', title='CUI')} / API reference</div>
          <h1>{category}</h1><p class="lead">{note}</p><div class="list">{rows}</div>''')
    overview = Template((TEMPLATES / 'overview.html').read_text())
    gallery.write('', 'Widget library', 'Explore CUI in Ziran with live controls, charts and TSX, JavaScript, Lua and C examples.',
                  overview.substitute(reference=CUI_REFERENCE, cards='\n'.join(cards), count=len(functions),
                                      wave=stage.substitute(view='Wave', runtime=runtime,
                                                            label='Waveform', action=link('lineChart', title='View code'))))

    notes['Playground'] = ['Sampler', 'Name your series, adjust the level and press Record to plot a point. The chart keeps the last 24 samples.']
    for name, (demo, note) in notes.items():
        source, used = demos[demo]
        crumb = link('', title='CUI')
        signature = ''
        if name in functions:
            if name not in used:
                raise ValueError(f'{demo} does not use {name}')
            crumb += ' / ' + link(functions[name]['category'])
            signature = f'<div class="signature"><code>{name}{escape(signatures[name])}</code></div>'
            if name == 'textarea':
                signature += '<p>This example requires the <a href="/cui#sdk">current SDK source</a>.</p>'
        related = ''.join(link(other) for other in used if other != name)
        content = example.substitute(crumb=crumb, name=name, note=escape(note),
                                     signature=signature, panel=source_panel(name, source, variants[demo], runtimes=runtimes),
                                     stage=stage.substitute(view=demo, runtime=runtime,
                                                            label='Live preview', action=''),
                                     related=related)
        gallery.write(name, name, note, content)
    gallery.finish()
    print(f'Built {len(gallery.paths)} CUI pages from {len(demos)} examples for {len(functions)} functions')


if __name__ == '__main__':
    build()
