#!/usr/bin/env python3
"""Check the finished image reader that web builds use without Emscripten.

It must match its recorded sources. A changed source or a damaged file must
stop a build or, with Emscripten, give a rebuilt reader; never an old one. Where
Emscripten is available, the reader is rebuilt and must answer the same."""

import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
WEB = Path('tools/web')
FLAGS = WEB / 'reader.flags'
NO_EMSCRIPTEN = {'EMCC': '/missing/emcc'}
# Programs for the finished engines. None may need Emscripten while those are current.
# On master a changed engine source outdates them until the next release, and then a
# program that needs an engine has to say so (docs/distribution.md).
STALE = 'The finished web engines were made before'
PROGRAMS = {
    'script.ts': 'export const list = [1, 2].map((n) => n * 2);\ndocument.title = list.join();\n',
    'index.html': '<!doctype html><title>page</title>'
                  '<script type="module">console.log(Math.max(4, 3));</script>\n',
    'program.py': 'print("python", 6 * 7)\n',
    'program.c': '#include <stdio.h>\nint main(void) { puts("c"); return 0; }\n',
}
# Lua uses the full engine, so its build must name what it lacks.
ENGINE = 'local t = {1} print(#t)\n'


def run(*command, root=ROOT, **environment):
    return subprocess.run([str(part) for part in command], cwd=root, text=True, timeout=300,
                          env={**os.environ, 'ZIRAN_ROOT': str(root), **environment},
                          stdout=subprocess.PIPE, stderr=subprocess.PIPE)


def passed(result):
    assert result.returncode == 0, result.stderr or result.stdout
    return result.stdout.strip()


def checkout(directory):
    """This checkout through links, with its own copies of the reader's files."""
    root = directory / 'checkout'
    (root / WEB).mkdir(parents=True)
    for entry in ROOT.iterdir():
        if entry.name != 'tools':
            (root / entry.name).symlink_to(entry)
    for entry in (ROOT / 'tools').iterdir():
        if entry.name != 'web':
            (root / 'tools' / entry.name).symlink_to(entry)
    for entry in (ROOT / WEB).iterdir():
        if entry.is_file():
            shutil.copy(entry, root / WEB / entry.name)
    return root


def refuses(directory):
    """A reader that does not match its record is refused, with the reason."""
    root = checkout(directory)
    tool = ('node', root / WEB / 'reader.mjs')
    build = {'BUILD_DIR': str(directory / 'refused')}
    shipped = root / WEB / 'zx-reader.wasm'
    assert passed(run(*tool, root=root, **NO_EMSCRIPTEN, **build)) == str(shipped)
    whole = shipped.read_bytes()
    record = root / WEB / 'zx-reader.json'
    recorded = record.read_text(encoding='utf-8')
    flags = (root / FLAGS).read_text(encoding='utf-8')
    for name, change, reason in (
            ('damaged', lambda: shipped.write_bytes(whole[:-1]), 'is damaged'),
            ('empty', lambda: shipped.write_bytes(b''), 'is damaged'),
            ('no record', lambda: record.write_text('{'), 'record is damaged'),
            ('changed source', lambda: (root / FLAGS).write_text(flags + '-g0\n'),
             f'before {FLAGS} changed')):
        change()
        stopped = run(*tool, root=root, **NO_EMSCRIPTEN, **build)
        assert stopped.returncode and not stopped.stdout, f'{name}: {stopped.stdout}'
        assert reason in stopped.stderr and 'Emscripten' in stopped.stderr, stopped.stderr
        shipped.write_bytes(whole)
        record.write_text(recorded, encoding='utf-8')
    return root, tool


def rebuilds(directory, root, tool):
    """The changed source of the last case gives a new reader with Emscripten."""
    folder = directory / 'rebuilt'
    file = passed(run(*tool, root=root, BUILD_DIR=str(folder)))
    assert file == str(folder / 'zx-reader.wasm') and (folder / 'zx-reader.wasm').stat().st_size
    # make must never take a file that another build is still writing for finished.
    folder = directory / 'together'
    folder.mkdir()
    file = folder / 'zx-reader.wasm'
    command = ['make', '-s', f'BUILD_DIR={folder}', str(file)]
    first = subprocess.Popen(command, cwd=ROOT, stderr=subprocess.DEVNULL)
    while not file.exists() and first.poll() is None:
        time.sleep(0.002)
    assert subprocess.run(command, cwd=ROOT, stderr=subprocess.DEVNULL).returncode == 0
    seen = file.read_bytes()
    assert first.wait() == 0 and seen == file.read_bytes(), 'an unfinished reader was used'


def without_emscripten(directory):
    """How many programs build with the finished files alone."""
    current = not run(sys.executable, 'scripts/check_web_engines.py').returncode
    built = 0
    compiler = os.environ.get('ZIRAN_COMPILER', ROOT / 'build/ziran-compile')
    environment = {**NO_EMSCRIPTEN, 'BUILD_DIR': str(directory / 'without')}
    for name, text in PROGRAMS.items():
        source = directory / name.split('.')[1] / name
        source.parent.mkdir()
        source.write_text(text, encoding='utf-8')
        result = run(compiler, 'build', source, '--target', 'web', '-o',
                     source.parent / 'web/index', **environment)
        if current or STALE not in result.stderr:
            passed(result)
            built += 1
    source = directory / 'program.lua'
    source.write_text(ENGINE, encoding='utf-8')
    stopped = run(compiler, 'build', source, '--target', 'web', '-o', directory / 'lua/index',
                  ZIRAN_WEB_ENGINE='build', **environment)
    assert stopped.returncode and 'full ZX engine' in stopped.stderr, stopped.stderr
    return built


def main():
    checked = passed(run('node', WEB / 'reader.mjs', '--check')).splitlines()[-1]
    rebuilt = Path(checked) if checked.endswith('.wasm') else None
    images = sorted((ROOT / 'spec/zx-spec/examples').rglob('*.zx'))
    assert len(images) > 5
    answers = [passed(run('node', '--experimental-transform-types', '--no-warnings',
                          ROOT / 'tests/zx-image/shipped_reader.mjs', reader, *images))
               for reader in (ROOT / WEB / 'zx-reader.wasm', rebuilt) if reader]
    assert len(set(answers)) == 1, f'the shipped reader answers differently: {answers}'
    _, graphs, errors, operations = answers[0].split()
    assert int(graphs) >= len(images) and int(errors) and int(operations), answers[0]
    with tempfile.TemporaryDirectory() as scratch:
        directory = Path(scratch)
        root, tool = refuses(directory)
        if rebuilt:
            rebuilds(directory, root, tool)
        built = without_emscripten(directory)
    print(f'PASS shipped image reader: {graphs} graphs, {errors} errors and {operations} '
          f'numeric operations{" match a rebuilt one" if rebuilt else ""}; '
          f'{built} of {len(PROGRAMS)} web builds without Emscripten'
          f'{"" if built == len(PROGRAMS) else "; the rest wait for the next published engines"}')


if __name__ == '__main__':
    sys.exit(main())
