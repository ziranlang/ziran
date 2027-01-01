#!/usr/bin/env python3
"""Check one SDK revision offline without consulting the index or checkout HEADs."""

import argparse
import json
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / 'tools/packages'))
import sdk_modules
INFRA = {'src/compiler': 'ziran-compiler', 'spec/zx-spec': 'zx-spec',
         'zx-runtime': 'zx-runtime', 'zx-runner': 'zx-runner',
         'src/ui': 'ziran-ui', 'src/platform': 'ziran-platform',
         'tools/vscode': 'ziran-vscode', 'website': 'website'}
FRONTENDS = ('c99', 'go', 'java', 'kotlin', 'lua', 'pascalscript', 'python', 'typescript')
BASE = 'https://git.waozi.xyz/ziran/'


def git(root, *args):
    result = subprocess.run(['git', '-C', root, *args], capture_output=True)
    if result.returncode:
        raise ValueError(result.stderr.decode(errors='replace').strip())
    return result.stdout.decode('utf-8', 'surrogateescape')


def tree(root, revision):
    entries = {}
    for record in git(root, 'ls-tree', '-rtz', revision).split('\0'):
        if record:
            header, path = record.split('\t', 1)
            mode, _, oid = header.split()
            entries[path] = mode, oid
    return entries


def unique(pairs):
    result = {}
    for key, value in pairs:
        if key in result:
            raise ValueError(f'duplicate ownership or key: {key}')
        result[key] = value
    return result


def configuration(records):
    sections = {}
    for record in records.split('\0'):
        if not record:
            continue
        key, _, value = record.partition('\n')
        section, _, field = key.rpartition('.')
        if section.startswith('submodule.') and field in ('path', 'url'):
            fields = sections.setdefault(section, {})
            if field in fields:
                raise ValueError(f'duplicate {field} in {section}')
            fields[field] = value
    return unique((fields['path'], fields['url']) for fields in sections.values())


def require_commit(root, path, pin, context):
    mount = root / path
    if (mount.resolve() != mount or not (mount / '.git').exists() or
            subprocess.run(['git', '-C', mount, 'cat-file', '-t', pin],
                           capture_output=True).stdout != b'commit\n'):
        raise ValueError(f'{context}: missing object. Restore the recorded commit in {path} '
                         'using ziran modules install --all and initializing the toolchain submodules')


