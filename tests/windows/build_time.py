#!/usr/bin/env python3
"""Measure what a second Windows build of the same app does again.

Builds a project three times: first, unchanged, and after changing a text.
Then it repeats the recorded GCC call source by source, to show what the C sources of
Ziran, the link and a check of all inputs cost on their own."""

import argparse
import concurrent.futures
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
WINE = os.name != 'nt'


def windows(value):
    text = Path(value).resolve().as_posix()
    return 'Z:' + text if WINE else text


def local(text):
    return Path(text.removeprefix('Z:') if WINE else text)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--cc', required=True)
    parser.add_argument('--clang', required=True)
    parser.add_argument('--project', type=Path, default=ROOT / 'examples/windows-app',
                        help='a folder with main.tsx, which has the text "Click me"')
    options = parser.parse_args()
    cc, clang = (shutil.which(tool) or tool for tool in (options.cc, options.clang))
    with tempfile.TemporaryDirectory(prefix='ziran-time-', ignore_cleanup_errors=True) as folder:
        measure(Path(folder), options.project, windows(cc), windows(clang))


def measure(work, project, cc, clang):
    env = dict(os.environ, ZIRAN_ROOT=windows(ROOT), BUILD_DIR=windows(ROOT / 'build'),
               XDG_CACHE_HOME=windows(work / 'cache'), TIME_GCC=cc, TIME_CLANG=clang)

    def run(program, *arguments, cwd=work, **more):
        with open(work / 'output.txt', 'wb') as output:
            start = time.perf_counter()
            code = subprocess.run([*(['wine'] if WINE else []), str(program), *arguments],
                                  cwd=cwd, env=env | more, stdout=output,
                                  stderr=subprocess.STDOUT, timeout=900).returncode
            seconds = time.perf_counter() - start
        if code:
            raise SystemExit((work / 'output.txt').read_text('utf-8', 'replace')[-3000:])
        return seconds

    for name in ('time-gcc', 'time-clang'):
        run(cc, '-std=gnu11', '-O2', '-Wall', '-municode', '-o',
            windows(work / f'{name}.exe'), windows(ROOT / 'tests/windows/build_time.c'))
    app = work / 'app'
    app.mkdir()
    for name in ('main.tsx', 'ziran.toml'):
        shutil.copy(project / name, app)

    print(f'{os.cpu_count()} processors\n\nseconds             all  Ziran  Clang    GCC')
    logs = []
    for title in ('first build', 'unchanged', 'one text changed'):
        if title == 'one text changed':
            source = (app / 'main.tsx').read_text('utf-8')
            assert 'Click me' in source
            (app / 'main.tsx').write_text(source.replace('Click me', 'Press me'), 'utf-8')
        log = work / title.replace(' ', '-')
        log.mkdir()
        total = run(windows(ROOT / 'build/ziran-compile.exe'), 'build', '.', '--target',
                    'windows', cwd=app, TIME_FOLDER=windows(log),
                    ZIRAN_WINDOWS_CC=windows(work / 'time-gcc.exe'),
                    ZIRAN_CLANG=windows(work / 'time-clang.exe'))
        calls = {tool: (log / f'{tool}.txt').read_text('utf-8-sig').splitlines()
                 for tool in ('clang', 'gcc')}
        llvm, native = (float(calls[tool][0]) for tool in ('clang', 'gcc'))
        print(f'{title:17}{total:6.1f} {total - llvm - native:6.1f} {llvm:6.1f} {native:6.1f}')
        logs.append((log, calls['gcc'][1:]))

    # What GCC gets: only the object of the app and the services header come from the app.
    def inputs(log, arguments):
        """The arguments without the folder of this build, and its files by content."""
        kept = {file.name for file in log.iterdir()}
        return [Path(a).name if Path(a).name in kept or a.endswith('app.exe') else a
                for a in arguments], {file.name: hashlib.sha256(file.read_bytes()).hexdigest()
                                      for file in log.iterdir() if file.suffix != '.txt'}

    first, second, changed = (inputs(*log) for log in logs)
    print('\nGCC gets the same arguments: unchanged', first[0] == second[0],
          '- text changed', first[0] == changed[0])
    for name in sorted(first[1]):
        print(f'  {name}: unchanged app', 'same' if first[1][name] == second[1][name] else
              'different', '- text changed', 'same' if first[1][name] == changed[1][name]
              else 'different')

    log, arguments = logs[0]
    saved = {file.name for file in log.iterdir()}
    arguments = [windows(log / Path(a).name) if Path(a).name in saved else a
                 for a in arguments]
    out = arguments.index('-o')
    del arguments[out:out + 2]
    sources = [a for a in arguments if a.endswith('.c')]
    objects = [a for a in arguments if a.endswith('.o')]
    flags, link = [], []
    rest = iter(a for a in arguments if a not in sources and a not in objects)
    for a in rest:
        only_link = a.startswith(('-l', '-L', '-Wl,', '-static', '-mwindows'))
        kept = link if only_link else flags
        kept.append(a)
        if a in ('-L', '-l', '-I', '-iquote', '-include'):
            kept.append(next(rest))

    def compile_source(item, folder, preprocess=False):
        number, source = item
        target = windows(folder / f'{number}.o')
        what = ['-E'] if preprocess else ['-MD', '-MF', f'{target}.d', '-c']
        command = [*(['wine'] if WINE else []), cc, *flags, *what, source, '-o', target]
        start = time.perf_counter()
        result = subprocess.run(command, cwd=work, env=env, stdout=subprocess.DEVNULL,
                                stderr=subprocess.PIPE, timeout=900)
        if result.returncode:
            raise SystemExit(result.stderr.decode('utf-8', 'replace')[-3000:])
        return time.perf_counter() - start, source

    def all_at_once(name, preprocess):
        folder = work / name
        folder.mkdir()
        start = time.perf_counter()
        with concurrent.futures.ThreadPoolExecutor(os.cpu_count()) as pool:
            list(pool.map(lambda item: compile_source(item, folder, preprocess),
                          enumerate(sources)))
        return time.perf_counter() - start

    alone = work / 'alone'
    alone.mkdir()
    times = [compile_source(item, alone) for item in enumerate(sources)]
    parallel = all_at_once('together', False)
    preprocessed = all_at_once('preprocessed', True)
    linked = run(cc, *flags, *objects, *(windows(alone / f'{i}.o') for i in range(len(sources))),
                 *link, '-o', windows(work / 'linked.exe'))

    # A cache must know that nothing changed. Read every source and header once.
    names = set()
    for file in alone.glob('*.d'):
        text = file.read_text('utf-8', 'replace').replace('\\\n', ' ').replace('\\ ', '\0')
        names.update(name.replace('\0', ' ') for name in text.split(': ', 1)[1].split())
    start = time.perf_counter()
    size = 0
    for name in names:
        data = local(name).read_bytes()
        hashlib.sha256(data).digest()
        size += len(data)
    check = time.perf_counter() - start

    total = sum(seconds for seconds, _ in times)
    print(f'\nThe GCC call in parts ({len(sources)} C sources)')
    print(f'  all sources, one after another  {total:6.1f} s')
    print(f'  all sources, {os.cpu_count()} at a time         {parallel:6.1f} s')
    print(f'  only preprocessing, {os.cpu_count()} at a time  {preprocessed:6.1f} s')
    print(f'  only the link                   {linked:6.1f} s')
    print(f'  reading and hashing {len(names)} files, {size / 1e6:.1f} MB  {check:6.2f} s')
    print(f'  objects on disk                 '
          f'{sum(f.stat().st_size for f in alone.glob("*.o")) / 1e6:6.1f} MB')
    print('  slowest sources:')
    for seconds, source in sorted(times, reverse=True)[:8]:
        print(f'    {seconds:5.1f} s  {source.rpartition("/src/")[2] or source}')


if __name__ == '__main__':
    main()
