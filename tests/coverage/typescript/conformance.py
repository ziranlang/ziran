"""Stream pinned, standalone TypeScript fixtures to the strict diagnostic runner."""
import json
from pathlib import Path
import re
import sys
import tarfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'conformance'))
from corpus import SOURCES, fetch


def standalone(name, source):
    # Both compilers always use the same strict ESNext profile. Upstream test
    # metadata about compiler options is a comment in this comparison. Virtual
    # projects and files that require a different source kind need other hosts.
    if not name.endswith('.ts') or name.endswith('.d.ts'):
        return False
    if re.search(r'^\s*//\s*@(filename|link|symlink)\s*:', source, re.I | re.M):
        return False
    if re.search(r'<reference\b|@ts-', source):
        return False
    # Ignore line comments only when no preceding quote, template or slash
    # could put // inside another token. Both checkers see the original text.
    body = re.sub(r"""^([^'"`/\r\n]*)//[^\r\n]*""", r'\1', source, flags=re.M)
    return not re.search(r'\b(?:import|require)\b|\bfrom\s*[\'\"]', body)


def profile():
    pin = SOURCES['typescript']
    url = f"https://codeload.github.com/{pin['repo']}/tar.gz/{pin['revision']}"
    cases = []
    excluded = 0
    with tarfile.open(fetch(url, pin['archive']), 'r|gz') as archive:
        for entry in archive:
            name = entry.name.partition('/')[2]
            if not entry.isfile() or not name.startswith('tests/cases/conformance/'):
                continue
            try:
                source = archive.extractfile(entry).read().decode('utf-8-sig')
            except UnicodeDecodeError:
                excluded += 1
                continue
            if standalone(name, source):
                cases.append({'id': name, 'source': source})
            else:
                excluded += 1
    return {'archive': pin['archive'], 'cases': cases, 'excluded': excluded}


if __name__ == '__main__':
    Path(sys.argv[1]).write_text(json.dumps(profile()))
