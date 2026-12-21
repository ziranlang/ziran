"""Count saved profiles against the pinned corpus independently of adapter filters."""
from collections import Counter
from functools import lru_cache
import json
from pathlib import Path

COVERAGE = Path(__file__).resolve().parents[1] / 'tests/coverage'
CORPORA = {
    **dict.fromkeys(('test262', 'async', 'parse', 'throws'), ('javascript', 'test/')),
    **dict.fromkeys(('typescript', 'ts-corpus', 'diagnostics'), ('typescript', 'tests/cases/conformance/')),
    'handlers': ('html', 'handlers/'),
    'properties': ('css', 'properties/'),
}


@lru_cache(maxsize=None)
def identifiers(language, prefix):
    inventory = json.loads((COVERAGE / language / 'inventory.json').read_text())
    sources = json.loads((COVERAGE / 'conformance/sources.json').read_text())
    pin = sources.get({'javascript': 'test262', 'typescript': 'typescript'}.get(language))
    if pin and not any(source['sha256'] == pin['archive'] for source in inventory['sources']):
        raise ValueError(f'{language}: corpus pin does not match inventory')
    return {row['id'] for row in inventory['features'] if row['id'].startswith(prefix)}


def counts(suite):
    key = suite['name']
    results = suite['results']
    states = Counter(row['status'] for row in results)
    total = len(results)
    if key in CORPORA:
        ids = identifiers(*CORPORA[key])
        observed = {row['id'] if key != 'properties' else 'properties/' + row['id'].removeprefix('computed-')
                    for row in results}
        if len(observed) != len(results) or not observed <= ids:
            raise ValueError(f'{key}: observation outside pinned corpus')
        total = len(ids)
    elif key in ('html', 'css'):
        # Parser probes are observations, never evidence of executing a WPT file.
        wpt = json.loads((COVERAGE / 'conformance/wpt-files.json').read_text())
        pin = json.loads((COVERAGE / 'conformance/sources.json').read_text())['wpt']
        if wpt['revision'] != pin['revision']:
            raise ValueError('Refresh WPT file inventory')
        total += wpt['directories'][key]['files']
    return dict(total=total, passed=states['pass'], failing=states['fail'],
                untested=total - states['pass'] - states['fail'])
