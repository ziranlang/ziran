"""Publish database behavior and upstream API inventories without merging scores."""
from hashlib import sha256
import json
from pathlib import Path

import site_assembly
import site_evidence

ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / 'tests/coverage/databases'
from importlib.util import module_from_spec, spec_from_file_location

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


def refresh(site, catalog):
    data = json.loads((DATA / 'inventory.json').read_bytes())
    if data.keys() != inventory.SOURCES.keys():
        raise ValueError('Database inventory mismatch')
    suite = sqlite()
    site_assembly.report(site, catalog, 'sqlite', suite, 'Databases', 'SQLite', 'Linux ZX adapter and SQL', suite['url'],
        'Each row measures a Ziran database method, a SQL statement or expression, a named function, a pragma or a selected virtual table. '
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
        features = [dict(id=name, name=name + '()', url=url, category=group, cases=[], status='untested')
                    for name, group in row['functions']]
        suite = dict(features=features, results=[], utc=row['utc'], source_sha256=digest)
        site_assembly.report(site, catalog, key, suite, 'Databases', title, 'C API functions', url,
            f'This inventory counts distinct function names in the {release} release. No Ziran compatibility tests for these C calls have been recorded. '
            'SQL queries through a database adapter do not establish C API compatibility.',
            'python3 tests/coverage/databases/inventory.py\npython3 -B scripts/site_databases.py')


if __name__ == '__main__':
    import site_coverage as site
    cards = site.saved_cards()
    refresh(site, cards)
    site.format_catalog(cards, list(TAGS))
