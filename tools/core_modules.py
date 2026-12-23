"""Inspect the SDK module graph and catch copies of shared C functions."""
from collections import Counter, defaultdict
from graphlib import CycleError, TopologicalSorter
from hashlib import sha256
from io import BytesIO
import json
import os
from pathlib import Path
import re
import subprocess

from packages.cohort import cohort_modules

ROOT = Path(__file__).resolve().parents[1]


def unique_keys(pairs):
    result = dict(pairs)
    if len(result) != len(pairs):
        raise ValueError('Duplicate key in modules/catalog.json')
    return result


CATALOG = json.loads((ROOT / 'modules/catalog.json').read_text(), object_pairs_hook=unique_keys)
CORE = CATALOG['core']
FOUNDATIONS = set(CORE) | set(CATALOG['service'])
LANGUAGES = {'c99': 'C99', 'ts': 'TypeScript', 'js': 'JavaScript', 'lua': 'Lua',
             'python': 'Python', 'java': 'Java'}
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


def source_files(paths):
    for path in paths:
        if path.suffix not in ('.c', '.h', '.ts', '.tsx', '.js', '.lua'):
            continue
        if set(path.parts) & {'.git', 'vendor', 'upstream', 'build', 'node_modules', 'examples', 'test', 'tests', 'benchmarks'}:
            continue
        if not path.name.endswith(('.d.ts', '.test.ts')):
            yield path


def sources(folder, revision=None):
    git = ['git', '-C', folder, '--git-dir=.git', '--work-tree=.']
    checkout = (folder / '.git').exists()
    if not checkout:
        # Unpacked source distributions have no index. Inside an SDK checkout,
        # a missing module must not silently resolve to the parent repository.
        if (revision is not None or not (folder / 'zx-package.json').is_file()
                or any((parent / '.git').exists() for parent in folder.resolve().parents)):
            raise ValueError(f'Missing module checkout: {folder}')
    if revision is None:
        if checkout:
            files = subprocess.check_output([*git, 'ls-files', '-z', '--cached', '--others',
                                             '--exclude-standard', '--deduplicate'])
            paths = (Path(os.fsdecode(name)) for name in files.split(b'\0') if name)
        else:
            paths = (p.relative_to(folder) for p in folder.rglob('*'))
        for path in source_files(paths):
            # The index still lists tracked files deleted in the working tree.
            source = folder / path
            if source.is_file():
                yield source, source.read_text()
        return
    # Site generation reads the selected SDK revision without changing a module checkout.
    files = subprocess.check_output([*git, 'ls-tree', '-r', '--name-only', revision], text=True)
    paths = list(source_files(map(Path, files.splitlines())))
    requests = ''.join(f'{revision}:{path}\n' for path in paths).encode()
    objects = BytesIO(subprocess.check_output([*git, 'cat-file', '--batch'], input=requests))
    for path in paths:
        _, kind, size = objects.readline().split()
        if kind != b'blob':
            raise ValueError(f'Expected source file: {folder / path}')
        yield folder / path, objects.read(int(size)).decode()
        objects.read(1)


def library_examples(manifests, *, core_only=False):
    """Join both existing example inventories by manifest entry, retaining import aliases."""
    entries = {(manifest['name'], key): f"{slug}/{entry['source']}"
               for slug, manifest in manifests.items() for key, entry in manifest['entries'].items()
               if entry['kind'] == 'library' and (not core_only or slug in CORE)}
    seen = set()
    examples = defaultdict(list)
    for suite in ('module-libraries', 'python-libs'):
        folder = ROOT / 'examples' / suite
        sources = defaultdict(dict)
        inventory = json.loads((folder / 'inventory.json').read_text())
        if core_only:
            inventory = [e for e in inventory if e['source'].split('/')[0] in CORE]
        names = {e['module'] for e in inventory}
        for row in json.loads((folder / 'verification.json').read_text())['modules']:
            if core_only and row['module'] not in names:
                continue
            name, lang = row['module'], row['language']
            source = ROOT / row['source']
            if (lang in sources[name] or not source.is_file()
                    or source.suffix != {'python': '.py', 'c99': '.c'}.get(lang, '.' + lang)
                    or not source.resolve().is_relative_to(folder / 'entries')):
                raise ValueError(f'Invalid or duplicate {suite} example: {name} ({lang})')
            sources[name][lang] = row['source']
        for entry in inventory:
            key = entry['package'], entry['entry']
            name = entry['module']
            if entries.get(key) != entry['source']:
                raise ValueError(f'Stale {suite} inventory: {name} ({key})')
            paths = sources.pop(name, {})
            if entry.get('example') is False and not paths:
                # The inventory names the test that covers a module without an example.
                if 'tested by' not in entry.get('unexercised', '').lower():
                    raise ValueError(f'Name the test that covers {name} without an example')
                seen.add(key)
                continue
            if paths.keys() != LANGUAGES.keys():
                raise ValueError(f'Check the frontend examples for {name}: {paths.keys() ^ LANGUAGES.keys()}')
            slug = entry['source'].split('/')[0]
            examples[slug].append((name, paths))
            seen.add(key)
        if sources:
            raise ValueError(f'Unregistered examples in {suite}: {sorted(sources)}')
    if entries.keys() - seen:
        raise ValueError(f'Add six-language examples for {sorted(entries.keys() - seen)}')
    return examples


def catalog(pins=None):
    """Every pinned SDK package has one role, including packages without benchmarks."""
    if CATALOG.keys() != {'core', 'service', 'compatibility', 'component'}:
        raise ValueError('Check the four package roles in modules/catalog.json')
    counts = Counter(name for group in CATALOG.values() for name in group)
    rows, missing = cohort_modules()
    if missing:
        raise ValueError(f'Missing module checkouts: {missing}')
    expected = {slug for slug, _, _ in rows}
    if counts != Counter(expected):
        raise ValueError(f'Check modules/catalog.json: missing {sorted(expected - counts.keys())}, '
                         f'unknown or repeated {sorted((counts - Counter(expected)).keys())}')
    for slug, filename in CORE.items():
        folder = ROOT / 'modules' / slug
        source = folder / filename
        if (source.suffix not in ('.c', '.h') or not source.is_file()
                or not source.resolve().is_relative_to(folder)):
            raise ValueError(f'Provide a C99 source or header for {slug}: {filename}')
    if pins is not None:
        return {slug: json.loads(subprocess.check_output([
            'git', '-C', ROOT / 'modules' / slug, 'show', f'{pins[slug]}:zx-package.json']))
                for slug in sorted(expected)}
    return {slug: json.loads((ROOT / 'modules' / slug / 'zx-package.json').read_text())
            for slug in sorted(expected)}


def inspect(manifests=None, *, pins=None):
    if manifests is None:
        manifests = catalog()
    packages = {manifest['name']: slug for slug, manifest in manifests.items()}
    graph = {slug: {packages[name] for name in manifest.get('dependencies', {})}
             for slug, manifest in manifests.items()}
    copies = defaultdict(list)
    for slug in graph:
        revision = pins[slug] if pins is not None else None
        for path, source in sources(ROOT / 'modules' / slug, revision):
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
    manifests = catalog()
    examples = library_examples(manifests)
    print(f'{len(manifests)} packages, {sum(map(len, examples.values()))} six-language examples')
    for name, row in inspect(manifests).items():
        print(name, '←', ', '.join(row['consumers']))
