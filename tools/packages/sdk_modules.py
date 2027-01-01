#!/usr/bin/env python3
"""Install SDK module sources before the compiler itself exists."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
LOCK = 'modules/versions.json'
BASE = 'https://git.waozi.xyz/ziran/'
BOOTSTRAP = 'asm bytes cpp crypto elf host javascript json lua math pcre2 process text time'.split()


def git(folder, *args):
    result = subprocess.run(['git', '-C', folder, *args], capture_output=True, text=True)
    if result.returncode:
        raise ValueError(f'{folder}: {result.stderr.strip() or args[0] + " failed"}')
    return result.stdout.strip()


def unique(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f'duplicate key: {key}')
        result[key] = value
    return result


def parse(text):
    pins = json.loads(text, object_pairs_hook=unique)
    if not isinstance(pins, dict) or not pins:
        raise ValueError(f'invalid {LOCK}')
    for name, commit in pins.items():
        if (not re.fullmatch('[a-z0-9][a-z0-9_-]*', name) or not isinstance(commit, str)
                or not re.fullmatch('[0-9a-f]{40}', commit)):
            raise ValueError(f'invalid SDK pin for {name}')
    return pins


def committed(root, revision='HEAD'):
    """Read one tree, including historical SDK revisions that used gitlinks."""
    links = {}
    lock = None
    for row in git(root, 'ls-tree', revision, '--', 'modules/').splitlines():
        mode, _, oid, path = row.split(None, 3)
        if path == LOCK:
            lock = oid
        elif mode == '160000':
            links[path[8:]] = oid
    if lock is None:
        return links
    if links:
        raise ValueError('SDK contains both module gitlinks and ' + LOCK)
    return parse(git(root, 'cat-file', 'blob', lock))


def save(root, before, pins, *, original=None):
    path = Path(root) / LOCK
    with tempfile.NamedTemporaryFile('w', dir=path.parent, delete=False) as output:
        output.write(original if original is not None else json.dumps(pins, sort_keys=True, indent=2) + '\n')
    try:
        if parse(path.read_text()) != before:
            raise ValueError(f'{LOCK} changed during update')
        os.chmod(output.name, 0o644)
        os.replace(output.name, path)
    finally:
        Path(output.name).unlink(missing_ok=True)


def prepare(path, pin, update, history):
    url = BASE + path.name + '.git'
    if path.is_symlink() or path.parent.is_symlink():
        raise ValueError(f'{path}: symlink in module path')
    path.mkdir(exist_ok=True)
    if not any(path.iterdir()):
        git(path, 'init', '-q', '-b', 'master')
        git(path, 'remote', 'add', 'origin', url)
    if not (path / '.git').exists() or Path(git(path, 'rev-parse', '--show-toplevel')).resolve() != path.resolve():
        raise ValueError(f'{path}: expected a separate Git repository')
    if git(path, 'config', '--get', 'remote.origin.url').removesuffix('.git') != url[:-4]:
        raise ValueError(f'{path}: unexpected origin')
    head = git(path, 'rev-parse', '--revs-only', 'HEAD')
    shallow = git(path, 'rev-parse', '--is-shallow-repository') == 'true'
    available = git(path, 'rev-parse', '--revs-only', pin + '^{commit}') == pin
    fetch = ['fetch', '-q', '--no-recurse-submodules', '--no-tags']
    if history and shallow:
        fetch.append('--unshallow')
    elif not history and (not head or shallow):
        fetch.append('--depth=1')
    if update or (history and (shallow or not available)):
        git(path, *fetch, 'origin', 'refs/heads/master')
        if update:
            pin = git(path, 'rev-parse', 'FETCH_HEAD^{commit}')
    elif not available:
        git(path, *fetch, 'origin', pin)
    manifest = json.loads(git(path, 'show', pin + ':zx-package.json'), object_pairs_hook=unique)
    if manifest.get('name') != 'ziran/' + path.name:
        raise ValueError(f'{path}: wrong package identity at {pin}')
    return head, pin, manifest.get('dependencies', {})


def check_move(path, head, pin):
    if git(path, 'rev-parse', '--revs-only', 'HEAD') != head or git(path, 'status', '--porcelain'):
        raise ValueError(f'{path}: checkout changed or has local changes')
    if head:
        branch = git(path, 'rev-parse', '--abbrev-ref', 'HEAD')
        if branch == 'master':
            git(path, 'merge-base', '--is-ancestor', head, pin)
            return 'master'
        if branch != 'HEAD' or git(path, 'config', '--get', 'ziran.installed') != head:
            raise ValueError(f'{path}: refusing to move a developer checkout')
    return 'detached'


def install(root, names, update=False, history=False, candidate=None):
    pins = parse((root / LOCK).read_text())
    catalog = json.loads((root / 'modules/catalog.json').read_text(), object_pairs_hook=unique)
    known = unique((key, group) for group, entries in catalog.items() for key in entries)
    if pins.keys() != known.keys():
        raise ValueError(f'{LOCK} disagrees with catalog: {sorted(pins.keys() ^ known.keys())}')
    pending = set(pins if names is None else names)
    if pending - pins.keys():
        raise ValueError(f'unknown modules: {sorted(pending - pins.keys())}')

    def resolve(name):
        return prepare(root / 'modules' / name, pins[name], update, history)

    selected = {}
    with ThreadPoolExecutor(max_workers=3) as pool:
        while pending:
            batch = sorted(pending - {candidate})
            pending.clear()
            for name, entry in zip(batch, pool.map(resolve, batch)):
                selected[name] = entry
                if names is None and len(selected) % 10 == 0:
                    print(f'Checked {len(selected)}/{len(pins)} SDK modules', file=sys.stderr, flush=True)
                for package in entry[2]:
                    if not package.startswith('ziran/') or package[6:] not in pins:
                        raise ValueError(f'{name}: unknown dependency {package}')
                    pending.add(package[6:])
            pending.difference_update(selected)
    result = {**pins, **{name: item[1] for name, item in selected.items()}}
    moves = {}
    for name, (head, pin, dependencies) in selected.items():
        for package, expected in dependencies.items():
            if result[package[6:]] != expected:
                raise ValueError(f'{name} needs {package} at {expected}, got {result[package[6:]]}')
        if pin != head:
            moves[name] = check_move(root / 'modules' / name, head, pin)
    for name, mode in moves.items():
        path = root / 'modules' / name
        head, pin, _ = selected[name]
        if check_move(path, head, pin) != mode:
            raise ValueError(f'{path}: branch changed during install')
        if mode == 'master':
            git(path, 'merge', '-q', '--ff-only', pin)
        else:
            git(path, 'checkout', '-q', '--detach', pin)
            git(path, 'config', 'ziran.installed', pin)
    if result != pins:
        save(root, pins, result)
    changes = sum(result[name] != pins[name] for name in pins)
    print(f'{len(selected)} SDK modules ready, {len(moves)} checkouts changed, {changes} versions updated')
    return selected


def main(argv):
    parser = argparse.ArgumentParser(prog='ziran modules', description=__doc__)
    commands = parser.add_subparsers(required=True, dest='command')
    restore = commands.add_parser('install', help='restore the SDK toolchain and requested modules')
    restore.add_argument('names', nargs='*')
    restore.add_argument('--all', action='store_true', help='include all optional modules')
    restore.add_argument('--history', action='store_true', help='fetch history for package publication')
    commands.add_parser('update', help='resolve all modules from master and record their commits')
    args = parser.parse_args(argv)
    if args.command == 'update':
        install(ROOT, None, update=True)
    else:
        if args.all and args.names:
            parser.error('choose --all or specific names')
        install(ROOT, None if args.all else BOOTSTRAP + args.names, history=args.history)


if __name__ == '__main__':
    try:
        main(sys.argv[2:] if sys.argv[1:2] == ['modules'] else sys.argv[1:])
    except (ValueError, OSError) as error:
        sys.exit(f'ziran modules: {error}')
