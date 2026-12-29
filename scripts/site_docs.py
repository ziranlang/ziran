#!/usr/bin/env python3
"""Render the repository docs into the website.

Each Markdown file under docs/ becomes a page under site/docs/. Relative
links to other repository files are rewritten to their Gitea blob URLs so the
rendered pages never reference paths that do not exist on the site. The
retired /docs/zx page becomes a pointer to the canonical /zx specification.

The guide list on site/docs.html is regenerated between its
"generated:docs" markers.

    python3 scripts/site_docs.py
"""
import posixpath
import re
from html import escape
from pathlib import Path
from shutil import copyfile

import markdown
from markdown.extensions.toc import slugify
from site_assets import version_assets
from site_header import site_header

ROOT = Path(__file__).resolve().parent.parent
DOCS = ROOT / 'docs'
OUT = ROOT / 'site' / 'docs'
ZX = ROOT / 'docs' / 'zx' / 'image.md'
BLOB = 'https://git.waozi.xyz/ziran/ziran/src/branch/master'

HEADER = '''<!doctype html>
<html lang="en">
<head>
  <meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1"><meta name="theme-color" content="#ffffff">
  <meta name="description" content="{description}">
  <title>{title} — Ziran docs</title><link rel="canonical" href="https://ziran-lang.org/docs/{name}"><link rel="icon" href="../assets/logo-capybara.png" type="image/png"><script src="../assets/header.js"></script><link rel="stylesheet" href="../assets/header.css"><link rel="stylesheet" href="../styles.css"><meta property="og:type" content="article"><meta property="og:title" content="{title} — Ziran docs"><meta name="twitter:card" content="summary"><script defer src="../site.js"></script>
<link rel="stylesheet" href="../assets/guides.css">
{extra_styles}</head>
<body><a class="skip-link" href="#main">Skip to content</a>{header}
<main id="main" class="article-layout">
  <div class="article-head"><p class="eyebrow">Documentation</p><h1 id="{heading_id}">{heading}</h1><p>{description}</p></div>
  <div class="article-grid">{navigation}<article class="article-body">
'''

FOOTER = '''  </article></div>
</main>
<footer><div class="footer-top"><a class="brand" href="../index.html"><img class="brand-icon" src="../assets/logo-capybara.png" alt="" width="36" height="36"><span>Ziran</span></a><nav aria-label="Footer"><a href="../get-started.html">Get started</a><a href="../examples.html">Examples</a><a href="../ui.html">UI</a><a href="../docs.html">Docs</a><a href="../coverage.html">Coverage</a><a href="../index.html#support">Support</a><a href="../showcase.html">Showcase</a><a href="https://git.waozi.xyz/ziran/ziran">Gitea ↗</a></nav></div><div class="footer-bottom"><p>A language for useful software.</p><p>© 2026 Kryon Labs · <a href="https://waozi.xyz/">Made by Waozi</a></p></div></footer></body>
</html>
'''

DESCRIPTIONS = {
    'architecture': 'From one ZX image to the interpreter, browser or native code.',
    'embedding': 'Host a ZX interface inside an X11 window.',
    'ui-components': 'Components, layouts, forms and reactive bindings.',
    'windows': 'Build tools and native executables for Windows.',
    'compiler-cache': 'Which files the compiler keeps and when it clears them.',
    'data-formats': 'Shared Markdown, CSV and JSON processing, library adapters and measured format coverage.',
    'c99': 'The portable C99 language: source modules, supported constructs and documented limits.',
    'java': 'The experimental Java source subset, module imports and execution on ZX.',
    'libgdx': 'Run Petal Catch, edit the game and build a portable copy.',
    'lua': 'Lua 5.1, LuaJIT extensions and shared ZX modules.',
    'python': 'Compile Python programs into ZX, import modules and understand the measured language subset.',
    'packaging': 'Projects, ziran.toml manifests, locks, packages and per-target builds.',
    'security-audits': 'Security audits of the Ziran compiler, runtime and modules.',
    'typescript': 'Type checking, ZX modules and native builds with LLVM.',
    'vision': 'A portable operating system built on ZX images.',
}


def rewrite_links(html: str, source: Path) -> str:
    """Keep rendered guides local and link repository files with their extension."""
    pattern = re.compile(r'href="([^"]+)"')

    def replace(match: re.Match) -> str:
        href = match.group(1)
        if href.startswith(('http://', 'https://', '#', 'mailto:')):
            return match.group(0)
        path, _, fragment = href.partition('#')
        directory = source.parent.relative_to(ROOT).as_posix()
        repo_path = posixpath.normpath(posixpath.join(directory, path))
        if repo_path.startswith('..'):
            return match.group(0)
        if ROOT / repo_path == ZX:
            target = '../zx.html'
        elif repo_path.startswith('docs/') and (ROOT / repo_path).is_file() and repo_path.endswith('.md'):
            target = f'{Path(repo_path).stem}.html'
        else:
            target = f'{BLOB}/{repo_path}'
        if fragment:
            target = f'{target}#{fragment}'
        return f'href="{target}"'

    return pattern.sub(replace, html)


