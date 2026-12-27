#!/usr/bin/env python3
"""Compare the same main.lua in LÖVE 11.5 and the current ZX runner."""

import argparse
from contextlib import contextmanager
from datetime import datetime, timezone
import hashlib
import json
import math
import os
from pathlib import Path
import platform
import shutil
import statistics
import subprocess
import sys
import tempfile
import zipfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
SOURCE = HERE / 'main.lua'
PAIRS = 4
SAMPLES = 5
WORKLOADS = 24
sys.path.insert(0, str(HERE.parent))
from lib.platform import host_cpu, metadata


def sha(path):
    digest = hashlib.sha256()
    with path.open('rb') as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b''):
            digest.update(block)
    return digest.hexdigest()


def revision(repo, paths):
    def git(*args):
        return subprocess.check_output(['git', *args], cwd=repo, text=True).strip()

    return {'base': git('rev-parse', 'HEAD'),
            'modified': bool(git('status', '--porcelain', '--', *paths))}


def parse(text, isolated):
    records = {}
    info = {}
    count = None
    saved = False
    for line in text.splitlines():
        tag, *fields = line.split('\t')
        if tag == 'SAVE':
            if saved or len(fields) != 1 or not isolated(fields[0]):
                raise ValueError(f'Unexpected save directory: {fields}')
            saved = True
        elif tag in ('RENDERER', 'VERSION', 'ENGINE'):
            if tag.lower() in info or not fields or not fields[0]:
                raise ValueError(f'Invalid runtime metadata: {line}')
            info[tag.lower()] = fields
        elif tag == 'FINISHED':
            if count is not None or len(fields) != 1 or len(records) != WORKLOADS:
                raise ValueError('Incomplete or duplicated benchmark')
            count = int(fields[0])
        elif tag in ('RESULT', 'ERROR'):
            group, name, work, *values = fields
            key = (group, name, work)
            if key in records:
                raise ValueError(f'Duplicate result for {name}')
            if tag == 'ERROR':
                records[key] = {'error': ' '.join(values)}
            else:
                times = list(map(float, values))
                if len(times) != SAMPLES or not all(math.isfinite(t) and t > 0 for t in times):
                    raise ValueError(f'Invalid samples for {name}')
                records[key] = {'ms': times}
    if not saved or len(records) != count or len(info) != 3:
        raise ValueError(f'Incomplete game output\n{text[-1000:]}')
    return info, records


@contextmanager
def linux(folder, source, archive, args):
    love = shutil.which(os.environ.get('LOVE', 'love'))
    if not love:
        raise ValueError('Install LÖVE 11.5 or set LOVE to its executable')
    image = folder / 'comparison.zx'
    subprocess.run(['./ziran', 'build', source, '--target', 'zx', '-o', image],
                   cwd=ROOT, check=True, timeout=180)
    subprocess.run(['make', '-s', '-j1', 'build/ziran-run'], cwd=ROOT, check=True)
    commands = {'love': [love, archive], 'zx': [ROOT / 'ziran', 'run', image]}

    def launch(runtime, pair):
        saves = folder / f'save-{pair}-{runtime}'
        env = dict(os.environ, XDG_DATA_HOME=str(saves), ALSOFT_DRIVERS='null',
                   LIBGL_ALWAYS_SOFTWARE='1', LP_NUM_THREADS='2')
        out = subprocess.check_output(commands[runtime], cwd=ROOT, env=env,
                                      timeout=180, text=True)
        return out, lambda path: Path(path).resolve().is_relative_to(saves.resolve())

    files = {'love': Path(love), 'comparison.zx': image,
             'ziran-compile': ROOT / 'build/ziran-compile', 'ziran-run': ROOT / 'build/ziran-run'}
    filesystem = subprocess.check_output(['stat', '-f', '-c', '%T', folder], text=True).strip()
    yield {'platform': metadata('linux'), 'cpu': host_cpu(), 'filesystem': filesystem,
           'system': platform.system() + ' ' + platform.release()}, files, launch


