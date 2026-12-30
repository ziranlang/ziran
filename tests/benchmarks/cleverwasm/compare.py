"""Compare saved Linux measurements with the original cohort or the current ZX01 cohort."""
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
ASSET = 'website/site/assets/cleverwasm-benchmarks-linux.json'
ROOT = Path(__file__).resolve().parents[3]
ZX01 = ROOT / 'tests/benchmarks/suites/cleverwasm.json'
ARCHIVE = ZX01.with_name('cleverwasm-full162-20261217.json')
# Only this exact historical capture is accepted as ZX04. The fixed 65 report
# changed its format label in 60fa1ac7e, leaving the inputs and timings intact.
PAGE_SHA256 = 'b70c448830c04cf0a94beddbc8f16a60f09ea382899e56696cbe42dd3c130cf5'
ARCHIVED_FIXED_SHA256 = '016d098ad57eeff6f7668fb63d49241f98c2b18c2c661fbda7afae30f9fd1cc3'


def duration(value):
    return type(value) in (int, float) and math.isfinite(value) and value > 0


def medians(row, *, zx01=False, phases=False):
    build = row['build']
    failed = 'error' in build
    if failed:
        if row['zx']:
            raise ValueError('Samples after failed validation: ' + row['id'])
    elif (type(build['compiled']) is not int or build['compiled'] <= 0
          or type(build['interpreted']) is not int or build['interpreted'] != 0):
        raise ValueError('Incomplete execution profile: ' + row['id'])
    elif zx01:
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
                if (not isinstance(batch['error'], str) or not batch['error']
                        or any(key in batch for key in ('ms', 'warmup_ms', 'process_ms'))):
                    raise ValueError('Samples attached to failed batch: ' + row['id'])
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
                or row.get('previous_error') != original['error'] or 'measured' in row
                or row['zx'] != [] or row['clever'] != [] or row['build'] != {}):
            raise ValueError('Invalid unmeasured workload: ' + name)
        return None
    try:
        fresh = captured <= datetime.fromisoformat(row.get('measured', '')) <= measured
    except (TypeError, ValueError):
        fresh = False
    if (not fresh or 'previous_error' in row or 'interrupted' in row['build']
            or not duration(row['build'].get('packaging_seconds'))):
        raise ValueError('Unexpected measurement: ' + name)
    if 'error' in row['build']:
        if not isinstance(row['build']['error'], str) or not row['build']['error']:
            raise ValueError('Missing attempt failure: ' + name)
    else:
        for key in ('source_sha256', 'profile_sha256'):
            if not re.fullmatch('[0-9a-f]{64}', row['build'].get(key, '')):
                raise ValueError(f'Missing {key}: {name}')
        if type(row['build'].get('image_bytes')) is not int or row['build']['image_bytes'] <= 16:
            raise ValueError('Invalid image size: ' + name)
    return medians(row, zx01=True, phases=phases)


def scope_check(report, previous, current):
    scope = report.get('capture_scope')
    indices = report.get('attempted_indices')
    # Historical schema-2 reports predate explicit capture scopes.
    if scope is None and indices is None:
        if all('unavailable' not in row for row in current.values()):
            raise ValueError('Full recapture requires explicit full162 scope')
        return 'reported_subset'
    fixed = [i for i, row in enumerate(previous.values()) if 'error' not in row['build']]
    additional = [17, 18, 19, 20, 21, 22, 25, 34, 37, 38, 45]
    expanded = fixed + additional
    scopes = {'fixed65': fixed, 'expanded76': expanded,
              'full162': expanded + [i for i in range(162) if i not in expanded]}
    attempted = [i for i, row in enumerate(current.values()) if 'unavailable' not in row]
    if (not isinstance(scope, str) or scope not in scopes or not isinstance(indices, list)
            or any(type(i) is not int for i in indices)
            or indices != scopes[scope] or sorted(indices) != attempted):
        raise ValueError('Inconsistent capture scope')
    return scope


def same_experiment(old, new):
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
    return previous, current


