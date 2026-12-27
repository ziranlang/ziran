"""Capture SDK and fixture bytes around an individual benchmark page run."""
import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path
import platform
import shutil
import subprocess
import tomllib

ROOT = Path(__file__).resolve().parents[2]
COMMON = ('src', 'zx-runtime/src', 'zx-runtime/modules', 'zx-runner/src', 'zx-runtime/portable.mk',
          'zx-runner/desktop.mk', 'Makefile', 'ziran', 'tools/compiler-cache.py',
          'tools/runner', 'tools/private-display', 'tools/native-env', 'tools/web', 'package.json',
          'package-lock.json', 'tests/benchmarks/lib', 'tests/benchmarks/page_inputs.py')
MODULES = ('bytes', 'crypto', 'host', 'javascript', 'json', 'math', 'pcre2', 'text', 'time')
EXTRA = {
    'cui': ('modules/cui',),
    'love': ('modules/love', 'modules/lua', 'modules/audio', 'modules/files', 'modules/zip'),
    'wasm4': ('modules/wasm4',),
    'mui': ('modules/mui', 'modules/react', 'modules/ui', 'examples/material-gallery'),
    'react-native': ('modules/react', 'modules/ui', 'android'),
    'zx01': ('tests/benchmarks/zx01/uxn', 'tests/benchmarks/zx01/comparison'),
    'gui': ('modules/react', 'modules/ui', 'modules/mui', 'examples/counter',
            'examples/account-forms', 'examples/mui', '../waozi/diary', '../waozi/practice',
            '../waozi/breeze'),
    'shovey': ('modules/love', 'modules/lua', 'modules/audio', 'modules/files', 'modules/zip',
               'tests/benchmarks/applications/shovey', '../waozi/shovey'),
    'cleverwasm': (),
}
SKIP = {'.git', '.gitea', '.github', 'node_modules', 'build', '__pycache__', '.gradle', '.deps'}


def digest(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def files(path):
    if path.is_file():
        yield path
        return
    if not path.is_dir():
        raise FileNotFoundError(path)
    skip = SKIP
    if path.parent.name == 'waozi':
        skip = skip | {'backup', 'benchmarks', 'design', 'docs', 'output', 'release', 'site', 'tests', 'work'}
    for folder, children, names in os.walk(path, onerror=raise_error):
        directory = Path(folder)
        children[:] = [d for d in children if d not in skip]
        # Local deployment metadata is independent of the application build.
        if path.parent.name == 'waozi' and directory == path / '.wrangler':
            children[:] = [d for d in children if d not in {'cache', 'tmp'}]
        for name in names:
            if name not in SKIP and not name.endswith(('.md', '.pyc')):
                yield directory / name


def raise_error(error):
    raise error


def linked_inputs(project, root=ROOT):
    links = root / project / 'ziran.local.toml'
    if not links.is_file():
        return
    for key, location in tomllib.loads(links.read_text()).get('links', {}).items():
        namespace, name = key.split('/', 1)
        if namespace not in ('waozi', 'ziran') or not name or '/' in name or name in ('.', '..'):
            raise ValueError('Unexpected linked package: ' + key)
        expected = ('modules/' if namespace == 'ziran' else '../waozi/') + name
        if (links.parent / location).resolve(strict=True) != (root / expected).resolve(strict=True):
            raise ValueError('Link outside the canonical checkout: ' + key)
        yield expected


def windows_inputs():
    if os.name != 'nt':
        raise ValueError('Native Windows capture requires a Windows host')
    tools = {'ziran-compile.exe': ROOT / 'build/ziran-compile.exe'}
    for key in ('ZIRAN_WINDOWS_CC', 'ZIRAN_WINDOWS_PKG_CONFIG'):
        tool = shutil.which(os.environ[key]) if os.environ.get(key) else None
        if not tool:
            raise ValueError(f'Set {key} to the executable used by the Windows build')
        tools[key] = Path(tool)
    return {'toolchain/' + key: digest(path) for key, path in tools.items()}


def snapshot(suite, target):
    roots = [*COMMON, *EXTRA[suite], *('modules/' + name for name in MODULES)]
    if suite not in ('zx01', 'shovey'):
        roots.append('tests/benchmarks/' + suite)
    if suite == 'gui':
        for project in EXTRA[suite]:
            if project.startswith('../waozi/'):
                roots.extend(linked_inputs(project))
    tools = {}
    if suite == 'love':
        if target == 'android':
            roots.append('android')
        elif target == 'wine':
            roots.extend(('../waozi/shovey/scripts/windows.py',
                          '../waozi/shovey/packaging/windows/compiler.json',
                          '../waozi/shovey/packaging/windows/dependencies.json'))
        elif target == 'windows':
            tools = windows_inputs()
        elif target not in ('linux', 'web'):
            raise ValueError('Specify a LÖVE target: linux, android, web, windows or wine')
    elif target:
        raise ValueError('Only LÖVE needs an explicit target')
    paths = {p for root in set(roots) for p in files(ROOT / root)}
    hashes = {str(p.relative_to(ROOT)): digest(p) for p in sorted(paths)}
    hashes.update(tools)
    revisions = {name: subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=ROOT / name,
                                               text=True).strip()
                 for name in ('.', 'src/compiler', 'zx-runtime', 'zx-runner')}
    return dict(suite=suite, target=target, utc=datetime.now(timezone.utc).isoformat(),
                host=platform.node(), load=None if os.name == 'nt' else os.getloadavg(),
                revisions=revisions, files=hashes)


def changes(before, after):
    for key in ('suite', 'target', 'host'):
        if before[key] != after[key]:
            raise ValueError('Incompatible snapshots: ' + key)
    left, right = before['files'], after['files']
    if not left or not right:
        raise ValueError('Empty source manifest')
    return sorted(name for name in left.keys() | right.keys() if left.get(name) != right.get(name))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('suite', choices=EXTRA)
    parser.add_argument('--target')
    parser.add_argument('--output', required=True, type=Path)
    parser.add_argument('--before', type=Path)
    args = parser.parse_args()
    result = snapshot(args.suite, args.target)
    if args.before:
        result['changed'] = changes(json.loads(args.before.read_bytes()), result)
    with args.output.open('x') as output:
        json.dump(result, output, indent=2)
        output.write('\n')
    print(args.suite, len(result['files']), 'inputs', digest(args.output))
    if result.get('changed'):
        raise SystemExit('Capture rejected. Changed inputs: ' + ', '.join(result['changed'][:30]))


if __name__ == '__main__':
    main()
