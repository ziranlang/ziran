#!/usr/bin/env python3
"""Time xterm and Marked workloads in the ZX interpreter, as native executables
and in the pinned upstream libraries, and compare every output."""
import argparse
from datetime import datetime, timezone
import hashlib
import json
import math
import os
import platform
from pathlib import Path
import shutil
import statistics
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
EDITS = {'xterm': ('xterm-full', 'xterm-incremental'),
         'marked': ('marked-full', 'marked-incremental')}
BULK = {'xterm': 'xterm-output', 'marked': 'marked-parse'}
# Workloads the upstream library can run. xterm.js draws rows only in a browser.
REFERENCE = {'xterm': ('xterm-output',), 'marked': ('marked-full', 'marked-parse')}
PACKAGES = {'xterm': '@xterm/headless', 'marked': 'marked'}


def digest(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def prepare(directory, modules):
    """Build every runner input. The directory can be measured on another host."""
    ROOT = HERE.parents[2]
    directory.mkdir(parents=True, exist_ok=True)
    quiet = dict(cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
    for name in modules:
        for key in (*EDITS[name], BULK[name]):
            source = HERE / (key + '.c')
            subprocess.run([ROOT / 'ziran', 'build', source, '--target', 'zx',
                            '-o', directory / (key + '.zx')], **quiet)
            subprocess.run([ROOT / 'ziran', 'build', source, '--target', 'native',
                            '-o', directory / key], **quiet)
    subprocess.run([os.environ.get('CC', 'cc'), '-O1', '-o', directory / 'peak',
                    HERE / 'peak.c'], **quiet)
    # The standalone image runner works from any directory, unlike the compiler.
    subprocess.run(['make', '-s', 'build/zx-core'], **quiet)
    shutil.copy2(ROOT / 'build/zx-core', directory / 'zx-runner')
    if directory != HERE:
        shutil.copy2(HERE / 'run.py', directory / 'run.py')
    subprocess.run([ROOT / 'node_modules/.bin/esbuild', HERE / 'reference.mjs', '--bundle',
                    '--platform=node', '--format=esm', '--log-level=warning',
                    '--outfile=' + str(directory / 'reference.mjs')], **quiet)
    versions = {package: json.loads((ROOT / 'node_modules' / package / 'package.json')
                                    .read_text())['version']
                for package in (PACKAGES[name] for name in modules)}
    revisions = {project: subprocess.check_output(['git', 'rev-parse', 'HEAD'],
                                                  cwd=ROOT / path, text=True).strip()
                 for project, path in [('ziran', '.'), ('terminal', 'modules/terminal'),
                                       ('text', 'modules/text')]}
    # The revisions name commits. Local compiler or runtime edits change the
    # built programs, so the report lists them beside the artifact digests.
    status = subprocess.check_output(['git', 'status', '--porcelain', '--', 'src', 'Makefile'],
                                     cwd=ROOT, text=True)
    artifacts = {path.name: digest(path) for path in sorted(directory.iterdir())
                 if path.name != 'manifest.json'}
    (directory / 'manifest.json').write_text(json.dumps(
        dict(modules=modules, revisions=revisions, references=versions,
             uncommitted_sources=[line[3:] for line in status.splitlines()],
             artifacts=artifacts), indent=2) + '\n')


def run(label, command, directory):
    """Run one workload in a fresh process and return its samples and output."""
    # The launcher reports the workload's own peak RSS as the last line. The
    # output goes to a file, so it never occupies a pipe buffer.
    with tempfile.TemporaryFile() as output:
        status = subprocess.run([directory / 'peak', *command], cwd=directory,
                                stdout=output).returncode
        if status:
            raise SystemExit(f'{label} exited with {status}')
        output.seek(0)
        rows = [json.loads(line) for line in output]
    peak = rows.pop()['peak_rss_kib']
    samples = [row for row in rows if 'ms' in row]
    if len(samples) != 20:
        raise SystemExit(f'{label} returned {len(samples)} samples, expected 20')
    durations = [row['ms'] for row in samples]
    times = sorted(durations)
    if times[0] <= 0:
        raise SystemExit(f'{label} timer precision insufficient or clock moved backwards')
    result = dict(samples=len(samples), median_ms=statistics.median(times),
                  p95_ms=times[math.ceil(.95 * len(times)) - 1],
                  steps_per_sample=statistics.median(row['steps'] for row in samples),
                  peak_rss_kib=peak, samples_ms=durations)
    return rows, samples, result


def signature(value):
    return hashlib.sha256(json.dumps(value, sort_keys=True).encode()).hexdigest()


def edit(label, command, directory):
    _, samples, result = run(label, command, directory)
    signatures = [signature(row['output']) for row in samples]
    if len(set(signatures)) != 2 or signatures[2:] != signatures[:-2]:
        raise SystemExit(f'{label} did not alternate between two distinct outputs')
    result['edits_per_second'] = round(1000 / statistics.mean(result['samples_ms']), 2)
    if 'reused' in samples[0]:
        result['min_reused'] = min(row['reused'] for row in samples)
        result['total'] = max(row['total'] for row in samples)
    return signatures, result


def bulk(label, command, directory):
    rows, samples, result = run(label, command, directory)
    sizes = {row['bytes'] for row in samples}
    if len(sizes) != 1 or 'output' not in rows[-1]:
        raise SystemExit(f'{label} returned no single input size or no final output')
    result['bytes'] = sizes.pop()
    result['megabytes_per_second'] = result['bytes'] / result['median_ms'] / 1000
    return (result['bytes'], signature(rows[-1]['output'])), result


def commands(directory, key):
    """The same workload on each Ziran runtime."""
    return {'zx': [directory / 'zx-runner', directory / (key + '.zx')],
            'native': [directory / key]}


def measure(directory, modules):
    manifest = json.loads((directory / 'manifest.json').read_text())
    changed = [name for name, expected in manifest['artifacts'].items()
               if digest(directory / name) != expected]
    if changed or not set(modules) <= set(manifest['modules']):
        raise SystemExit(f'Prepared inputs are missing or changed: {changed or modules}')
    with open('/proc/cpuinfo') as cpuinfo:
        cpu = next((line.split(':', 1)[1].strip() for line in cpuinfo
                    if line.startswith('model name')), platform.processor())
    node = subprocess.check_output(['node', '--version'], text=True).strip()
    report = dict(measured=datetime.now(timezone.utc).isoformat(timespec='seconds'),
                  platform=f'{platform.system()} {platform.machine()}', cpu=cpu, node=node,
                  sampling=dict(warmup_steps=3, samples=20, minimum_sample_ms=40),
                  revisions=manifest['revisions'], references=manifest['references'],
                  uncommitted_sources=manifest['uncommitted_sources'],
                  artifacts=manifest['artifacts'])
    for name in modules:
        full_key, incremental_key = EDITS[name]
        edits, expected = {}, None
        for runtime in ('zx', 'native'):
            full, baseline = edit(f'{full_key} ({runtime})',
                                  commands(directory, full_key)[runtime], directory)
            partial, incremental = edit(f'{incremental_key} ({runtime})',
                                        commands(directory, incremental_key)[runtime],
                                        directory)
            expected = expected or full
            if partial != full or full != expected:
                raise SystemExit(f'{name} edit output differs on {runtime}')
            if not incremental['min_reused'] or (name == 'xterm' and baseline['min_reused']):
                raise SystemExit(f'{name} edit reuse is not as expected on {runtime}')
            baseline['min_reused'], baseline['total'] = 0, incremental['total']
            edits[runtime] = dict(full=baseline, incremental=incremental)
        if full_key in REFERENCE[name]:
            upstream, result = edit(f'{full_key} (reference)',
                                    ['node', directory / 'reference.mjs', full_key],
                                    directory)
            if upstream != expected:
                raise SystemExit(f'{name} edit output differs from the upstream library')
            edits['reference'] = dict(full=result)
        key = BULK[name]
        runs = commands(directory, key)
        runs['reference'] = ['node', directory / 'reference.mjs', key]
        throughput, expected = {}, None
        for runtime, command in runs.items():
            identity, result = bulk(f'{key} ({runtime})', command, directory)
            expected = expected or identity
            if identity != expected:
                raise SystemExit(f'{name} bulk output differs on {runtime}')
            throughput[runtime] = result
        report[name] = dict(edit=edits, bulk=throughput)
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--module', choices=['xterm', 'marked'])
    parser.add_argument('--output', type=Path)
    stage = parser.add_mutually_exclusive_group()
    stage.add_argument('--prepare', type=Path, metavar='DIRECTORY',
                       help='build the inputs only, to measure them elsewhere')
    stage.add_argument('--measure', type=Path, metavar='DIRECTORY',
                       help='measure inputs built earlier by --prepare')
    args = parser.parse_args()
    modules = [args.module] if args.module else ['xterm', 'marked']
    if args.prepare:
        prepare(args.prepare.resolve(), modules)
        return
    if args.measure:
        report = measure(args.measure.resolve(), modules)
    else:
        with tempfile.TemporaryDirectory(prefix='ziran-modules-') as scratch:
            prepare(Path(scratch), modules)
            report = measure(Path(scratch), modules)
    text = json.dumps(report, indent=2) + '\n'
    if args.output:
        args.output.write_text(text)
    print(text, end='')


if __name__ == '__main__':
    main()
