#!/usr/bin/env python3
"""Run the SDK checks for the changed compiler repositories."""
import argparse
import os
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
COMPILER = ROOT / 'src/compiler'
sys.path.insert(0, str(COMPILER / 'tools'))
sys.path.insert(0, str(COMPILER / 'tests'))
from test_scope import FRONTENDS, affected, changes, git
from frontend_package import load_package, verify_package


def select(base=None, head=None):
    if base:
        paths = changes(ROOT, base, head)
    else:
        paths = changes(ROOT, 'HEAD')
        if paths:
            base = 'HEAD'
        else:
            base, head = 'HEAD^', 'HEAD'
            paths = changes(ROOT, base, head)
    code = {p for p in paths if p not in {'README.md', 'CHANGELOG.md'}
            and not (p.startswith('docs/') and p.endswith('.md'))}
    if code != {'src/compiler'}:
        return None
    previous = git(ROOT, 'rev-parse', f'{base}:src/compiler')
    current = git(ROOT, 'rev-parse', f'{head}:src/compiler') if head else None
    return affected(changes(COMPILER, previous, current))


def regressions(name):
    folder = COMPILER / 'frontends' / name / 'tests/sdk'
    if folder.is_dir():
        for test in (folder / 'suite.txt').read_text().splitlines():
            print(f'Checking {name} {test}', flush=True)
            subprocess.run([sys.executable, '-B', folder / test], cwd=ROOT, check=True)


def check(names):
    subprocess.run(['make', '-s', 'build/ziran-compile', 'build/ziran-run', 'build/zx-core'],
                   cwd=ROOT, check=True)
    subprocess.run(['make', '-s', '-C', 'spec/zx-spec', 'build/zx01-check'], cwd=ROOT, check=True)
    for name in names:
        print(f'Checking {name} fixtures', flush=True)
        with tempfile.TemporaryDirectory(prefix=f'check-{name}-') as output:
            result = verify_package(load_package(name), ROOT / 'build/ziran-compile',
                                    ROOT / 'build/ziran-run', ROOT / 'spec/zx-spec/build/zx01-check',
                                    Path(output), dict(os.environ, ZIRAN_ROOT=str(ROOT)))
            print(f'{name} passed {len(result)} fixture checks', flush=True)
        subprocess.run([sys.executable, '-B', 'tests/compiler/languages.py', '--frontend', name],
                       cwd=ROOT, check=True)
        regressions(name)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    choice = parser.add_mutually_exclusive_group()
    choice.add_argument('--base', help='compare this SDK commit to HEAD')
    choice.add_argument('--frontend', action='append', choices=FRONTENDS)
    choice.add_argument('--regressions', action='store_true', help='all SDK regression scripts')
    parser.add_argument('--list', action='store_true')
    args = parser.parse_args()
    if args.regressions and args.list:
        parser.error('--list needs a change range or a frontend')
    if not args.list and not args.regressions:
        subprocess.run([sys.executable, '-B', 'src/compiler/tools/language_registry.py'],
                       cwd=ROOT, check=True)
        comparison = ROOT / 'tests/benchmarks/platform-runners/compiler-comparison'
        subprocess.run([sys.executable, '-B', comparison / 'frontend_links.py'], cwd=ROOT, check=True)
    if args.regressions:
        for name in FRONTENDS:
            regressions(name)
        return
    names = sorted(set(args.frontend)) if args.frontend else select(args.base, 'HEAD' if args.base else None)
    if args.list:
        print(' '.join(names or ['all']))
    elif names:
        check(names)
    else:
        subprocess.run(['npm', 'run', 'check:all'], cwd=ROOT, check=True)


if __name__ == '__main__':
    main()
