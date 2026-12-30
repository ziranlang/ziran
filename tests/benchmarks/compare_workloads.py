"""Compare fresh page workload captures with their indexed raw samples, offline."""
import argparse
from collections import Counter
import hashlib
import json
import math
from pathlib import Path
import re
from statistics import median

SITE = Path(__file__).resolve().parents[2] / 'website/site'
SOURCES = {
    'cui': ('driver.c', 'scenes.ts'),
    'love': ('main.lua',),
    'react-native': ('App.tsx', 'GridProbe.java', 'grid.ts', 'main.tsx'),
    'mui': (),
    'wasm4': ('cart.c', 'wasm4.h'),
}
# These specific changes preserve the measured operation. Keep the change visible
# in each result and also require identical work, protocol and recorded outputs.
REVIEWED = {
    ('driver.c', 'fbff2472536f6fae69aacc4506bd3d08a951040b13512c02f9c5f46f6de7ee8c',
     '6d26639cd2448e425404bd4768044214ece2dc1a9393c5fdaca490df7493a7f8'):
        'CUI driver includes platform/image.h',
    ('scenes.ts', '15182c07deabf418bbd19f4bcbafa0749500f0972dd92c8dc4932dc37981a51e',
     '4769c221fc11751258fd1e7d3303dcac082853f65ed2671efa3877fc91641c17'):
        'CUI package import path',
    ('main.lua', 'd7777f663fd9e1ac99f2c491b89b594a82bc78da843715f51831cf5037eb80f0',
     'b6291c93c7fc71eb1db6099e8a48e5e6d0d626112e299ba6ca97877c85211fe1'):
        'WebGL batching added, native single-call timer unchanged',
}


def baselines():
    index = json.loads((SITE / 'assets/benchmark-platforms.json').read_bytes())
    for suite in SOURCES:
        for target, entry in index['suites'][suite]['platforms'].items():
            for mode, row in [(target, entry), *entry.get('compatibility', {}).items()]:
                if row['status'] == 'measured':
                    key = suite + '-' + mode if suite == 'love' else suite
                    yield key, (suite, SITE / row['report'])


def samples(row, side):
    if len(row[side]) != 4:
        raise ValueError(f"{row['name']} {side}: expected four pairs")
    values = []
    for batch in row[side]:
        ms = batch.get('ms', [])
        if len(ms) != 5 or not all(type(x) in (int, float) and math.isfinite(x) and x > 0 for x in ms):
            raise ValueError(f"{row['name']} {side}: {batch.get('error', 'invalid samples')}")
        values.extend(ms)
    return median(values)


def rows(report, suite):
    if (report['pairs'], report['samples'], report['warmups']) != (4, 5, 2):
        raise ValueError('Expected four pairs of two warmups and five measured samples')
    result = {}
    for row in report['workloads']:
        key = (row.get('app', ''), row['group'], row['name'], row['work'])
        if key in result:
            raise ValueError('Duplicate workload ' + str(key))
        ref = 'react' if suite == 'react-native' else suite
        zx, stock = samples(row, 'zx'), samples(row, ref)
        result[key] = dict(zx_ms=zx, reference_ms=stock, reference_over_zx=stock / zx)
        if suite == 'cui':
            if len(row['rgbaSha256']) != 57:
                raise ValueError('Expected 57 frames')
            result[key]['frames'] = row['rgbaSha256']
        elif suite == 'wasm4':
            frames = row['wasm4'][0]['hashes']
            if len(frames) != 7 or len(set(frames)) < 2:
                raise ValueError('Incomplete or static framebuffer')
            for batch in row['wasm4'] + row['zx']:
                if batch['hashes'] != frames or batch['reference_hashes'] != frames:
                    raise ValueError('Framebuffer mismatch')
                for elapsed, ms in zip(batch['elapsed_ms'], batch['ms'], strict=True):
                    if not math.isclose(elapsed / report['timing']['repetitions'], ms):
                        raise ValueError('Invalid per-call timing')
            result[key]['frames'] = frames
        elif suite == 'mui':
            bundle, = [b for b in report['bundles'] if b['app'] == row['app']]
            result[key]['source'] = [bundle['sha256'], bundle.get('stylesheetSha256')]
    if not result:
        raise ValueError('Empty workload list')
    return result


def platform_identity(report):
    # LÖVE stores the Chromium version in the device field. A patch update
    # is an environment change, as it is for the other browser suites.
    platform = report.get('platform')
    if platform and platform.get('id') == 'web' and platform.get('execution') == 'browser':
        name = platform.get('device', '')
        build = re.fullmatch(r'(Chromium \d+\.\d+\.\d+)\.\d+( .*)?', name)
        if build:
            return {**platform, 'device': build[1] + (build[2] or '')}
    return platform


def compare(suite, old, new):
    left, right = rows(old, suite), rows(new, suite)
    if left.keys() != right.keys():
        raise ValueError(f'Workload changes: {left.keys() ^ right.keys()}')
    fields = ['cpu', 'device', 'abi', 'viewport', 'timing', 'framesPerBatch',
              'firstInPair', 'renderer', 'clock', 'upstream', 'wasm4', 'love_js', 'filesystem']
    changed = [key for key in fields if old.get(key) != new.get(key)]
    if platform_identity(old) != platform_identity(new):
        changed.append('platform')
    notes = []
    for name in SOURCES[suite]:
        a, b = old['sha256'][name], new['sha256'][name]
        if a == b:
            continue
        note = REVIEWED.get((name, a, b))
        if note and not (suite == 'love' and old['platform']['id'] == 'web'):
            notes.append(note)
        else:
            changed.append(name)
    result = []
    for key, before in left.items():
        after = right[key]
        reasons = list(changed)
        for field in ['frames', 'source']:
            if before.pop(field, None) != after.pop(field, None):
                reasons.append(field)
        row = dict(app=key[0], group=key[1], name=key[2], work=key[3], before=before, after=after)
        if reasons:
            row.update(status='not comparable', differences=reasons)
        else:
            for metric in ['zx', 'reference']:
                row[metric + '_time_change_pct'] = (after[metric + '_ms'] / before[metric + '_ms'] - 1) * 100
            delta = row['zx_time_change_pct']
            row['status'] = 'faster' if delta < 0 else 'slower' if delta > 0 else 'equal'
        result.append(row)
    environment = {key: [old.get(key), new.get(key)] for key in ['system', 'chromium', 'platform', 'wine', 'runtimes']
                   if old.get(key) != new.get(key)}
    return dict(suite=suite, measured=[old['measured'], new['measured']], reviewed_changes=notes,
                environment_changes=environment, counts=Counter(r['status'] for r in result),
                workloads=result)


def main():
    options = dict(baselines())
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('group', choices=options)
    parser.add_argument('capture', type=Path)
    parser.add_argument('--output', required=True, type=Path)
    args = parser.parse_args()
    suite, baseline = options[args.group]
    a, b = baseline.read_bytes(), args.capture.read_bytes()
    result = compare(suite, json.loads(a), json.loads(b))
    result.update(baseline=str(baseline.relative_to(SITE)), sha256=[hashlib.sha256(x).hexdigest() for x in (a, b)])
    with args.output.open('x') as stream:
        json.dump(result, stream, indent=2, allow_nan=False)
        stream.write('\n')
    print(args.group, dict(result['counts']))


if __name__ == '__main__':
    main()
