"""Shared page layout and content-versioned web previews for the UI galleries."""

import hashlib
import json
import os
import shutil
from tempfile import TemporaryDirectory
from html import escape
from pathlib import Path
import re
from string import Template
import subprocess
from time import perf_counter

from site_header import site_header
from site_preview_cache import SUFFIXES, runner_cache

ROOT = Path(__file__).resolve().parent.parent
SITE = ROOT / 'site'
ASSETS = SITE / 'assets'
CUI_REFERENCE = 'https://yappologistic.github.io/CUI/#/'


def compile_preview(library, entry, *, group=None):
    stem = f'{library}-gallery'
    output = ASSETS / f'{group or library}-runtime'
    started = perf_counter()
    store = runner_cache()
    files = store.load(stem) if store else None
    reused = files is not None
    if not reused:
        subprocess.run(['./ziran', 'build', entry, '--target', 'web', '-o', ROOT / 'build' / stem],
                       cwd=ROOT, check=True)
        files = {suffix: path.read_bytes() for suffix in SUFFIXES
                 if (path := ROOT / 'build' / (stem + suffix)).is_file()}
    output.mkdir(exist_ok=True)

    # Version each dependency before hashing its importer, including the
    # Emscripten loader and Wasm binary for a native widget library.
    def publish(suffix, *dependencies):
        name = stem + suffix
        data = files[suffix]
        for url in dependencies:
            original = url.split('?')[0].encode()
            if original not in data:
                raise ValueError(f'{name} does not reference {original!r}')
            data = data.replace(original, url.encode())
        (output / name).write_bytes(data)
        return f'{name}?v={hashlib.sha256(data).hexdigest()[:12]}'

    imports = [publish('-web.zx')]
    if '-native-module.mjs' in files:
        imports.append(publish('-native-module.mjs', publish('.wasm')))
        for suffix in ('-native-derive-worker.js', '-native-theora-licenses.txt'):
            if suffix in files:
                (output / (stem + suffix)).write_bytes(files[suffix])
    script = publish('.js', *imports)
    if store and not reused:
        store.save(stem, files)
    action = 'Reused' if reused else 'Built'
    print(f'{action} {stem} in {perf_counter() - started:.2f}s', flush=True)
    return f'/assets/{output.name}/{script}'


def slug(name):
    return re.sub(r'([a-z])([A-Z])', r'\1-\2', name).lower().replace(' ', '-')


class Gallery:
    def __init__(self, library, product, item, navigation, stylesheet=None):
        self.library = library
        self.product = product
        self.item = item
        self.navigation = navigation
        self.stylesheet = stylesheet
        self.page = Template((ROOT / 'scripts/gallery.html').read_text())
        self.tool = (ROOT / 'scripts' / library / 'tool.html').read_text()
        self.paths = set()
        (SITE / library).mkdir(exist_ok=True)

    def write(self, name, title, note, content):
        path = '/' + self.library + ('/' + slug(name) if name else '')
        if path in self.paths:
            raise ValueError(f'Duplicate gallery path {path}')
        self.paths.add(path)
        assets = '../assets' if name else 'assets'
        styles = ''
        if self.stylesheet:
            styles = f'<link rel="stylesheet" href="{assets}/{self.stylesheet}" />'
        html = self.page.substitute(
            title=escape(title), description=escape(note), path=path, assets=assets,
            header=site_header(path),
            product=self.product, library=self.library, item=self.item.capitalize(),
            items=self.item + 's', tool=self.tool, styles=styles,
            navigation=self.navigation(name), content=content)
        (SITE / (path[1:] + '.html')).write_text(html)

    def finish(self):
        for old in (SITE / self.library).glob('*.html'):
            if (f'/{self.library}/{old.stem}' not in self.paths and
                    f'· Ziran {self.product}</title>' in old.read_text()):
                old.unlink()
        sitemap = SITE / 'sitemap.xml'
        base = '  <url><loc>https://ziran-lang.org/'
        text = sitemap.read_text()
        section = re.compile('(?:' + re.escape(base + self.library) + r'(?:/[^<]*)?</loc></url>\n)+')
        entries = ''.join(f'{base}{path[1:]}</loc></url>\n' for path in sorted(self.paths))
        # Rebuilding one gallery must leave the order of the other sections intact.
        if section.search(text):
            text = section.sub(entries, text)
        else:
            marker = base + 'coverage</loc></url>'
            text = text.replace(marker, entries + marker)
        sitemap.write_text(text)


def language_examples(library, sources):
    """Generate entry files together and format the displayed C with the SDK style."""
    result = subprocess.run(['node', ROOT / 'scripts/gallery-examples.js'], cwd=ROOT,
                            input=json.dumps(dict(library=library, sources=sources)),
                            text=True, stdout=subprocess.PIPE, check=True)
    variants = json.loads(result.stdout)
    cache_home = Path(os.environ.get('XDG_CACHE_HOME', ''))
    if not cache_home.is_absolute():
        cache_home = Path.home() / '.cache'
    formatter = os.environ.get('CLANG_FORMAT') or str(cache_home / 'ziran/format-tools/bin/clang-format')
    if not Path(formatter).is_file():
        formatter = shutil.which('clang-format-19')
    if not formatter:
        raise RuntimeError('Install clang-format 19 as described in tools/format.py')
    with TemporaryDirectory(prefix='ziran-samples-') as scratch:
        files = {name: Path(scratch) / f'{name}.c' for name in variants}
        for name, path in files.items():
            path.write_text(variants[name]['c'])
        subprocess.run([formatter, '-style=file:' + str(ROOT / '.clang-format'), '-i', *files.values()], check=True)
        for name, path in files.items():
            variants[name]['c'] = path.read_text()
    return variants


