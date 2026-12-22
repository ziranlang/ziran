#!/usr/bin/env python3
"""Record which functions a web build compiles ahead of time.

Runs a program once, with you using it as people will, and writes the functions
that did most of the work to compiled-functions.txt beside its ziran.toml.
With --package it writes the functions of that package into the package instead."""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
NAME = 'compiled-functions.txt'
HEADER = '# ziran-compiled-functions-v1'
SCHEME = 'package://'


def project_folder(entry):
    for folder in entry.parents:
        if (folder / 'ziran.toml').is_file() or (folder / '.git').exists():
            return folder
    return entry.parent


def record(entry, arguments):
    """Each function's module, name and share of the work of one run."""
    compiler = ROOT / 'build/ziran-compile'
    with tempfile.TemporaryDirectory(prefix='zx-functions-') as directory:
        image, counts = Path(directory, 'app.zx'), Path(directory, 'counts.tsv')
        subprocess.run([compiler, 'build', entry, '-o', image], check=True,
                       stdout=subprocess.DEVNULL)
        details = json.loads(subprocess.run([compiler, 'inspect', image, '--details'],
                                            check=True, capture_output=True, text=True).stdout)
        subprocess.run([ROOT / 'ziran', 'run', entry, '--', *arguments], check=True,
                       env=dict(os.environ, ZIRAN_EXECUTION_PROFILE=str(counts)))
        rows = [line.split('\t') for line in counts.read_text().splitlines()[1:]]
    functions, work = details['functionTable'], {}
    for number, interpreted, compiled in rows:
        if number == 'loaded':
            continue
        function = functions[int(number)]
        key = details['modules'][function['module']]['id'], function['name']
        calls = int(interpreted) + int(compiled)
        work[key] = work.get(key, 0) + calls * function['instructions']
    return work, details['modules'][details['entry']]['id']


def chosen(work, share):
    """The functions that together did SHARE percent of the work."""
    left = sum(work.values()) * share / 100
    for key in sorted(work, key=lambda key: (-work[key], key)):
        if left <= 0:
            return
        left -= work[key]
        yield key


def names(file, name):
    """Whether FILE spells the last word of NAME."""
    word = re.search(r'[\w$]*$', name)[0]
    if not word or not file.is_file():
        return False
    return bool(re.search(rf'(?<![\w$]){re.escape(word)}(?![\w$])',
                          file.read_text(errors='replace')))


def owner(folder, path, name):
    """The linker keeps a shared header's helper under the file it met first."""
    if names(folder / path, name):
        return path
    return next((file.name for file in sorted(folder.glob('*.[ch]')) if names(file, name)), path)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('entry', type=Path, help='the program to run')
    parser.add_argument('--package', nargs=2, metavar=('NAME', 'FOLDER'),
                        help='write the list of this package, such as ziran/lua modules/lua')
    parser.add_argument('--add', action='store_true', help='keep what the file lists already')
    parser.add_argument('--share', type=float, default=99, metavar='PERCENT',
                        help='how much of the work the functions cover (default: 99)')
    parser.add_argument('arguments', nargs='*', help='arguments of the program, after --')
    options = parser.parse_args()
    entry = options.entry.resolve(strict=True)
    work, entry_id = record(entry, options.arguments)
    folder = Path(options.package[1]).resolve(strict=True) if options.package \
        else project_folder(entry)
    prefix = f'{SCHEME}{options.package[0]}/' if options.package else None
    rows = set()
    for module, name in chosen(work, options.share):
        if prefix:
            path = module.removeprefix(prefix) if module.startswith(prefix) else None
        elif module == entry_id:
            path = entry.relative_to(folder).as_posix()
        elif module.startswith(SCHEME):
            path = None
        else:
            file = Path(os.path.normpath(entry.parent / module))
            path = file.relative_to(folder).as_posix() if file.is_relative_to(folder) else None
        if path and prefix:
            path = owner(folder, path, name)
        if path and not set('\t\r\n') & set(name):
            rows.add(f'{path}\t{name}')
    target = folder / NAME
    if options.add and target.exists():
        rows |= {row for row in target.read_text().splitlines() if row and row[0] != '#'}
    if not rows:
        sys.exit(f'No function of {folder} did enough work in this run')
    target.write_text('\n'.join([HEADER, '# Written by tools/compiled-functions.py', *sorted(rows), '']))
    print(f'{target}: {len(rows)} functions')


if __name__ == '__main__':
    main()
