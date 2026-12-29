#!/usr/bin/env python3
"""Version local stylesheet and script URLs by their contents before deployment."""

from functools import cache
import hashlib
from pathlib import Path
import re
import subprocess

import site_benchmarks
import site_cui
import site_frameworks
import site_mui
import site_ui
from site_header import sync_header


SITE = Path(__file__).resolve().parent.parent / "site"


def asset_version(asset):
    return hashlib.sha256(asset.read_bytes()).hexdigest()[:12]


def version_urls(page, text, version=asset_version):
    pattern = re.compile(r'((?:href|src|data-runtime)=")([^"?#]+\.(?:css|js))(?:\?[^"#]*)?(#[^"]*)?"')
    def replace(match):
        path = match[2]
        if path.startswith(("https://", "http://", "//")):
            return match[0]
        asset = (SITE / path[1:] if path.startswith('/') else page.parent / path).resolve()
        if not asset.is_relative_to(SITE) or not asset.is_file():
            raise ValueError(f"Missing local asset in {page}: {path}")
        digest = version(asset)
        return f'{match[1]}{path}?v={digest}{match[3] or ""}"'

    return pattern.sub(replace, text)


def version_assets(pages=None):
    # Bundle only the site's grammars, served from the same origin as the examples.
    root = SITE.parent
    license_text = (root / 'node_modules/prismjs/LICENSE').read_text()
    subprocess.run([root / 'node_modules/.bin/esbuild', 'scripts/site-syntax.js',
                    '--bundle', '--minify', '--outfile=site/assets/syntax.js',
                    f'--banner:js=/*! PrismJS\n{license_text}*/'], cwd=root, check=True)
    # The bundle is now fixed for this pass. A later build gets fresh hashes.
    version = cache(asset_version)
    count = 0
    if pages is None:
        pages = sorted(SITE.rglob("*.html"))
    for page in pages:
        text = page.read_text()
        # Keep the static header in sync on hand-written pages as well.
        route = page.relative_to(SITE).with_suffix('').as_posix()
        updated = sync_header(text, route)
        if '<code class="language-' in updated and 'assets/syntax.js' not in updated:
            assets = '../' * route.count('/') + 'assets'
            imports = (f'<link rel="stylesheet" href="{assets}/syntax.css" />\n'
                       f'    <script defer data-manual src="{assets}/syntax.js"></script>\n')
            updated = updated.replace('</head>', imports + '  </head>', 1)
        updated = version_urls(page, updated, version)
        if updated != text:
            page.write_text(updated)
            count += 1
    print(f"Versioned asset URLs in {count} pages")


if __name__ == "__main__":
    site_benchmarks.build()
    site_mui.build()
    site_cui.build()
    site_frameworks.build()
    site_ui.build()
    version_assets()
