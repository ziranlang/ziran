"""Index every case eligible for the shared strict SameValue Test262 adapter."""

import argparse
import json
from pathlib import Path
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent / 'conformance'))
from corpus import SOURCES, sample


def inventory(profile):
    pin = SOURCES['test262']
    url = f"https://github.com/{pin['repo']}/blob/{pin['revision']}/"
    return {
        '$schema': '../inventory.schema.json',
        'suite': 'javascript',
        'sources': [{
            'name': 'Test262 strict SameValue profile (test files, not language features)',
            'version': pin['revision'],
            'url': f"https://codeload.github.com/{pin['repo']}/tar.gz/{pin['revision']}",
            'definitions': url + 'test/',
            'sha256': pin['archive'],
            'license': 'BSD-3-Clause',
        }],
        'features': [{
            'id': item['id'],
            'category': '/'.join(item['id'].split('/')[1:3]),
            'name': item['id'].removeprefix('test/'),
            'url': url + item['id'],
        } for item in sorted(profile['cases'], key=lambda item: item['id'])],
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
    parser.add_argument('--seed', type=int, default=262)
    parser.add_argument('--limit', type=int, default=256)
    args = parser.parse_args()
    if args.limit < 1 or not 0 <= args.seed <= 0xffffffff:
        parser.error('Use a positive limit and an unsigned 32-bit seed')
    harness = {}
    profile = sample('test262', args.seed, args.limit if args.sample else None, harness)
    if len(harness) != 2:
        raise ValueError('Missing Test262 harness')
    if args.sample:
        if args.sample.resolve().is_relative_to(HERE.parents[2]):
            parser.error('Write sampled source outside the checkout')
        args.sample.write_text(json.dumps({**profile, 'harness': harness}))
    else:
        (HERE / 'inventory.json').write_text(json.dumps(inventory(profile), indent=2) + '\n')
        print(f"Indexed {profile['eligible']} eligible Test262 files; {sum(profile['excluded'].values())} excluded")
