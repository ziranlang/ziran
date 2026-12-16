"""Render the primary navigation for hand-written and generated site pages."""

from pathlib import Path
import re
from string import Template


HEADER = Template(Path(__file__).with_name('header.html').read_text().strip())


def site_header(path):
    """Use the top-level section for nested guides, reports and UI examples."""
    route = path.strip('/').split('/')
    base = '../' * (len(route) - 1)
    section = 'ui' if route[0] in ('mui', 'cui') else route[0] or 'index'
    if section == 'core':
        section = 'modules'
    current = f'<a href="{base}{section}.html"'
    return HEADER.substitute(base=base).replace(current, current + ' aria-current="page"')


def sync_header(text, path):
    """Refresh a page's navigation while preserving formatter-only changes."""
    match = re.search(r'<header class="site-header">.*?</header>', text, re.S)
    if not match:
        return text

    def normalized(markup):
        return re.sub(r">\s+<", "><", " ".join(markup.split())).replace(" >", ">")

    header = site_header(path)
    if normalized(match[0]) == normalized(header):
        return text
    return text[:match.start()] + header + text[match.end():]
