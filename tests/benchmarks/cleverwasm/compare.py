"""Compare saved Linux measurements with the original ZX03 or ZX04 cohort."""
import argparse
from collections import Counter
from datetime import datetime
import hashlib
import json
import math
from pathlib import Path
import re
from statistics import geometric_mean, median
import subprocess

BASE = '09ebbe9a75a19d18b8a6eb901bd889a11ab7d06d'
ASSET = 'site/assets/cleverwasm-benchmarks-linux.json'
ROOT = Path(__file__).resolve().parents[3]
ZX04 = ROOT / 'plans/zx04/suites/cleverwasm.json'


def duration(value):
    return type(value) in (int, float) and math.isfinite(value) and value > 0


def medians(row, *, zx04=False, phases=False):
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
    if phases and not failed:
        stages = build.get('phases_ms')
        if (not isinstance(stages, dict) or set(stages) != {'translate', 'compile', 'package'}
                or not all(map(duration, stages.values()))):
            raise ValueError('Invalid build phases: ' + row['id'])
    result = {}
    for side in (['clever'] if failed else ['zx', 'clever']):
        if len(row[side]) != 4:
            raise ValueError('Missing pairs: ' + row['id'])
        samples = []
        for batch in row[side]:
            if 'error' in batch:
                continue
            values = batch['ms']
            if len(values) != 5 or not all(map(duration, values)):
                raise ValueError('Invalid samples: ' + row['id'])
            if phases:
                warmup = batch.get('warmup_ms')
                elapsed = batch.get('process_ms')
                if (not isinstance(warmup, list) or len(warmup) != 3 or not all(map(duration, warmup))
                        or not duration(elapsed) or elapsed < sum(values) + sum(warmup)):
                    raise ValueError('Invalid process timing: ' + row['id'])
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


def recheck(row, previous, captured, measured, phases):
    # No samples from the original report may fill a missing attempt.
    name = row['id']
    original = previous['build']
    if 'unavailable' in row:
        status = 'unknown' if original.get('interrupted') else 'not_remeasured'
        if ('error' not in original or row['unavailable'] != status
                or row['previous_error'] != original['error'] or 'measured' in row
                or row['zx'] != [] or row['clever'] != [] or row['build'] != {}):
            raise ValueError('Invalid unmeasured workload: ' + name)
        return None
    if original.get('interrupted') or not captured <= datetime.fromisoformat(row['measured']) <= measured:
        raise ValueError('Unexpected measurement: ' + name)
    if 'error' not in row['build']:
        for key in ('source_sha256', 'profile_sha256'):
            if not re.fullmatch('[0-9a-f]{64}', row['build'].get(key, '')):
                raise ValueError(f'Missing {key}: {name}')
    return medians(row, zx04=True, phases=phases)


def compare(old, new, *, baseline=BASE):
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
    refresh = baseline != BASE
    # Earlier reports saved only the five warm samples. Require complete phase
    # records throughout a run as soon as any workload reports them.
    phases = any('phases_ms' in row['build'] or any(
        'warmup_ms' in batch or 'process_ms' in batch
        for side in ('zx', 'clever') for batch in row[side]) for row in current.values())
    before = {k: medians(v, zx04=refresh) for k, v in previous.items()}
    if refresh:
        if (old['ziran'].get('format') != 'ZX04' or new['schema'] != 2
                or new['baseline_sha256'] != baseline or list(previous) != list(current)):
            raise ValueError('Changed ZX04 baseline or workload order')
        captured = datetime.fromisoformat(new['ziran']['captured'])
        measured = datetime.fromisoformat(new['measured'])
        after = {k: recheck(v, previous[k], captured, measured, phases) for k, v in current.items()}
        unavailable = Counter(v['unavailable'] for v in current.values() if 'unavailable' in v)
        totals = score(after)
        if (new['attempted'] != len(current) - unavailable.total()
                or new['unknown'] != unavailable['unknown']
                or any(totals[k] != new[k] for k in ('matched', 'unpaired'))):
            raise ValueError('Inconsistent coverage counts')
    else:
        after = {k: medians(v, zx04=True, phases=phases) for k, v in current.items()}
    # Keep the original cohort fixed even if different workloads finished this time.
    fixed = {k: after[k] for k in before if before[k]}
    expected = 65 if refresh else 60
    if len(fixed) != expected:
        raise ValueError(f'Expected the original {expected} complete pairs')
    common = {k: v for k, v in fixed.items() if v}
    changes = {k: {side: v[side] / before[k][side] for side in v} for k, v in common.items()}
    reasons = Counter()
    for k, row in current.items():
        if 'unavailable' in row:
            reasons[row['unavailable']] += 1
        elif not after[k]:
            errors = {f'{side}: {batch["error"]}' for side in ['zx', 'clever']
                      for batch in row[side] if 'error' in batch}
            if 'error' in row['build']:
                reason = row['build']['error']
                errors.add('zx: ' + ('Wrong result' if reason.startswith('Expected ') else reason))
            reasons.update(sorted(errors))
    return dict(baseline=baseline, original=score(before), total=score(after),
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
    parser.add_argument('--zx04', action='store_true', help='Use the published 65-pair ZX04 baseline')
    args = parser.parse_args()
    raw = ZX04.read_bytes() if args.zx04 else subprocess.check_output(
        ['git', 'show', f'{BASE}:{ASSET}'], cwd=ROOT)
    baseline = hashlib.sha256(raw).hexdigest() if args.zx04 else BASE
    print(json.dumps(compare(json.loads(raw), json.loads(args.report.read_text()),
                             baseline=baseline), indent=2))
