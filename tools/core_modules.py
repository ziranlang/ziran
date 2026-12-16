"""Inspect the SDK module graph and catch copies of shared C functions."""
from collections import defaultdict
from graphlib import CycleError, TopologicalSorter
from hashlib import sha256
import json
from pathlib import Path
import re

from packages.cohort import cohort_modules

ROOT = Path(__file__).resolve().parents[1]
CORE = ('bytes', 'color', 'crypto', 'csv', 'math', 'statistics', 'text', 'time', 'zip')
# The archive service uses the file provider. Everything reachable from a
# core package must remain in this closed set, including future dependencies.
FOUNDATIONS = {*CORE, 'files', 'host'}
IMPORT = re.compile(r'''(?:#\s*include\s*|\b(?:zxv?_import|zxv?_load|require)\s*\(\s*|\b(?:from|import)\s*)["'<]([^"'>\n]+)["'>]''')
TOKEN = re.compile(r'''//[^\n]*|/\*.*?\*/|"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*'|\w+|[^\s]''', re.S)


def bodies(source):
    """Hash complete C bodies, ignoring comments, spacing and the function name."""
    depth = 0
    start = None
    tokens = [m[0] for m in TOKEN.finditer(source) if not m[0].startswith(('//', '/*'))]
    for i, token in enumerate(tokens):
        if token == '{':
            if depth == 0 and i and tokens[i - 1] == ')':
                start = i
            depth += 1
        elif token == '}':
            depth -= 1
            if depth == 0 and start is not None:
                if i - start >= 80:
                    j = start - 1
                    bracket = 1
                    while j > 0 and bracket:
                        j -= 1
                        bracket += (tokens[j] == ')') - (tokens[j] == '(')
                    yield sha256(' '.join(tokens[start:i+1]).encode()).digest(), tokens[j-1]
                start = None


def sources(folder):
    for path in folder.rglob('*'):
        if path.suffix not in ('.c', '.h', '.ts', '.tsx', '.js', '.lua'):
            continue
        if set(path.relative_to(folder).parts) & {'.git', 'vendor', 'upstream', 'build', 'node_modules', 'examples', 'test', 'tests', 'benchmarks'}:
            continue
        if not path.name.endswith('.d.ts'):
            yield path


def inspect():
    rows, missing = cohort_modules()
    if missing:
        raise ValueError(f'Missing module checkouts: {missing}')
    packages = {package: slug for slug, _, package in rows}
    graph = {}
    for slug, _, _ in rows:
        folder = ROOT / 'modules' / slug
        manifest = json.loads((folder / 'zx-package.json').read_text())
        graph[slug] = {packages[name] for name in manifest.get('dependencies', {})}
    copies = defaultdict(list)
    for slug in graph:
        for path in sources(ROOT / 'modules' / slug):
            source = path.read_text()
            for ref in IMPORT.findall(source):
                if ref.startswith('.'):
                    target = (path.parent / ref).resolve()
                    if not target.is_relative_to(ROOT / 'modules'):
                        continue
                    dep = target.relative_to(ROOT / 'modules').parts[0]
                else:
                    dep = packages.get('/'.join(ref.split('/')[:2]))
                if dep and dep != slug and dep in graph:
                    graph[slug].add(dep)
            if path.suffix in ('.c', '.h'):
                for fingerprint, function in bodies(source):
                    copies[fingerprint].append((slug, f'{path.relative_to(ROOT)}:{function}'))
    validate(graph, copies)
    return {name: {'consumers': sorted(k for k in graph if name in graph[k]),
                   'requires': sorted(graph[name])} for name in CORE}


def validate(graph, copies):
    errors = []
    for group in copies.values():
        owners = {slug for slug, _ in group}
        if owners.intersection(CORE) and len(owners) > 1:
            errors.append('Repeated core function: ' + ', '.join(name for _, name in group))
    try:
        tuple(TopologicalSorter(graph).static_order())
    except CycleError as error:
        errors.append('Dependency cycle: ' + ' → '.join(error.args[1]))
    for name in sorted(FOUNDATIONS):
        for dep in sorted(graph[name] - FOUNDATIONS):
            errors.append(f'Forbidden dependency: {name} → {dep}')
    if errors:
        raise ValueError('\n'.join(errors))


if __name__ == '__main__':
    for name, row in inspect().items():
        print(name, '←', ', '.join(row['consumers']))