def compare(old, new, *, baseline=BASE):
    if new['ziran'].get('format') != 'ZX01':
        raise ValueError('Expected a verified ZX01 report')
    previous, current = same_experiment(old, new)
    refresh = baseline != BASE
    # Earlier reports saved only the five warm samples. Require complete phase
    # records throughout a run as soon as any workload reports them.
    phases = any('phases_ms' in row['build'] or any(
        'warmup_ms' in batch or 'process_ms' in batch
        for side in ('zx', 'clever') for batch in row[side]) for row in current.values())
    before = {k: medians(v, zx01=refresh) for k, v in previous.items()}
    if refresh:
        if (old['ziran'].get('format') != 'ZX01' or new['schema'] != 2
                or new['baseline_sha256'] != baseline or list(previous) != list(current)):
            raise ValueError('Changed ZX01 baseline or workload order')
        captured = datetime.fromisoformat(new['ziran']['captured'])
        measured = datetime.fromisoformat(new['measured'])
        if captured > measured:
            raise ValueError('Capture ends before it starts')
        # Every fresh refresh uses the current warmup/process/build records,
        # including rows whose historical attempt was interrupted or failed.
        after = {k: recheck(v, previous[k], captured, measured, True) for k, v in current.items()}
        scope = scope_check(new, previous, current)
        unavailable = Counter(v['unavailable'] for v in current.values() if 'unavailable' in v)
        totals = score(after)
        if (new['attempted'] != len(current) - unavailable.total()
                or new['unknown'] != unavailable['unknown']
                or any(totals[k] != new[k] for k in ('matched', 'unpaired'))):
            raise ValueError('Inconsistent coverage counts')
    else:
        after = {k: medians(v, zx01=True, phases=phases) for k, v in current.items()}
        scope = 'original_comparison'
    return summarize(before, after, current, scope, baseline, 65 if refresh else 60)


def summarize(before, after, current, scope, baseline, expected):
    # Keep the original cohort fixed even if different workloads finished this time.
    fixed = {k: after[k] for k in before if before[k]}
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
    return dict(baseline=baseline, capture_scope=scope,
                attempted=sum('unavailable' not in row for row in current.values()),
                original=score(before), total=score(after),
                lost=[k for k, v in fixed.items() if not v],
                gained=[k for k in after if after[k] and not before[k]],
                failures=dict(reasons), fixed_count=len(fixed),
                common_before=score({k: before[k] for k in common}), common_after=score(common),
                common_time_ratios={side: geometric_mean(v[side] for v in changes.values())
                                    for side in ['zx', 'clever']} if changes else {},
                current_over_original=changes)


def compare_page(raw, report=None):
    if hashlib.sha256(raw).hexdigest() != PAGE_SHA256:
        raise ValueError('Expected the pinned 17 December archive')
    page = json.loads(raw)
    original = ZX01.read_bytes()
    fixed = json.loads(original)
    previous, archived = same_experiment(fixed, page)
    if (page['ziran']['format'] != 'ZX04' or page['baseline_sha256'] != ARCHIVED_FIXED_SHA256
            or list(previous) != list(archived) or scope_check(page, previous, archived) != 'full162'):
        raise ValueError('Unexpected archive provenance')
    start = datetime.fromisoformat(page['ziran']['captured'])
    end = datetime.fromisoformat(page['measured'])
    before = {k: recheck(v, previous[k], start, end, True) for k, v in archived.items()}
    if score(before)['matched'] != page['matched'] or page['matched'] != 152:
        raise ValueError('Unexpected archive coverage')
    if report is None:
        return dict(baseline=PAGE_SHA256, format='ZX04', measured=page['measured'], total=score(before))
    # Keep every current-image gate, including the original 65 and capture scope.
    checked = compare(fixed, report, baseline=hashlib.sha256(original).hexdigest())
    if checked['capture_scope'] != 'full162':
        raise ValueError('A page comparison requires a complete full162 capture')
    current = indexed(report)
    after = {k: medians(v, zx01=True, phases=True) for k, v in current.items()}
    result = summarize(before, after, current, 'full162', PAGE_SHA256, 152)
    result.update(formats=['ZX04', 'ZX01'], measured=[page['measured'], report['measured']],
                  adapter_changes=[k for k, row in current.items() if 'adapter_change' in row['build']])
    return result


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('report', type=Path, nargs='?')
    parser.add_argument('--page', action='store_true',
                        help='Verify the archived page and optionally compare a fresh full162 capture')
    parser.add_argument('--zx01', action='store_true', help='Use the published 65-pair ZX01 baseline')
    parser.add_argument('--baseline', type=Path,
                        help='Use this captured ZX01 baseline instead of the checkout copy')
    args = parser.parse_args()
    if args.page:
        if args.zx01 or args.baseline:
            parser.error('--page uses the fixed archive and checkout baseline')
        report = json.loads(args.report.read_bytes()) if args.report else None
        print(json.dumps(compare_page(ARCHIVE.read_bytes(), report), indent=2))
        raise SystemExit(0)
    if not args.report:
        parser.error('A current report is required')
    if args.baseline and not args.zx01:
        parser.error('--baseline requires --zx01')
    raw = (args.baseline or ZX01).read_bytes() if args.zx01 else subprocess.check_output(
        ['git', 'show', f'{BASE}:{ASSET}'], cwd=ROOT)
    baseline = hashlib.sha256(raw).hexdigest() if args.zx01 else BASE
    print(json.dumps(compare(json.loads(raw), json.loads(args.report.read_text()),
                             baseline=baseline), indent=2))
