"""Read pinned upstream data without unpacking source trees or executing setup scripts."""

import ast
from collections import Counter
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tarfile
import tempfile

HERE = Path(__file__).resolve().parent
CACHE = Path(os.getenv('XDG_CACHE_HOME', Path.home() / '.cache')) / 'ziran/conformance'
SOURCES = json.loads((HERE / 'sources.json').read_text())


def fetch(url, digest):
    CACHE.mkdir(parents=True, exist_ok=True)
    target = CACHE / digest
    with tempfile.TemporaryDirectory(dir=CACHE) as temp:
        path = target if target.exists() else Path(temp) / 'download'
        if path != target:
            subprocess.run(['curl', '-fsSL', '--retry', '2', '--max-time', '300',
                            '-o', path, url], check=True)
        with path.open('rb') as stream:
            actual = hashlib.file_digest(stream, 'sha256').hexdigest()
        if digest != actual:
            raise ValueError(f'Invalid SHA-256 for {url} in {path}')
        if path != target:
            path.replace(target)
    return target


def javascript(name, source):
    if not name.startswith(('test/built-ins/', 'test/language/')) or name.endswith('_FIXTURE.js'):
        return 'Other directories and fixtures'
    metadata = re.search(r'/\*---(.*?)---\*/', source, re.S)
    if not metadata or re.search(r'^(?:flags|includes|negative):', metadata[1], re.M):
        return 'Special harness, flags, negative or missing metadata'
    body = source[metadata.end():]
    if not re.search(r'\bassert\.sameValue\s*\(', body) or re.search(
            r'\bassert\b(?!\.sameValue\s*\()|\$[A-Za-z]|\b(?:this|arguments|eval|Test262Error|globalThis)\b', body):
        return 'Outside the strict SameValue adapter'
    return None


def typescript(name, source):
    directives = set(re.findall(r'^\s*//\s*@(\w+)\s*:', source.lower(), re.M))
    if name.endswith('.d.ts') or directives - {'strict', 'target'}:
        return 'Declarations or extra compiler directives'
    if re.search(r'\b(?:import|require)\b|\bfrom\s*[\'\"]|<reference\b|@ts-', source):
        return 'External dependencies or comment directives'
    return None


def sample(key, seed, limit, harness, *, files=None):
    spec = SOURCES[key]
    url = f"https://codeload.github.com/{spec['repo']}/tar.gz/{spec['revision']}"
    filtered = Counter()
    eligible = []
    js = key == 'test262'
    with tarfile.open(fetch(url, spec['archive']), 'r|gz') as archive:
        for entry in archive:
            name = entry.name.partition('/')[2]
            if not entry.isfile():
                continue
            if js and name in ('harness/sta.js', 'harness/assert.js'):
                harness[name] = archive.extractfile(entry).read().decode()
                continue
            if not js and name.startswith('tests/cases/conformance/') and not name.endswith('.ts'):
                filtered['Other conformance files'] += 1
                continue
            if not (name.startswith('test/' if js else 'tests/cases/conformance/')
                    and name.endswith('.js' if js else '.ts')):
                continue
            if files is not None:
                files.append(name)
            if entry.size > 16384:
                filtered['Larger than 16 KiB'] += 1
                continue
            try:
                source = archive.extractfile(entry).read().decode('utf-8-sig')
            except UnicodeDecodeError:
                filtered['Other encoding'] += 1
                continue
            reason = (javascript if js else typescript)(name, source)
            if reason:
                filtered[reason] += 1
            else:
                eligible.append({'id': name, 'source': source})
    if not eligible:
        raise ValueError(f'Empty {key} profile')
    eligible.sort(key=lambda item: hashlib.sha256(f"{seed}:{item['id']}".encode()).digest())
    return dict(excluded=filtered, eligible=len(eligible), cases=eligible[:limit])


def wpt():
    spec = SOURCES['wpt']
    root = f"https://raw.githubusercontent.com/{spec['repo']}/{spec['revision']}/"
    html, css = [], []
    for name, digest in spec['files'].items():
        text = fetch(root + name, digest).read_text()
        if name.endswith('-data.js'):
            data = ast.literal_eval(text.split('=', 1)[1].strip().removesuffix(';'))
            for entity, value in data.items():
                characters = ''.join(map(chr, value['codepoints']))
                if characters.encode('utf-16-le') != value['characters'].encode('utf-16-le', 'surrogatepass'):
                    raise ValueError(entity)
                html.append(dict(id=entity, expected=characters))
        elif name.startswith('css/'):
            before, rows = text.split('tests = [')
            rows, after = rows.split('];', 1)
            valid = 'color-valid-' in name
            if ('test_invalid_value(' in after) == valid:
                raise ValueError(name)
            for number, line in enumerate(rows.splitlines(), before.count('\n') + 1):
                row = line.split('//', 1)[0].strip().removesuffix(',')
                if row:
                    values = json.loads(row)
                    css.append(dict(id=f'{name}#L{number}', value=values[0], valid=valid,
                                    expected=values[1] if valid else None))
        elif 'dummy.innerHTML = entity' not in text or 'dummy.textContent' not in text:
            raise ValueError(name)
    if not html or not css:
        raise ValueError('Empty WPT profile')
    return dict(html=html, css=css)


if __name__ == '__main__':
    output, seed, limit = sys.argv[1:]
    data = wpt()
    data['harness'] = {}
    for key in ('test262', 'typescript'):
        data[key] = sample(key, seed, int(limit) or None, data['harness'])
    if len(data['harness']) != 2:
        raise ValueError('Missing Test262 harness')
    Path(output).write_text(json.dumps(data))