def audit(root, revision):
    revision = git(root, 'rev-parse', '--verify', '--end-of-options', revision + '^{tree}').strip()
    sdk = tree(root, revision)
    pins = {p: oid for p, (mode, oid) in sdk.items() if mode == '160000'}
    config = configuration(git(root, 'config', '--null', '--blob', revision + ':.gitmodules', '--list'))
    catalog = json.loads(git(root, 'show', revision + ':modules/catalog.json'), object_pairs_hook=unique)
    modules = unique(('modules/' + name, name) for group in catalog.values() for name in group)
    if sdk_modules.LOCK in sdk:
        if any(path.startswith('modules/') for path in config):
            raise ValueError('SDK modules must not be registered in .gitmodules')
        for name, pin in sdk_modules.committed(root, revision).items():
            pins['modules/' + name] = pin
            config['modules/' + name] = BASE + name + '.git'
    # An ordinary SDK directory under modules/ would otherwise evade both
    # the gitlink inventory and the catalog check.
    metadata = {'versions.json', 'README.md', 'catalog.json', 'compatibility.md', 'repositories.md'}
    for path, (mode, _) in sdk.items():
        if path.startswith('modules/') and path.count('/') == 1 and mode != '160000':
            if mode != '100644' or path.split('/')[1] not in metadata:
                raise ValueError(f'{path} owner=SDK pin={revision}: unclassified module path')
    expected = {**INFRA, **modules}
    if 'tests/coverage' in pins:
        expected['tests/coverage'] = 'coverage'
    if 'site/index.html' in sdk:
        del expected['website']
    for mount in ('src/ui', 'src/platform'):
        if sdk.get(mount, ('',))[0] == '040000':
            del expected[mount]
    # Before extraction the SDK owned the runner profiles directly.
    if 'tools/runner/providers.tsx' in sdk:
        del expected['zx-runner']
    # Read nested mounts from the compiler revision selected by this SDK.
    # Older compiler trees contain the sources directly.
    compiler = 'src/compiler'
    trees = {'': sdk}
    if compiler in pins:
        pin = pins[compiler]
        require_commit(root, compiler, pin, f'{compiler} pin={pin}')
        entries = tree(root / compiler, pin)
        trees[compiler] = entries
        nested = {p: oid for p, (mode, oid) in entries.items() if mode == '160000'}
        if nested or '.gitmodules' in entries:
            urls = configuration(git(root / compiler, 'config', '--null', '--blob',
                                     pin + ':.gitmodules', '--list'))
            # The JVM module is a sibling of the compiler on the same Git host.
            if 'shared/jvm' in nested:
                expected[f'{compiler}/shared/jvm'] = 'ziran-compiler-jvm'
                if urls.get('shared/jvm') == '../ziran-compiler-jvm.git':
                    urls['shared/jvm'] = BASE + 'ziran-compiler-jvm.git'
            pins.update({f'{compiler}/{p}': oid for p, oid in nested.items()})
            config.update({f'{compiler}/{p}': url for p, url in urls.items()})
            expected.update({f'{compiler}/frontends/{name}': f'ziran-compiler-{name}'
                             for name in FRONTENDS})
    rows = git(root, 'show', revision + ':modules/repositories.md')
    docs = unique((path, (label, url)) for path, label, url in re.findall(
        r'^\| `([^`]+)` \| \[([^]]+)\]\(([^)]+)\)', rows, re.M))
    # SDK revisions can document the split before advancing their compiler pin.
    if 'shared/jvm/jvm.c' in trees.get(compiler, {}):
        docs.pop(f'{compiler}/shared/jvm', None)
    for path in sorted(pins.keys() | expected.keys() | config.keys() | docs.keys()):
        owner = expected.get(path)
        context = f'{path} owner={owner} pin={pins.get(path)}'
        if not owner or (path in modules and not re.fullmatch(r'[\w.-]+', owner)):
            raise ValueError(f'{context}: unexpected mount or missing catalog key')
        if path not in pins:
            if path in modules and sdk_modules.LOCK in sdk:
                raise ValueError(f'{context}: missing SDK version')
            raise ValueError(f'{context}: missing gitlink')
        if config.get(path) != BASE + owner + '.git':
            raise ValueError(f'{context}: URL mismatch in .gitmodules')
        if docs.get(path) != ('ziran/' + owner, BASE + owner):
            raise ValueError(f'{context}: stale modules/repositories.md entry')
        if path != compiler:
            require_commit(root, path, pins[path], context)
    unique((owner, path) for path, owner in expected.items())

    links = 0
    sources = dict(sdk)
    for mount in ('src/ui', 'src/platform'):
        if mount in pins:
            trees[mount] = tree(root / mount, pins[mount])
            sources.update((mount + '/' + name, entry) for name, entry in trees[mount].items())
    for source, (mode, _) in sources.items():
        if mode != '120000':
            continue
        pending = source.split('/')
        parts = []
        hops = 0
        mount = ''
        while pending:
            part = pending.pop(0)
            context = f'{source} owner={mount or "SDK"} pin={pins.get(mount, revision)}'
            if part in ('', '.'):
                continue
            if part == '..':
                if not parts:
                    raise ValueError(f'{context}: target escapes SDK root')
                parts.pop()
                if mount and len(parts) < len(mount.split('/')):
                    mount = compiler if mount.startswith(compiler + '/') else ''
                continue
            path = '/'.join([*parts, part])
            if path in pins:
                mount = path
                if mount not in trees:
                    trees[mount] = tree(root / mount, pins[mount])
                parts.append(part)
                continue
            relative = path.removeprefix(mount + '/')
            kind, oid = trees[mount].get(relative, ('', ''))
            if kind == '120000':
                target = git(root / mount, 'cat-file', 'blob', oid)
                hops += 1
                if hops > 40:
                    raise ValueError(f'{context}: cycle or too many links at {path}')
                if not target or target.startswith('/'):
                    raise ValueError(f'{context}: invalid absolute or empty target {target!r}')
                pending = target.split('/') + pending
            elif kind == '040000' or (kind in ('100644', '100755') and not pending):
                parts.append(part)
            else:
                raise ValueError(f'{context}: dangling target {path}')
        links += 1
    return len(pins), len(modules), links


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('revision', nargs='?', default='HEAD')
    try:
        counts = audit(ROOT, parser.parse_args().revision)
    except (ValueError, KeyError, OSError, AttributeError, TypeError) as error:
        sys.exit(f'repository layout: {error}')
    print('%d pins, %d catalog modules, %d resolved links' % counts)
