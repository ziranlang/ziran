"""Shared page layout and content-versioned web previews for the UI galleries."""

import hashlib
from html import escape
from pathlib import Path
import re
from string import Template
import subprocess

ROOT = Path(__file__).resolve().parent.parent
SITE = ROOT / 'site'
ASSETS = SITE / 'assets'
CUI_REFERENCE = 'https://yappologistic.github.io/CUI/#/'


def compile_preview(library, entry, native=False):
    stem = f'{library}-gallery'
    output = ASSETS / f'{library}-runtime'
    subprocess.run(['./ziran', 'build', entry, '--target', 'web', '-o', ROOT / 'build' / stem],
                   cwd=ROOT, check=True)
    output.mkdir(exist_ok=True)

    # Version each dependency before hashing its importer, including the
    # Emscripten loader and Wasm binary for a native widget library.
    def publish(suffix, *dependencies):
        name = stem + suffix
        data = (ROOT / 'build' / name).read_bytes()
        for url in dependencies:
            original = url.split('?')[0].encode()
            if original not in data:
                raise ValueError(f'{name} does not reference {original!r}')
            data = data.replace(original, url.encode())
        (output / name).write_bytes(data)
        return f'{name}?v={hashlib.sha256(data).hexdigest()[:12]}'

    imports = [publish('-web.zx')]
    if native:
        imports.append(publish('-native-module.mjs', publish('.wasm')))
    script = publish('.js', *imports)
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


def highlight(source, name):
    tokens = re.compile(r'("(?:\\.|[^"\\])*")|(<\/?(\w+))|\b(\w+)(?=\()|\b(?:import|from|export|default|const|let|if|for|function|return|true|false|null)\b')
    parts = []
    offset = 0
    for match in tokens.finditer(source):
        parts.append(escape(source[offset:match.start()]))
        kind = 'string' if match[1] else 'tag' if match[2] or match[4] else 'keyword'
        if name and name in (match[3], match[4]):
            kind += ' focus-tag'
        parts.append(f'<span class="{kind}">{escape(match[0])}</span>')
        offset = match.end()
    parts.append(escape(source[offset:]))
    return ''.join(parts)
