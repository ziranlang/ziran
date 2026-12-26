"""Recompute paired native process PSS from the individual process samples."""
from collections import Counter, defaultdict
import json
from pathlib import Path
from statistics import median
import sys

from overlap_review import stats


def verify(records):
    groups = defaultdict(dict)
    fingerprints = set()
    inodes = set()
    for record in records:
        fingerprints.add(record['sha256'])
        key = record['pair'], record['attempt']
        mode = record['mode']
        if mode not in ('copy', 'static') or mode in groups[key]:
            raise ValueError('invalid or repeated arm')
        groups[key][mode] = record
        if 'reject' in record:
            continue
        identities = []
        for size in (1, 2, 4):
            group = record['rows'][str(size)]
            current = [(r['pid'], r['start']) for r in group]
            if len(group) != size or len(set(current)) != size or current[:len(identities)] != identities:
                raise ValueError('inconsistent simultaneous processes')
            identities = current
            for row in group:
                inodes.add(row['inode'])
                if not 0 < row['dirty'] <= row['pss'] or row['frame_ms'] <= 0:
                    raise ValueError('invalid measurement')
                if size > 1 and row['image_shared'] <= 0:
                    raise ValueError('no shared read-only host pages')
    if len(fingerprints) != 1 or len(inodes) != 1:
        raise ValueError('host changed')
    accepted = {}
    first = Counter()
    for (index, attempt), arms in groups.items():
        if any('reject' in r for r in arms.values()):
            continue
        if len(arms) != 2 or index in accepted:
            raise ValueError('incomplete or duplicate pair')
        first[next(iter(arms))] += 1
        accepted[index] = [arms[m]['rows'] for m in ('copy', 'static')]
    if set(accepted) != set(range(12)) or first != {'copy': 6, 'static': 6}:
        raise ValueError('expected twelve balanced pairs')
    return list(accepted.values())


def summarize(pairs):
    for count in ('1', '2', '4'):
        for field in ('pss', 'dirty', 'anonymous', 'image_pss', 'ticks', 'frame_ms'):
            aggregate = median if field == 'frame_ms' else sum
            samples = [[aggregate(r[field] for r in arm[count]) for arm in pair] for pair in pairs]
            print(count, field, stats(samples))


if __name__ == '__main__':
    with Path(sys.argv[1]).open() as stream:
        summarize(verify(map(json.loads, stream)))
