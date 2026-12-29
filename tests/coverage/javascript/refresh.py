"""Index all Test262 files and shared ESNext and DOM declarations."""

import argparse
import json
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / 'conformance'))
from corpus import SOURCES
from profile262 import sample


def inventory(profile, files):
    declarations = json.loads((HERE.parent / 'typescript/inventory.json').read_text())
    eligible = {item['id']: item for item in profile['cases']}
    if len(set(files)) != len(eligible) + sum(profile['excluded'].values()):
        raise ValueError('Test262 inventory does not partition the archive')
    pin = SOURCES['test262']
    url = f"https://github.com/{pin['repo']}/blob/{pin['revision']}/"
    return {
        '$schema': '../inventory.schema.json',
        'suite': 'javascript',
        'sources': [{
            'name': 'Test262 JavaScript files',
            'version': pin['revision'],
            'url': f"https://codeload.github.com/{pin['repo']}/tar.gz/{pin['revision']}",
            'definitions': url + 'test/',
            'sha256': pin['archive'],
            'license': 'BSD-3-Clause',
        }, declarations['sources'][0], declarations['sources'][2]],
        'features': [{
            'id': name,
            'category': ('Outside adapter' if name not in eligible else 'Syntax errors'
                         if 'parse' in eligible[name] else 'Module resolution errors'
                         if 'resolution' in eligible[name] else '/'.join(name.split('/')[1:3])),
            'name': name.removeprefix('test/'),
            'url': url + name,
        } for name in sorted(files)] + [row for row in declarations['features']
                                        if row['id'].startswith('library/')],
        'excluded': [{
            'id': f'excluded-{i}',
            'category': 'Adapter exclusions',
            'name': f'{count:,} Test262 files',
            'url': url + 'test/',
            'reason': reason,
            'count': count,
        } for i, (reason, count) in enumerate(sorted(profile['excluded'].items()))],
    }


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--sample', type=Path)
    parser.add_argument('--only', action='store_true', help='Read exact sample IDs as JSON on stdin')
    parser.add_argument('--seed', type=int, default=262)
    parser.add_argument('--limit', type=int, default=256)
    args = parser.parse_args()
    if args.limit < 1 or not 0 <= args.seed <= 0xffffffff:
        parser.error('Use a positive limit and an unsigned 32-bit seed')
    if args.only and not args.sample:
        parser.error('--only requires --sample')
    only = set(json.load(sys.stdin)) if args.only else None
    profile, files = sample(args.seed, args.limit if args.sample else None, only)
    if args.sample:
        if args.sample.resolve().is_relative_to(HERE.parents[2]):
            parser.error('Write sampled source outside the checkout')
        args.sample.write_text(json.dumps(profile))
    else:
        (HERE / 'inventory.json').write_text(json.dumps(inventory(profile, files), indent=2) + '\n')
        print(f"Indexed {profile['eligible']} eligible Test262 files; {sum(profile['excluded'].values())} excluded")
