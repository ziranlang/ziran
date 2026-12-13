#!/usr/bin/env python3
"""Render the repository docs into the website.

Each Markdown file under docs/ becomes one page under site/docs/. Relative
links to other repository files are rewritten to their Gitea blob URLs so the
rendered pages never reference paths that do not exist on the site.

The guide list on site/docs.html is regenerated between its
"generated:docs" markers.

    python3 scripts/site_docs.py
"""
import posixpath
import re
from pathlib import Path
from shutil import copyfile

import markdown
from markdown.extensions.toc import slugify
from site_assets import version_assets

ROOT = Path(__file__).resolve().parent.parent
DOCS = ROOT / 'docs'
OUT = ROOT / 'site' / 'docs'
BLOB = 'https://git.waozi.xyz/ziran/ziran/src/branch/master'

HEADER = '''<!doctype html>
<html lang="en">
<head>
  <meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1"><meta name="theme-color" content="#f7f3eb">
  <meta name="description" content="{description}">
  <title>{title} — Ziran docs</title><link rel="canonical" href="https://ziran-lang.org/docs/{name}"><link rel="icon" href="../assets/logo-capybara.png" type="image/png"><link rel="stylesheet" href="../styles.css"><meta property="og:type" content="article"><meta property="og:title" content="{title} — Ziran docs"><meta name="twitter:card" content="summary"><script defer src="../site.js"></script>
</head>
<body><a class="skip-link" href="#main">Skip to content</a><header class="site-header"><div class="site-header-inner"><a class="brand" href="../index.html"><img class="brand-icon" src="../assets/logo-capybara.png" alt="" width="36" height="36"><span>Ziran</span></a><button class="menu-button" type="button" aria-expanded="false" aria-controls="primary-nav">Menu</button><nav class="header-nav" id="primary-nav" aria-label="Primary"><a href="../get-started.html">Get started</a><a href="../examples.html">Examples</a><a href="../ui.html">UI</a><a href="../docs.html" aria-current="page">Docs</a><a href="../coverage.html">Coverage</a><a href="https://kryonlabs.com">Kryon ↗</a><a href="https://git.waozi.xyz/ziran/ziran">Gitea ↗</a><button class="theme-toggle" type="button" aria-label="Switch color theme"></button></nav></div></header>
<main id="main" class="article-layout">
  <div class="article-head"><p class="eyebrow">Documentation</p><h1 id="{heading_id}">{heading}</h1><p>{description}</p></div>
  <div class="article-grid"><article class="article-body">
'''

FOOTER = '''  </article></div>
</main>
<footer><div class="footer-top"><a class="brand" href="../index.html"><img class="brand-icon" src="../assets/logo-capybara.png" alt="" width="36" height="36"><span>Ziran</span></a><nav aria-label="Footer"><a href="../get-started.html">Get started</a><a href="../examples.html">Examples</a><a href="../ui.html">UI</a><a href="../docs.html">Docs</a><a href="../coverage.html">Coverage</a><a href="../index.html#support">Support</a><a href="https://kryonlabs.com">Kryon ↗</a><a href="https://git.waozi.xyz/ziran/ziran">Gitea ↗</a></nav></div><div class="footer-bottom"><p>A language for useful software.</p><p>© 2026 Kryon Labs · <a href="https://waozi.xyz/">Made by Waozi</a></p></div></footer></body>
</html>
'''

DESCRIPTIONS = {
    'architecture': 'How the compiler, runtime, UI and modules are layered in one C codebase.',
    'bundle': 'The ZX image format: the portable linking and execution boundary.',
    'c99': 'The portable C99 frontend: source modules, supported constructs and documented limits.',
    'lua': 'The Lua frontend: Lua 5.1 with LuaJIT extensions compiled to ZX by the C compiler.',
    'packaging': 'Projects, ziran.toml manifests, locks, packages and per-target builds.',
    'security-audits': 'Security audits of the Ziran compiler, runtime and modules.',
    'typescript': 'The checked TypeScript/TSX subset and the native C generation pipeline.',
    'vision': 'The long-term vision: a portable operating system built on ZX images.',
}


def rewrite_links(html: str, name: str) -> str:
    """Keep rendered guides local and link repository files with their extension."""
    pattern = re.compile(r'href="([^"]+)"')

    def replace(match: re.Match) -> str:
        href = match.group(1)
        if href.startswith(('http://', 'https://', '#', 'mailto:')):
            return match.group(0)
        path, _, fragment = href.partition('#')
        repo_path = posixpath.normpath(posixpath.join('docs', path))
        if repo_path.startswith('..'):
            return match.group(0)
        if repo_path.startswith('docs/') and (ROOT / repo_path).is_file() and repo_path.endswith('.md'):
            target = f'{Path(repo_path).stem}.html'
        else:
            target = f'{BLOB}/{repo_path}'
        if fragment:
            target = f'{target}#{fragment}'
        return f'href="{target}"'

    return pattern.sub(replace, html)


def render() -> list[tuple[str, str, str]]:
    OUT.mkdir(parents=True, exist_ok=True)
    pages = []
    for source in sorted(DOCS.glob('*.md')):
        name = source.stem
        text = source.read_text(encoding='utf-8')
        heading_match = re.search(r'^#\s+(.+)$', text, re.MULTILINE)
        heading = heading_match.group(1).strip() if heading_match else name
        title = heading.split('—')[0].strip()
        description = DESCRIPTIONS.get(name, title)
        body = markdown.markdown(
            text,
            extensions=['fenced_code', 'tables', 'sane_lists', 'toc'],
            output_format='html5',
        )
        # Embedded diagrams need their original relative URLs on the site.
        for image in re.findall(r'<img\b[^>]*\bsrc="([\w.-]+\.svg)"', body):
            copyfile(DOCS / image, OUT / image)
        body = rewrite_links(body, name)
        body = re.sub(r'^<h1[^>]*>.*?</h1>\n?', '', body, count=1, flags=re.DOTALL)
        page = HEADER.format(title=title, name=name, heading=heading, heading_id=slugify(heading, '-'),
                             description=description) + body + FOOTER
        target = OUT / f'{name}.html'
        target.write_text(page, encoding='utf-8')
        pages.append((name, heading, description))
        print(f'{target.relative_to(ROOT)} ({len(page)} bytes)')
    return pages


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
