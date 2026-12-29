#!/usr/bin/env python3
"""Exercise the checkout CLI on synthetic fixtures or a read-only external corpus."""

import argparse
from collections import Counter, defaultdict
from contextlib import suppress
import json
import os
from pathlib import Path
import re
import signal
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
LOCATION = re.compile(r'^(.+?):(\d+):(\d+): (.+)$', re.M)


def stop(signum, frame):
    # Unwind the active CLI call even when only the audit receives SIGTERM.
    raise SystemExit(128 + signum)


def cli(*args, env=None):
    return run_group([ROOT / 'ziran', *args], ROOT, env, timeout=120)


def run_group(command, cwd, env, timeout):
    with subprocess.Popen(command, cwd=cwd, env=env, start_new_session=True,
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                          text=True, errors='replace') as process:
        try:
            stdout, stderr = process.communicate(timeout=timeout)
        except BaseException:
            # The checkout launcher may be waiting for a compiler or a build tool.
            # Stop its private group before the next file can start.
            with suppress(ProcessLookupError):
                os.killpg(process.pid, signal.SIGKILL)
            raise
        return subprocess.CompletedProcess(command, process.returncode, stdout, stderr)


def classify(message, hosts):
    if re.match(r'TS\d+:', message):
        return 'typescript-diagnostic'
    if message.startswith('unsupported Pascal Script directive'):
        return 'directive'
    detail = message.removeprefix('Pascal Script: ')
    if detail.startswith('host binding required for '):
        name = detail.split()[-1].casefold()
        return 'host' if not hosts or name in hosts else 'unresolved-member'
    if detail.startswith('expected a begin/end body or an event handler'):
        return 'entry-body'
    if detail.startswith(('cannot open include', 'cannot read include', 'cannot size include')):
        return 'include-io'
    if detail.startswith(('unknown identifier ', 'unknown type ', 'unknown function ')):
        return 'unresolved'
    return 'language'


def compile_one(source, image, hosts, env=None):
    image.unlink(missing_ok=True)
    try:
        result = cli('build', source, '-o', image, env=env)
    except subprocess.TimeoutExpired:
        return 'tool-error', 'timeout'
    if result.returncode == 0:
        if image.is_file() and image.stat().st_size:
            return 'compiled', ''
        return 'tool-error', 'no image'
    diagnostic = result.stderr or result.stdout
    match = LOCATION.search(diagnostic)
    if result.returncode != 1 or not match:
        return 'tool-error', f'exit {result.returncode}: {diagnostic[:300]}'
    return classify(match[4], hosts), match[0]


def fixtures(image):
    env = os.environ.copy()
    env.pop('ZIRAN_PS_BINDINGS', None)
    outputs = {'counters': 'bins=5/7\n', 'schedule': "clock's total=6\n"}
    errors = {
        'directive': ('directive', '1:1: unsupported Pascal Script directive $unregistered_probe'),
        'helper': ('entry-body', '4:1: Pascal Script: expected a begin/end body'),
        'host': ('host', '3:10: Pascal Script: host binding required for actions'),
        'missing': ('include-io', '2:3: cannot open include'),
        'syntax': ('language', '2:15: Pascal Script: expected identifier'),
        'types': ('language', '4:1: Pascal Script: incompatible types'),
        'unknown': ('unresolved', '2:25: Pascal Script: unknown identifier unknowncounter'),
    }
    status, diagnostic = compile_one(HERE / 'events.Script', image, set(), env)
    if status != 'compiled':
        raise SystemExit(f'events: {diagnostic}')
    outputs['host'] = 'signal=7\n'
    for name, expected in outputs.items():
        build_env = dict(env, ZIRAN_PS_BINDINGS=str(HERE / 'sensor.bindings')) if name == 'host' else env
        status, diagnostic = compile_one(HERE / f'{name}.script', image, set(), build_env)
        if status != 'compiled':
            raise SystemExit(f'{name}: {diagnostic}')
        run = cli('run', image)
        if run.returncode or run.stdout != expected:
            raise SystemExit(f'{name}: exit {run.returncode}, {run.stdout!r} {run.stderr}')
    for name, (expected, prefix) in errors.items():
        source = HERE / f'{name}.script'
        status, diagnostic = compile_one(source, image, {'actions'}, env)
        if status != expected or not diagnostic.startswith(f'{source}:{prefix}') or image.exists():
            raise SystemExit(f'{name}: expected {expected} ({prefix}), got {status} {diagnostic}')
    print(f'1 event build, {len(outputs)} compile/run and {len(errors)} diagnostic checks passed')


def inventory(stream):
    rows = {}
    summary = None
    for line in stream:
        if line.startswith('Summary:'):
            summary = re.match(r'Summary: (\d+) entry scripts \((\d+) compile', line)
            continue
        fields = line.strip().split(' | ', 3)
        if len(fields) != 4 or not fields[0].startswith('| ') or fields[1] not in ('yes', 'include'):
            continue
        path, role, result, detail = fields
        path = path[2:]
        if path in rows:
            raise ValueError(f'duplicate inventory row: {path}')
        if role == 'include':
            group = 'helper'
        elif result == 'compiles' and detail.startswith('blank,'):
            group = 'entry-blank'
        elif result in ('compiles', 'rejected'):
            group = 'entry-' + result
        else:
            raise ValueError(f'unrecognized entry result: {result}')
        rows[path] = group
    if not rows:
        raise ValueError('no inventory rows')
    if summary:
        entries = sum(group != 'helper' for group in rows.values())
        accepted = entries - list(rows.values()).count('entry-rejected')
        if (entries, accepted) != tuple(map(int, summary.groups())):
            raise ValueError('inventory rows disagree with summary')
    return rows


def corpus(args, image):
    root = args.root.resolve()
    rows = inventory(args.inventory) if args.inventory else {}
    sources = sorted(p for p in root.rglob('*') if p.suffix.lower() == '.script' and p.is_file())
    if not sources:
        raise ValueError('no scripts found')
    counts = defaultdict(Counter)
    hosts = {name.casefold() for name in args.host}
    failed = False
    for source in sources:
        path = source.relative_to(root).as_posix()
        group = rows.pop(path, 'unlisted' if args.inventory else 'all')
        status, diagnostic = compile_one(source, image, hosts)
        counts[group][status] += 1
        failed |= status == 'tool-error' or (args.strict and status != 'compiled')
        if args.details:
            print(json.dumps(dict(path=path, inventory=group, status=status, diagnostic=diagnostic)))
    print(json.dumps(dict(total=len(sources), comparison=counts, missing=sorted(rows)), sort_keys=True))
    return int(failed or bool(rows))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('root', nargs='?', type=Path, help='compile only, recursively')
    parser.add_argument('--inventory', type=argparse.FileType('r', encoding='utf-8', errors='replace'))
    parser.add_argument('--host', action='append', default=[], help='known namespace (repeatable)')
    parser.add_argument('--details', action='store_true', help='emit local JSON lines before summary')
    parser.add_argument('--strict', action='store_true', help='require every source to build')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='ps-audit-') as directory:
        image = Path(directory) / 'test.zx'
        if args.root:
            try:
                return corpus(args, image)
            except ValueError as error:
                parser.error(str(error))
        if args.inventory or args.host or args.details or args.strict:
            parser.error('corpus options require a root')
        fixtures(image)


if __name__ == '__main__':
    signal.signal(signal.SIGTERM, stop)
    signal.signal(signal.SIGHUP, stop)
    sys.exit(main())
