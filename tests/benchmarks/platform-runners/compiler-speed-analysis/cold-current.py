"""Measure the current Linux compiler on full TSX apps, without relinking it."""
import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import runpy
import signal
from statistics import median
import subprocess
import tempfile
import time

HERE = Path(__file__).resolve().parent
P = runpy.run_path(str(HERE / 'memory-profile.py'))
H, ROOT, BIN, digest, command = (P[k] for k in ('H', 'ROOT', 'BIN', 'digest', 'command'))
APPS = H['APPS']
ROUNDS = 8


def fingerprint(items):
    return hashlib.sha256(json.dumps(items, sort_keys=True).encode()).hexdigest()


def snapshot(names=APPS):
    inputs = dict(compiler=digest(BIN), revision=H['git'](ROOT / 'src/compiler', 'rev-parse', 'HEAD'),
                  references=fingerprint(H['references']()), apps={})
    for name in names:
        app = APPS[name]
        marker = app / 'modules/.ziran-installed'
        H['check'](marker.is_file() and list(marker.parent.iterdir()) == [marker],
                   'expected a managed, source-only installation')
        files = H['sources'](app)
        inputs['apps'][name] = dict(sources=fingerprint(files), count=len(files),
                                    stamp=digest(marker), lock=digest(app / 'ziran.lock'),
                                    linked=(app / 'ziran.local.toml').exists(),
                                    revision=H['git'](app, 'rev-parse', 'HEAD'))
    return inputs


def packages(work, app):
    project = hashlib.sha256(os.fsencode(app.resolve())).hexdigest()
    stamp = (app / 'modules/.ziran-installed').read_text().strip()
    H['check'](len(stamp) == 64 and all(c in '0123456789abcdef' for c in stamp), 'invalid package stamp')
    package_dir = work / 'cache/ziran/projects' / project / 'packages' / stamp
    records = json.loads((app / 'ziran.lock').read_text())['packages']
    files = {}
    for source in package_dir.rglob('*'):
        if not source.is_file():
            continue
        relative = source.relative_to(package_dir)
        owner = '/'.join(relative.parts[:2])
        name = '/'.join(relative.parts[2:])
        value = digest(source)
        H['check'](records[owner]['files'].get(name) == value, 'installed file differs from lock')
        files[str(relative)] = value
    H['check'](files, 'no installed dependencies')
    return fingerprint(files)


def memory(pid):
    path = Path(f'/proc/{pid}/smaps_rollup')
    counters = {line.split(':')[0]: int(line.split()[1]) for line in path.read_text().splitlines()[1:]}
    if not counters:
        raise ProcessLookupError(pid)
    return dict(pss=counters['Pss'], rss=counters['Rss'], swap_pss=counters['SwapPss'],
                private=counters['Private_Clean'] + counters['Private_Dirty'],
                shared=counters['Shared_Clean'] + counters['Shared_Dirty'])


def sample(argv, app, env, row):
    # The memory reader affects the child's elapsed time. Never score this build.
    peaks = row['sampled_peaks_kib'] = {}
    row['samples'] = 0
    with tempfile.TemporaryFile(dir=env['TMPDIR']) as log, subprocess.Popen(
            argv, cwd=app, env=env, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
            stderr=log, start_new_session=True) as proc:
        deadline = time.monotonic() + 180
        try:
            while proc.poll() is None:
                H['check'](time.monotonic() < deadline, 'memory probe timeout')
                try:
                    readings = memory(proc.pid)
                except (ProcessLookupError, FileNotFoundError):
                    proc.wait(timeout=2)
                    break
                for key, value in readings.items():
                    peaks[key] = max(peaks.get(key, 0), value)
                row['samples'] += 1
                time.sleep(.02)
        finally:
            if proc.poll() is None:
                os.killpg(proc.pid, signal.SIGKILL)
                proc.wait()
            row['exit'] = proc.returncode
            log.seek(0)
            row['stderr_sha256'] = hashlib.file_digest(log, 'sha256').hexdigest()
        H['check'](proc.returncode == 0 and row['samples'] > 0, 'memory probe failed')


