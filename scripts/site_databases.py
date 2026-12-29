"""Publish database behavior and upstream API inventories without merging scores."""
from hashlib import sha256
from importlib.util import module_from_spec, spec_from_file_location
import json
from pathlib import Path

import site_assembly
import site_evidence

ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / 'tests/coverage/databases'

spec = spec_from_file_location('database_inventory', DATA / 'inventory.py')
inventory = module_from_spec(spec)
spec.loader.exec_module(inventory)
TAGS = {'sqlite': 'SQLite 3.50.4', **{key: row[1] for key, row in inventory.SOURCES.items()}}


def sqlite():
    suite = json.loads((DATA / 'sqlite/results.json').read_bytes())
    if suite['reference'] != TAGS['sqlite'] or not suite['inputs']:
        raise ValueError('Missing SQLite measurement inputs or unexpected reference')
    for path, digest in suite['inputs'].items():
        source = (ROOT / path).resolve()
        if not source.is_relative_to(ROOT) or not source.is_file() or sha256(source.read_bytes()).hexdigest() != digest:
            site_evidence.changed('tests/coverage/databases/sqlite/results.json', f'Rerun SQLite coverage after changes to {path}')
    return suite


def client_suite(key, row, client, url):
    names = {name for name, _ in row['functions']}
    if client['sha256'] != row['sha256'] or names != client['functions'].keys():
        raise ValueError(f'Stale client evidence for {key}')
    header = client['header']
    diagnostic = client['diagnostic']
    if diagnostic and diagnostic != f'client.c:1: cannot find included file {header}':
        raise ValueError(f'Unexpected header failure for {key}')
    features, results = [], []
    for name, group in row['functions']:
        case = client['functions'][name]
        status, reason = case['status'], case['reason']
        if (status != ('fail' if reason else 'pass') or
                bool(diagnostic) != (reason == 'missing-header')):
            raise ValueError(f'Inconsistent build result for {name}')
        case_id = 'zx-' + name
        features.append(dict(id=name, name=name + '()', url=url, category=group, cases=[case_id], status=status))
        detail = diagnostic or reason or f'Built a ZX image referencing &{name} with <{header}>.'
        results.append(dict(id=case_id, status=status, detail=detail))
    return dict(features=features, results=results, utc=client['utc'], source_sha256=row['sha256'])


def refresh(site, catalog):
    data = json.loads((DATA / 'inventory.json').read_bytes())
    clients = json.loads((DATA / 'client.json').read_bytes())
    if data.keys() != inventory.SOURCES.keys() or clients.keys() != data.keys():
        raise ValueError('Database inventory mismatch')
    suite = sqlite()
    site_assembly.report(site, catalog, 'sqlite', suite, 'Databases', 'SQLite', 'Linux ZX adapter and SQL', suite['url'],
        'Each row measures a Ziran database method, the C statement provider, a SQL statement or expression, a named function, a pragma or a selected virtual table. '
        'Overloads share a row. An unavailable optional extension can fail a query. Results apply to this Linux build.',
        'python3 tests/coverage/databases/sqlite/run.py\npython3 -B scripts/site_databases.py')
    for key, (title, release, path, digest) in inventory.SOURCES.items():
        row = data[key]
        if row['sha256'] != digest:
            raise ValueError(f'Unexpected source for {key}')
        owner, repo, rest = path.split('/', 2)
        url = f'https://github.com/{owner}/{repo}/blob/{rest}'
        if key == 'sqlite-c':
            url = 'https://sqlite.org/c3ref/funclist.html'
        client = clients[key]
        suite = client_suite(key, row, client, url)
        note = (f'This report checks whether a ZX application can include <{client["header"]}> and link each '
                f'function from {release}. It does not execute calls or verify their signatures.')
        if client['diagnostic']:
            note += (f' The SDK could not find <{client["header"]}>. All {len(row["functions"])} entries fail '
                     'this shared prerequisite. Individual symbols remain untested.')
        site_assembly.report(site, catalog, key, suite, 'Databases', title, 'C API build checks', url, note,
            'python3 tests/coverage/databases/inventory.py\npython3 tests/coverage/databases/client.py\n'
            'python3 -B scripts/site_databases.py')


if __name__ == '__main__':
    import site_coverage as site
    cards = site.saved_cards()
    refresh(site, cards)
    site.format_catalog(cards, list(TAGS))