def section_links(body: str) -> str:
    headings = re.findall(r'<h2 id="([^"]+)">(.*?)</h2>', body, re.DOTALL)
    if len(headings) < 2:
        return ''
    links = []
    for anchor, title in headings:
        label = re.sub(r'<[^>]+>', '', title).strip()
        links.append(f'<a href="#{anchor}">{label}</a>')
    return ('<nav class="page-toc guide-toc" aria-label="On this page">'
            '<strong>On this page</strong>' + ''.join(links) + '</nav>')


def render(sources: list[Path] | None = None) -> list[tuple[str, str, str]]:
    OUT.mkdir(parents=True, exist_ok=True)
    pages = []
    if sources is None:
        sources = sorted(DOCS.glob('*.md'))
    for source in sources:
        name = source.stem
        text = source.read_text(encoding='utf-8')
        heading_match = re.search(r'^#\s+(.+)$', text, re.MULTILINE)
        heading = heading_match.group(1).strip() if heading_match else name
        title = heading.split('—')[0].strip()
        description = DESCRIPTIONS.get(name, title)
        converter = markdown.Markdown(
            extensions=['fenced_code', 'tables', 'sane_lists', 'toc'],
            output_format='html5',
        )
        body = converter.convert(text)
        # Embedded diagrams need their original relative URLs on the site.
        for image in re.findall(r'<img\b[^>]*\bsrc="([\w.-]+\.svg)"', body):
            copyfile(source.parent / image, OUT / image)
        body = rewrite_links(body, source)
        body = re.sub(r'^<h1[^>]*>.*?</h1>\n?', '', body, count=1, flags=re.DOTALL)
        extra_styles = ''
        navigation = section_links(body)
        page = HEADER.format(
            navigation=navigation, extra_styles=extra_styles, header=site_header(f'docs/{name}'),
            title=title, name=name, heading=heading, heading_id=slugify(heading, '-'),
            description=description,
        ) + body + FOOTER
        target = OUT / f'{name}.html'
        target.write_text(page, encoding='utf-8')
        pages.append((name, heading, description))
        print(f'{target.relative_to(ROOT)} ({len(page)} bytes)')
    return pages


POINTER = '''  <p>The ZX01 specification moved to
  <a href="../zx.html">ziran-lang.org/zx</a>.</p>
'''


def write_pointer() -> None:
    """One-line pointer for the retired /docs/zx page."""
    heading = 'ZX01 specification'
    page = HEADER.format(
        navigation='', extra_styles='', header=site_header('docs/zx'),
        title=heading, name='zx', heading=heading, heading_id=slugify(heading, '-'),
        description='Moved to the canonical ZX01 specification.',
    ) + POINTER + FOOTER
    # The pointer's canonical URL is the page it points at, and the meta
    # refresh sends browsers straight there.
    page = page.replace('<link rel="canonical" href="https://ziran-lang.org/docs/zx">',
                        '<link rel="canonical" href="https://ziran-lang.org/zx">'
                        '<meta http-equiv="refresh" content="0; url=../zx.html">')
    target = OUT / 'zx.html'
    target.write_text(page, encoding='utf-8')
    print(f'{target.relative_to(ROOT)} pointer ({len(page)} bytes)')


def update_hub(pages: list[tuple[str, str, str]]) -> None:
    hub = ROOT / 'site' / 'docs.html'
    text = hub.read_text(encoding='utf-8')
    items = ''.join(
        f'<a href="docs/{name}.html">{heading}<span>{description}</span></a>'
        for name, heading, description in pages
    )
    marker = re.compile(r'<!-- generated:docs -->.*?<!-- /generated:docs -->', re.DOTALL)
    if not marker.search(text):
        raise SystemExit('docs.html is missing the generated:docs markers')
    text = marker.sub(f'<!-- generated:docs -->{items}<!-- /generated:docs -->', text)
    hub.write_text(text, encoding='utf-8')
    print(f'{hub.relative_to(ROOT)} guide list updated')


def main() -> None:
    pages = render()
    write_pointer()
    update_hub(pages)
    sitemap = ROOT / 'site' / 'sitemap.xml'
    text = sitemap.read_text(encoding='utf-8')
    text = re.sub(r'  <url><loc>https://ziran-lang.org/docs/[^<]+</loc></url>\n', '', text)
    guides = ''.join(
        f'  <url><loc>https://ziran-lang.org/docs/{name}</loc></url>\n'
        for name, _, _ in pages
    )
    sitemap.write_text(text.replace('</urlset>', guides + '</urlset>'), encoding='utf-8')
    version_assets()


if __name__ == '__main__':
    main()
