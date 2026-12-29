#!/usr/bin/env python3
"""A program carries PCRE2 only when something in it needs patterns.

With --web it checks the engines of two web pages, which needs Emscripten, and
otherwise native programs."""
import os
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MESSAGE = 'built without text patterns'
WAITING = 'awaitables are not available in this runner'
PROGRAMS = {
    # name: (file, source, output, whether the program carries PCRE2)
    'console': ('main.js', 'console.log("plain");\n', 'plain\n', False),
    'own pattern': ('main.js', 'console.log("a1b22".replace(new RegExp("[0-9]+", "g"), "-"));\n',
                    'a-b-\n', True),
    # Only the package's C module names a pattern.
    'pattern in a package': ('main.py', 'import re\nprint(re.sub("a+", "b", "caat"))\n', 'cbt\n', True),
    'opens installed applications': (
        'main.ts', 'import { service } from "ziran";\nconst apps = service("apps");\n'
        'console.log(typeof apps);\n', 'function\n', True),
    'opens embedded applications': (
        'main.ts', 'import { openEmbedded } from "ziran/embedded-app/embedded";\n'
        'console.log(typeof openEmbedded);\n', 'function\n', True),
}


def run(*command, **options):
    result = subprocess.run([str(part) for part in command], cwd=ROOT, capture_output=True, text=True,
                            env={**os.environ, 'ZIRAN_ROOT': str(ROOT)}, **options)
    return result


def web():
    with tempfile.TemporaryDirectory(prefix='ziran-patterns-') as work:
        for name, text, patterns in (('plain', '"a1b"', False),
                                     ('pattern', '"a1b".replace(/[0-9]/, "-")', True)):
            source, page = Path(work) / f'{name}.tsx', Path(work) / f'{name}-page'
            source.write_text(f'export default <window w={{100}} h={{100}}><p>{{{text}}}</p></window>;\n')
            built = run(ROOT / 'build/ziran-compile', 'build', source, '--target', 'web', '-o', page)
            assert built.returncode == 0, (name, built.stderr[-2000:])
            engine = page.with_suffix('.wasm').read_bytes()
            assert (MESSAGE.encode() not in engine) == patterns, name
            print(f'PASS {name} in a web page: {len(engine)} bytes')
        # The images that these open can need patterns and waiting.
        for name in 'console', 'opens installed applications', 'opens embedded applications':
            file, text, _, everything = PROGRAMS[name]
            page = Path(work) / name.replace(' ', '-')
            (Path(work) / file).write_text(text)
            built = run(ROOT / 'build/ziran-compile', 'build', Path(work) / file, '--target', 'web',
                        '-o', page)
            assert built.returncode == 0, (name, built.stderr[-2000:])
            engine = page.with_suffix('.wasm').read_bytes()
            missing = [text.encode() in engine for text in (MESSAGE, WAITING)]
            assert missing == [not everything] * 2, (name, missing)
            print(f'PASS {name} in a web page: {len(engine)} bytes')


def main():
    if sys.argv[1:] == ['--web']:
        return web()
    compiler = ROOT / 'build/ziran-compile'
    with tempfile.TemporaryDirectory(prefix='ziran-patterns-') as work:
        work = Path(work)
        for name, (file, source, output, patterns) in PROGRAMS.items():
            (work / file).write_text(source)
            program = work / name.replace(' ', '-')
            built = run(compiler, 'build', work / file, '--target', 'native', '-o', program)
            assert built.returncode == 0, (name, built.stderr[-2000:])
            ran = run(program)
            assert (ran.returncode, ran.stdout) == (0, output), (name, ran.stdout, ran.stderr)
            assert (MESSAGE.encode() not in program.read_bytes()) == patterns, name
            print(f'PASS {name}: {program.stat().st_size} bytes')
        # An image with patterns in a host without them.
        image, host = work / 'pattern.zx', work / 'host'
        built = run(compiler, 'build', 'tests/zx-image/pattern.c', '-o', image)
        assert built.returncode == 0, built.stderr
        # Link the missing-pattern provider in place of the runtime's PCRE2 implementation.
        portable = (ROOT / 'zx-runtime/portable.mk').read_text().split()
        sources = [path for path in portable if path.endswith('.c')
                   and path not in ('src/zx/pattern.c', 'src/pcre2.c')]
        built = run(ROOT / 'tests/standalone-cc', '-std=gnu11', '-O1', '-Isrc', '-DZX_PORTABLE',
                    'tests/zx-image/consumer.c', 'src/zx/context.c', 'src/zx/pattern_missing.c',
                    *sources, '-lm', '-o', host)
        assert built.returncode == 0, built.stderr[-2000:]
        ran = run(host, image, 'valid')
        assert ran.returncode == 1 and MESSAGE in ran.stderr, (ran.returncode, ran.stdout, ran.stderr)
        print('PASS an image that needs patterns in a program without them')


if __name__ == '__main__':
    main()
