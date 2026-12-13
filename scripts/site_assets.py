#!/usr/bin/env python3
"""Version local stylesheet and script URLs by their contents before deployment."""

import hashlib
from pathlib import Path
import re

import site_cui
import site_mui


SITE = Path(__file__).resolve().parent.parent / "site"


def version_assets():
    pattern = re.compile(r'((?:href|src)=")([^"?#]+\.(?:css|js))(?:\?[^"#]*)?(#[^"]*)?"')
    count = 0
    for page in sorted(SITE.rglob("*.html")):
        def replace(match):
            path = match[2]
            if path.startswith(("https://", "http://", "//")):
                return match[0]
            asset = (page.parent / path).resolve()
            if not asset.is_relative_to(SITE) or not asset.is_file():
                raise ValueError(f"Missing local asset in {page}: {path}")
            digest = hashlib.sha256(asset.read_bytes()).hexdigest()[:12]
            return f'{match[1]}{path}?v={digest}{match[3] or ""}"'

        text = page.read_text()
        updated = pattern.sub(replace, text)
        if updated != text:
            page.write_text(updated)
            count += 1
    print(f"Versioned asset URLs in {count} pages")


if __name__ == "__main__":
    site_mui.build()
    site_cui.build()
    version_assets()