def measure(folder, prepare, args, *, source=SOURCE):
    archive = folder / 'comparison.love'
    with zipfile.ZipFile(archive, 'w') as game:
        game.writestr(zipfile.ZipInfo('main.lua'), source.read_bytes(), compress_type=zipfile.ZIP_DEFLATED)
    machines = {}
    rows = {}
    with prepare(folder, source, archive, args) as (details, files, launch):
        files.update({'comparison.love': archive, 'main.lua': source, 'run.py': Path(__file__),
                      'platform.py': HERE.parent / 'lib/platform.py'})
        if args.platform != 'linux':
            adapter = Path(sys.modules[prepare.__module__].__file__)
            files.update({adapter.name: adapter, 'upstream.py': HERE / 'upstream.py'})
        hashes = {name: sha(path) for name, path in files.items()}
        for pair in range(PAIRS):
            order = ('love', 'zx') if pair % 2 == 0 else ('zx', 'love')
            for runtime in order:
                print(f'Pair {pair + 1}/{PAIRS} .{runtime}', flush=True)
                info, records = parse(*launch(runtime, pair))
                if machines.setdefault(runtime, info) != info:
                    raise ValueError(f'Runtime changed during measurement: {runtime}')
                if runtime == 'love' and info['version'][:2] != ['11', '5']:
                    raise ValueError('This comparison requires LÖVE 11.5')
                if rows and list(rows) != list(records):
                    raise ValueError('The runtime workload lists differ')
                for key, result in records.items():
                    rows.setdefault(key, {'love': [], 'zx': []})[runtime].append(result)
                if any(sha(path) != hashes[name] for name, path in files.items()):
                    raise ValueError('Benchmark inputs changed during measurement')
    if machines['love']['renderer'][-1] != machines['zx']['renderer'][-1]:
        raise ValueError(f'Different rendering devices: {machines}')
    return {**details, 'runtimes': machines, 'sha256': hashes,
            'workloads': [dict(group=group, name=name, work=work, **results)
                          for (group, name, work), results in rows.items()]}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', required=True, type=Path)
    parser.add_argument('--platform', choices=['linux', 'windows', 'android', 'web'], default='linux')
    parser.add_argument('--serial', help='Android development device ADB serial')
    parser.add_argument('--wine', action='store_true', help='Run both Windows builds under Wine')
    args = parser.parse_args()
    if args.platform == 'android' and not args.serial:
        parser.error('Select a development device with --serial')
    if args.wine and args.platform != 'windows':
        parser.error('--wine requires --platform windows')
    if args.platform in ('linux', 'web') or args.wine:
        if os.getenv('HARMONY_DESKTOP_RECOVERY') != '0' or not os.getenv('DISPLAY'):
            parser.error('Run under private Xvfb as shown in README.md')
    if args.platform == 'linux':
        prepare = linux
    elif args.platform == 'web':
        from browser import prepare
    elif args.platform == 'android':
        from android import prepare
    else:
        from windows import prepare
    report = {
        'measured': datetime.now(timezone.utc).isoformat(timespec='seconds'),
        'pairs': PAIRS, 'samples': SAMPLES, 'warmups': 2,
        'ziran': revision(ROOT, ['Makefile', 'src', 'ziran', 'modules/love']),
        'module': revision(ROOT / 'modules/love', ['.']),
    }
    source_hash = sha(SOURCE)
    with tempfile.TemporaryDirectory(prefix='ziran-love-bench-') as folder:
        report.update(measure(Path(folder), prepare, args))
    if sha(SOURCE) != source_hash or revision(ROOT / 'modules/love', ['.']) != report['module']:
        raise ValueError('Benchmark or LÖVE provider changed during measurement')
    errors = 0
    for row in report['workloads']:
        times = []
        for key in ('love', 'zx'):
            attempts = row[key]
            if any('error' in batch for batch in attempts):
                errors += 1
                times.append(next(batch['error'] for batch in attempts if 'error' in batch))
            else:
                times.append(f"{statistics.median(t for batch in attempts for t in batch['ms']):.4f} ms")
        print(f"{row['name']:22} .love {times[0]}  .zx {times[1]}")
    args.output.write_text(json.dumps(report, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    return int(errors > 0)


if __name__ == '__main__':
    sys.exit(main())
