"""Check measure-edits.py and measure-cold.py --direct results against speed goals.

Run with EDITS COLD --cold-baseline BEFORE to verify all targets.
Both cold files come from measure-cold.py --direct. Use EDITS alone for a partial
report, which always exits nonzero. Exit 1 means missed or missing targets,
2 means incompatible or malformed evidence. The profiled run is never timed.
"""
import argparse
import json
import math
from pathlib import Path
import re
from statistics import median


BASELINE = Path(__file__).with_name('edit-baseline.json')


def require(condition, message):
    if not condition:
        raise ValueError(message)


def digest(value):
    require(isinstance(value, str) and re.fullmatch('[0-9a-f]{64}', value), 'invalid SHA-256')
    return value


def timing(rows, key):
    values = [row[key] for row in rows]
    require(len(values) >= 7, f'{key} needs at least seven samples')
    require(all(type(x) in (int, float) and math.isfinite(x) and x > 0 for x in values),
            f'invalid {key} sample')
    return median(values)


def verify(edits, cold, baseline, before=None):
    binary = digest(edits['compiler_sha256'])
    require(digest(edits['react_sha256']) == digest(baseline['react_sha256']),
            'React source differs from edit baseline')
    metrics = {}
    for name in ('small-c', 'react'):
        rows = edits['cases'][name]
        hashes = [digest(row['sha256']) for row in rows]
        require(hashes == [digest(row['sha256']) for row in baseline['cases'][name]],
                f'{name} images or edit sequence differ from baseline')
        require(len(rows) >= 8 and hashes[-1] == hashes[0] and
                len(set(hashes[:-1])) == len(rows) - 1, f'{name} missing edits or revert')
        require(rows[0]['edit_ms'] is None, f'{name} setup counted as an edit')
        fresh = timing(rows, 'fresh_ms')
        if name == 'small-c':
            metrics['small-c fresh'] = fresh, 5
        metrics[name + ' edit'] = timing(rows[1:], 'edit_ms'), 1
        metrics[name + ' unchanged'] = timing(rows, 'unchanged_ms'), 1
    if cold is None:
        return metrics
    require(before is not None, 'provide --cold-baseline for image and source comparison')
    require(cold['direct'] is True and before['direct'] is True, 'use measure-cold.py --direct')
    require(binary == digest(cold['compiler_sha256']), 'compiler changed between reports')
    for name, limit in [('react', 15), ('material-gallery', 20)]:
        keys = [path for path in cold['cases'] if path.endswith(f'/examples/{name}/main.tsx')]
        require(len(keys) == 1, f'expected one cold {name} entry')
        path = keys[0]
        source = digest(cold['inputs'][path])
        require(source == digest(before['inputs'][path]), f'{name} cold source changed')
        rows = cold['cases'][path]
        require(len(rows) >= 8 and all('profile' not in row for row in rows[:-1]) and
                rows[-1]['profile']['incomplete'] is False, f'{name} invalid profile sequence')
        images = {digest(row['sha256']) for row in rows}
        require(len(images) == 1, f'{name} inconsistent cold images')
        require(images == {digest(row['sha256']) for row in before['cases'][path]},
                f'{name} cold images differ from baseline')
        if name == 'react':
            require(source == edits['react_sha256'] and edits['cases'][name][0]['sha256'] in images,
                    'React cold and overlay inputs or images differ')
        metrics[name + ' fresh'] = timing(rows[:-1], 'ms'), limit
    return metrics


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('edits', type=Path)
    parser.add_argument('cold', nargs='?', type=Path)
    parser.add_argument('--baseline', type=Path, default=BASELINE)
    parser.add_argument('--cold-baseline', type=Path)
    args = parser.parse_args()
    try:
        metrics = verify(json.loads(args.edits.read_text()),
                         json.loads(args.cold.read_text()) if args.cold else None,
                         json.loads(args.baseline.read_text()),
                         json.loads(args.cold_baseline.read_text()) if args.cold_baseline else None)
    except (KeyError, ValueError, TypeError, OSError, OverflowError) as exc:
        parser.error(f'invalid benchmark evidence: {exc}')
    for name, (value, limit) in metrics.items():
        print('PASS' if value < limit else 'MISS', name, f'{value:.6f} ms (goal < {limit} ms)')
    if args.cold is None:
        print('INCOMPLETE missing React and Material Gallery cold report')
    return int(args.cold is None or any(value >= limit for value, limit in metrics.values()))


if __name__ == '__main__':
    raise SystemExit(main())