def capture(work, row, inputs, expected):
    name = row['app']
    app = APPS[name]
    env = P['environment'](work)
    command([BIN, 'install'], app, env, row.setdefault('install', {}))
    refs = H['references']()
    H['check'](fingerprint(refs) == inputs['references'], 'reference drift')
    for relative in refs:
        dest = work / 'cache' / relative
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.symlink_to(H['CACHE'] / relative)
    row['packages'] = packages(work, app)
    H['check'](digest(BIN) == inputs['compiler'] and
               fingerprint(H['sources'](app)) == inputs['apps'][name]['sources'], 'pre-build drift')
    image = work / 'out.zx'
    argv = [BIN, 'build', app / 'app.tsx', '--target', 'zx', '-o', image]
    if row['sampled']:
        sample(argv, app, env, row)
    else:
        start = time.perf_counter_ns()
        command(argv, app, env, row)
        row['elapsed_ms'] = (time.perf_counter_ns() - start) / 1e6
        row['cpu_ms'] = row.pop('diagnostic_cpu_s') * 1000
        row['peak_rss_kib'] = row.pop('diagnostic_rss_kib')
    row['image'] = dict(sha256=digest(image), bytes=image.stat().st_size)
    command([BIN, 'inspect', image], ROOT, env, row.setdefault('inspect', {}), 60)
    H['check'](digest(image) == row['image']['sha256'] and row['image']['bytes'] > 0, 'image changed')
    H['check'](packages(work, app) == row['packages'], 'post-build package drift')
    current = snapshot(inputs['apps'])
    changed = [key for key in inputs if inputs[key] != current[key]]
    if changed:
        row['after'] = current
        raise H['Rejected']('post-build drift: ' + ', '.join(changed))
    identity = (row['image'], row['packages'], row['stderr_sha256'], row['inspect']['stderr_sha256'])
    H['check'](expected.setdefault(name, identity) == identity, 'image, packages or diagnostics changed')


def summarize(rows):
    result = {}
    for name in APPS:
        scored = [row for row in rows if row['app'] == name and not row['sampled']]
        H['check']([row['round'] for row in scored] == list(range(ROUNDS)), 'incomplete series')
        result[name] = {}
        for key in ('elapsed_ms', 'cpu_ms', 'peak_rss_kib'):
            values = [row[key] for row in scored]
            result[name][key] = dict(median=median(values), maximum=max(values))
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--check', action='store_true', help='Check inputs only')
    mode.add_argument('--output', type=Path)
    parser.add_argument('--probe', choices=APPS, help='One cold and one sampled build, no score')
    args = parser.parse_args()
    names = [args.probe] if args.probe else list(APPS)
    if args.check:
        print(json.dumps(snapshot(names), indent=2))
        memory(os.getpid())
        return
    H['check'](not args.output.exists() and args.output.parent.is_dir(), 'need new output path')
    result = dict(valid=False, measured=datetime.now(timezone.utc).isoformat(), rows=[],
                  runner=digest(HERE / 'cold-current.py'), load=os.getloadavg())
    expected = {}
    try:
        rounds = 1 if args.probe else ROUNDS
        result['mode'] = 'probe' if args.probe else 'series'
        inputs = result['inputs'] = snapshot(names)
        for i in range(rounds + 1):
            for name in names[::(-1 if i % 2 else 1)]:
                row = dict(app=name, round=i, sampled=i == rounds)
                result['rows'].append(row)
                with tempfile.TemporaryDirectory(prefix='cold-zx-', dir=os.environ['TMPDIR']) as tmp:
                    capture(Path(tmp), row, inputs, expected)
                print(name, i, row.get('elapsed_ms', row.get('sampled_peaks_kib')), flush=True)
        if not args.probe:
            result['summary'] = summarize(result['rows'])
        result['valid'] = True
    except H['Rejected'] as error:
        result['rejection'] = str(error)
        raise
    finally:
        result['end_load'] = os.getloadavg()
        H['publish'](args.output, result)


if __name__ == '__main__':
    main()
