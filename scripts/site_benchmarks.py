#!/usr/bin/env python3
"""Publish only complete comparisons from the measured benchmark reports."""
import argparse
from datetime import datetime
import hashlib
import json
import math
from pathlib import Path
from statistics import median
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
ASSETS = ROOT / 'site/assets'
SOURCE = ROOT / 'tests/benchmarks/suites/zx01-measured.json'
OUTPUT = ASSETS / 'benchmark-pairs.json'


def require(condition, message):
    if not condition:
        raise ValueError(message)


def measurement(cell, pairs):
    require(cell['metrics']['output_validation'] == 'verified' and
            cell['metrics']['process_time'] == 'measured' and
            cell['metrics']['artifact_size'] == 'measured' and
            cell['metrics']['peak_rss'].startswith('measured via '), 'Incomplete validation')
    samples = cell['samples']
    require(len(samples) == 2 * pairs, 'Incomplete sample set')
    values = {}
    for variant in ('startup', 'workload'):
        batch = [s for s in samples if s['variant'] == variant]
        require(sorted(s['pair'] for s in batch) == list(range(pairs)), 'Missing or duplicate pair')
        for key in ('launch_exit_ns', 'peak_kib', 'cpu_ns'):
            series = sorted(s[key] for s in batch)
            require(all(type(n) is int and n >= 0 for n in series), 'Invalid measurement')
            summary = cell['statistics'][variant][key]
            calculated = [median(series), series[math.ceil(.95 * pairs) - 1]]
            require(summary['n'] == pairs and calculated == [summary['median'], summary['p95']],
                    'Raw samples and reported statistics disagree')
            if variant == 'workload' or key == 'launch_exit_ns':
                values['startup_ns' if variant == 'startup' else key] = calculated
    artifact = cell['variants']['workload']['artifact']
    for key in ('bytes', 'gzip_9'):
        require(type(artifact[key]) is int and artifact[key] > 0, 'Invalid file size')
        values[key] = artifact[key]
    return values


def paired_cases(report):
    pairs = report['pairs']
    require(report['schema'] == 1 and report['capture_status'] == 'verified' and
            type(pairs) is int and pairs >= 32,
            'Expected a verified timing capture')
    cases = {}
    for case, cells in report['matrix'].items():
        matched = {k: v for k, v in cells.items() if v['status'] == 'verified'}
        if 'zx01' not in matched or len(matched) < 2:
            continue
        for variant in ('startup', 'workload'):
            results = {(cell['variants'][variant]['reference_stdout'],
                        cell['variants'][variant]['rounds']) for cell in matched.values()}
            require(len(results) == 1, f'Different workload contracts for {case}')
        cases[case] = {k: measurement(cell, pairs) for k, cell in matched.items()}
    require(cases, 'No comparable ZX01 workloads')
    return cases


def gui_pairs(report):
    # Every comparison uses the same revision on both sides. A run that only
    # measured a historical baseline cannot contribute a current pair.
    result = {}
    for run in sorted(report['runs'], key=lambda item: datetime.fromisoformat(item['measured'])):
        for meta in report['apps']:
            app = run['apps'].get(meta['id']) or {}
            native = (app.get('native') or {}).get('current')
            web = app.get('web')
            if not native or not web or not native['sessions'] or not web['visits']:
                continue
            if (app.get('failures') or web.get('failed_visits') or web.get('errors') or
                    any(f.get('app') == meta['id'] for f in run.get('failures', []))):
                continue
            metrics = {'First frame (ms)': [native['cold_start_ms']['median'],
                                            web['cold_start_first_frame_ms']['median']]}
            for percentile in (50, 90, 99):
                metrics[f'Frame p{percentile} (ms)'] = [
                    (side.get('frames') or {}).get(f'p{percentile}_ms') for side in (native, web)]
            for label, key in [('Click (ms)', 'click_latency_ms'), ('Typing (ms)', 'typing_latency_ms'),
                               ('Scroll (ms)', 'scroll_latency_ms'), ('CPU per frame (ms)', 'cpu_ms_per_frame'),
                               ('Peak RSS (KiB)', 'peak_rss_kib'), ('Image (bytes)', 'image_bytes')]:
                metrics[label] = [native.get(key), web.get(key)]
            rows = {key: values for key, values in metrics.items()
                    if all(type(n) in (float, int) and math.isfinite(n) and n >= 0 for n in values)}
            if rows:
                result[meta['id']] = dict(title=meta['title'], measured=run['measured'],
                                          commit=run['commit'], rows=rows)
    return result


def generate(source):
    raw = source.read_bytes()
    data = json.loads(raw)
    gui = json.loads((ASSETS / 'gui-benchmarks.json').read_text())
    return dict(schema=1, measured=data['timing_start']['at'], pairs=data['pairs'],
                source=source.relative_to(ROOT).as_posix(), sha256=hashlib.sha256(raw).hexdigest(),
                cases=paired_cases(data), apps=gui_pairs(gui))


def build(check=False):
    # Validate the independent CPU replay before publishing any comparison.
    # Share the importer’s checks for sample hashes, rotation and medians.
    subprocess.run([sys.executable, '-B', ROOT / 'tests/benchmarks/applications/shovey/replay.py',
                    'validate', ASSETS / 'shovey-replay-linux.json'], check=True)
    data = generate(SOURCE)
    text = json.dumps(data, ensure_ascii=False, allow_nan=False, indent=2) + '\n'
    if check:
        require(OUTPUT.read_text() == text, 'Benchmark comparisons need regeneration')
    else:
        OUTPUT.write_text(text)
    print(f"{len(data['cases'])} runtime workloads and {len(data['apps'])} paired apps checked")


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    build(parser.parse_args().check)
