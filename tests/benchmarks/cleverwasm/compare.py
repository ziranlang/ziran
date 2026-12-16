"""Compare the saved Linux run with the original ZX03 cohort, without rerunning it."""
import argparse
from collections import Counter
import json
import math
from pathlib import Path
import re
from statistics import geometric_mean, median
import subprocess

BASE = '09ebbe9a75a19d18b8a6eb901bd889a11ab7d06d'
ASSET = 'site/assets/cleverwasm-benchmarks-linux.json'
ROOT = Path(__file__).resolve().parents[3]


def medians(row, *, zx04=False):
    build = row['build']
    failed = 'error' in build
    if failed:
        if row['zx']:
            raise ValueError('Samples after failed validation: ' + row['id'])
    elif (type(build['compiled']) is not int or build['compiled'] <= 0
          or type(build['interpreted']) is not int or build['interpreted'] != 0):
        raise ValueError('Incomplete execution profile: ' + row['id'])
    elif zx04:
        for key in ['image_sha256', 'aot_sha256']:
            if not re.fullmatch(r'[0-9a-f]{64}', build.get(key, '')):
                raise ValueError('Missing artifact digest: ' + row['id'])
        if type(build.get('compiled_bodies')) is not int or build['compiled_bodies'] <= 0:
            raise ValueError('Missing guest body count: ' + row['id'])
    result = {}
    for side in (['clever'] if failed else ['zx', 'clever']):
        if len(row[side]) != 4:
            raise ValueError('Missing pairs: ' + row['id'])
        samples = []
        for batch in row[side]:
            if 'error' in batch:
                continue
            values = batch['ms']
            if len(values) != 5 or not all(type(v) in (int, float) and math.isfinite(v) and v > 0
                                           for v in values):
                raise ValueError('Invalid samples: ' + row['id'])
            samples.extend(values)
        if len(samples) == 20:
            result[side] = median(samples)
    return result if len(result) == 2 else None


def indexed(report):
    rows = {row['id']: row for row in report['workloads']}
    if len(rows) != 162 or len(report['workloads']) != 162:
        raise ValueError('Expected 162 distinct workloads')
    return rows


def score(rows):
    ratios = [v['zx'] / v['clever'] for v in rows.values() if v]
    return dict(matched=len(ratios), unpaired=len(rows) - len(ratios),
                zx_wins=sum(r < 1 for r in ratios), clever_wins=sum(r > 1 for r in ratios),
                zx_over_clever=geometric_mean(ratios) if ratios else None)


def compare(old, new):
    if new['ziran'].get('format') != 'ZX04':
        raise ValueError('Expected a verified ZX04 report')
    for key in ['pairs', 'samples', 'warmups', 'timeout', 'platform', 'cpu', 'affinity',
                'system', 'corpus', 'clever', 'host_sha256']:
        if new[key] != old[key]:
            raise ValueError('Changed experiment: ' + key)
    previous, current = indexed(old), indexed(new)
    if current.keys() != previous.keys():
        raise ValueError('Changed workload IDs')
    for name, row in previous.items():
        for key in ['sha256', 'args', 'expected', 'export']:
            if json.dumps(row[key]) != json.dumps(current[name][key]):
                raise ValueError(f'Changed {key}: {name}')
    before = {k: medians(v) for k, v in previous.items()}
    after = {k: medians(v, zx04=True) for k, v in current.items()}
    # Keep the original cohort fixed even if different workloads finished this time.
    fixed = {k: after[k] for k in before if before[k]}
    if len(fixed) != 60:
        raise ValueError('Expected the original 60 complete pairs')
    common = {k: v for k, v in fixed.items() if v}
    changes = {k: {side: v[side] / before[k][side] for side in v} for k, v in common.items()}
    reasons = Counter()
    for k, row in current.items():
        if not after[k]:
            errors = {f'{side}: {batch["error"]}' for side in ['zx', 'clever']
                      for batch in row[side] if 'error' in batch}
            if 'error' in row['build']:
                reason = row['build']['error']
                errors.add('zx: ' + ('Wrong result' if reason.startswith('Expected ') else reason))
            reasons.update(sorted(errors))
    return dict(baseline=BASE, original=score(before), total=score(after),
                lost=[k for k, v in fixed.items() if not v],
                gained=[k for k in after if after[k] and not before[k]],
                failures=dict(reasons), fixed_count=len(fixed),
                common_before=score({k: before[k] for k in common}), common_after=score(common),
                common_time_ratios={side: geometric_mean(v[side] for v in changes.values())
                                    for side in ['zx', 'clever']} if changes else {},
                current_over_original=changes)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('report', type=Path)
    args = parser.parse_args()
    baseline = subprocess.check_output(['git', 'show', f'{BASE}:{ASSET}'], cwd=ROOT)
    print(json.dumps(compare(json.loads(baseline), json.loads(args.report.read_text())), indent=2))