def javascript_view(source):
    """Turn a standalone JavaScript entry into a module that builds its view on demand."""
    imports = re.match(r'(?:import\b[^;]*;\n+)*', source)[0]
    body = re.sub(r'^export function ', 'function ', source[len(imports):], flags=re.M)
    # The gallery frame is the window, so return the single child the entry gives it.
    window = re.search(r'^export default \(\n *<window\b[^>]*>\n *(.*)\n *</window>\n\);\n\Z', body, re.M | re.S)
    if not window:
        raise ValueError('A JavaScript gallery entry must export one window')
    child = window[1]
    if child.startswith('{') and child.endswith('}') and '{' not in child[1:-1]:
        child = child[1:-1]
    return imports + 'export default function () {\n' + body[:window.start()] + f'return (\n{child}\n);\n}}\n'


def gallery_runtimes(library, runtime, variants, styles=None):
    """Bundle each frontend once. Instantiate only the example in this frame."""
    runtimes = {'tsx': runtime}
    with TemporaryDirectory(prefix='ziran-gallery-') as directory:
        # Relative imports must resolve from the directory the compiler sees,
        # not from a symlinked TMPDIR path.
        directory = os.path.realpath(directory)
        staging = Path(directory)
        modules = os.path.relpath(ROOT / 'modules', staging)
        prefix = 'ziran/cui/' if library == 'cui' else '../../modules/'
        local = modules + ('/cui/' if library == 'cui' else '/')
        for filename, css in (styles or {}).items():
            (staging / filename).write_text(css)
        for language in ('js', 'c', 'lua'):
            imports = []
            javascript = language == 'js'
            suffix = 'jsx' if javascript else language
            for name, sources in variants.items():
                path = staging / f'{name}.{suffix}'
                source = sources[language].replace('"' + prefix, '"' + local)
                # Each download returns a window. Delay its construction until the
                # document is mounted, just as the TSX gallery does for its views.
                if javascript:
                    source = javascript_view(source)
                    imports.append(f'import {name} from "./{path.name}";')
                elif language == 'lua':
                    source = 'return function()\n' + source.removeprefix('--!view\n') + 'end\n'
                    imports.append(f'import {name} from "./{path.name}";')
                else:
                    source = f'#define zx_view gallery_{name}\n' + source
                    imports.append(f'import {{ gallery_{name} as {name} }} from "./{path.name}";')
                path.write_text(source)
            # The JavaScript examples are selected from a JavaScript entry.
            views = 'const views = ' if javascript else 'const views: Record<string, () => any> = '
            state = 'let preview;' if javascript else 'let preview: JSX.Element | undefined;'
            assertion = '' if javascript else '!'
            child = '' if javascript else '.children[0]'
            entry = staging / ('gallery.jsx' if javascript else 'gallery.tsx')
            entry.write_text('\n'.join(imports) + f'''
{views}{{ {', '.join(variants)} }};
{state}
function render() {{
  if (!preview) {{
    const name = document.querySelector("html"){assertion}.id;
    preview = views[name](){child};
  }}
  return preview;
}}
export default <window title="{library}" bg="#ffffff"><div>{{render()}}</div></window>;
''')
            runtimes[language] = compile_preview(f'{library}-{language}', entry, group=library)
    return runtimes


def source_panel(name, source, variants, *, react=None, css=None, runtimes=None, extension='tsx', filenames=None):
    examples = {'tsx': ('TSX', source), 'js': ('JavaScript', variants['js']),
                'lua': ('Lua', variants['lua']), 'c': ('C', variants['c'])}
    for key, label in [('java', 'Java'), ('py', 'Python')]:
        if key in variants:
            examples[key] = (label, variants[key])
    if react:
        examples['react'] = ('React', react)
    if css:
        examples['css'] = ('CSS', '')
    if runtimes:
        examples['tsx'] = ('TypeScript', source)
    tabs, panels = [], []
    for key, (label, text) in examples.items():
        active = key == 'tsx'
        selected = 'true' if active else 'false'
        filename = {'react': 'Showcase.tsx', 'css': css, 'tsx': f'main.{extension}',
                    'js': 'main.js' if extension == 'ts' else 'main.jsx'}.get(key, f'main.{key}')
        if filenames:
            filename = filenames[key]
        runtime = f' data-runtime="{runtimes[key]}"' if runtimes and key in runtimes else ''
        tabs.append(f'<button type="button" role="tab" id="tab-{key}" aria-selected="{selected}" '
                    f'aria-controls="{key}" tabindex="{0 if active else -1}" data-tab="{key}"{runtime}>{label}</button>')
        hidden = '' if active else ' hidden'
        language = Path(filename).suffix[1:]
        focus = f' data-focus="{escape(name)}"' if name else ''
        panels.append(f'<pre role="tabpanel" tabindex="0" id="{key}" aria-labelledby="tab-{key}" '
                      f'data-file="{filename}"{hidden}><code class="language-{language}"{focus}>'
                      f'{escape(text)}</code></pre>')
    return (f'<div class="source"><div class="source-bar">'
            f'<div role="tablist" aria-label="Example language">{"".join(tabs)}</div>'
            f'<button type="button" id="copy">Copy</button></div>{"".join(panels)}</div>')
