"""Map the app's compiled Android references onto the validated behavior inventory."""
import argparse
from collections import Counter, defaultdict
import json
from pathlib import Path
import sys

import linkage

sys.path.insert(0, str(linkage.HERE.parents[3] / 'website/scripts'))
import site_android


def intersect(app, report):
    pin = report['pin']
    sdk = app['platforms'][pin['platform']]
    if sdk['sha256'] != pin['sha256']:
        raise ValueError('linkage and behavior use different SDKs')
    reference = app['platforms']['android-36']['candidates']
    indexed = {r['id']: r for r in report['results']}
    callers = defaultdict(set)
    unresolved = {}
    for ref, users in app['references'].items():
        if not ref.startswith('android/'):
            continue
        targets = sdk['candidates'][ref]
        if len(targets) != 1 or targets != reference[ref] or targets[0] not in indexed:
            unresolved[ref] = {'compile': reference[ref], 'coverage': targets}
            continue
        callers[targets[0]].update(users)
    if not callers and not unresolved:
        raise ValueError('no Android member references')
    counts = Counter()
    packages = defaultdict(Counter)
    results = []
    for key, users in sorted(callers.items()):
        row = indexed[key]
        status = row['status']
        counts[status] += 1
        packages[key.partition('#')[0].rsplit('/', 1)[0]][status] += 1
        results.append(dict(id=key, status=status, kind=row['kind'], users=sorted(users)))
    return dict(classes_sha256=app['classes_sha256'], sdk_sha256=pin['sha256'],
                capture_sha256=report['measurement']['capture_sha256'], counts=dict(counts),
                packages=dict(packages), unresolved=unresolved, results=results)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('classes', type=Path)
    parser.add_argument('--report', type=Path, default=site_android.REPORT)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    site_android.REPORT = args.report
    result = intersect(linkage.inventory(args.classes), site_android.read_report())
    args.output.write_text(json.dumps(result, sort_keys=True, indent=2) + '\n')
    print('Distinct Android declarations:', result['counts'], 'unresolved references:', len(result['unresolved']))
