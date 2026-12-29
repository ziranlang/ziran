#!/usr/bin/env python3
"""The value a C program's main returns is its exit status, interpreted and native."""
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
PROGRAMS = ROOT / 'tests/compiler/c_exit_status'
COMPILER = ROOT / 'build/ziran-compile'
CASES = {
    'zero': ('zero', 0),
    'five': ('five', 5),
    'wrap': ('wrap', 0),
    'none': ('none', 0),
    'nothing': ('nothing', 0),
    'arguments': ('arguments', 7),
    'computed': ('computed handler', 3),
    'success': ('success', 0),
    'recursive': ('1 2', 3),
    'pending': ('pending', 4),
}


def run(*command, limit=300):
    done = subprocess.run([str(c) for c in command], cwd=ROOT, text=True, capture_output=True,
                          timeout=limit, env=dict(os.environ, ZIRAN_ROOT=str(ROOT)))
    return ' '.join(done.stdout.split()), done.returncode, done.stderr


def main():
    # A number returned by the main of another language is no exit status.
    with tempfile.TemporaryDirectory(prefix='c-exit-') as temp:
        other = Path(temp) / 'number.ts'
        other.write_text('export function main(): number {\n  return 5;\n}\n')
        sources = {name: PROGRAMS / f'{name}.c' for name in CASES} | {'number': other}

        def build(name):
            program = Path(temp) / name
            output, status, error = run(COMPILER, 'build', sources[name], '--target', 'native', '-o', program)
            assert not status, f'{name}: {output}{error}'
            return program

        with ThreadPoolExecutor(4) as workers:
            programs = dict(zip(sources, workers.map(build, sources)))
        for name, source in sources.items():
            expected = (*CASES.get(name, ('', 0)), '')
            for command in ([COMPILER, 'run', source], [programs[name]]):
                assert run(*command, limit=4) == expected, (name, run(*command))
        args_source = ROOT / 'src/compiler/frontends/c99/tests/main_args.c'
        arguments = ['abc', '', 'two words', 'λ😀', '--flag']
        expected = ('Abc two words λ😀 exit Abc', 7, '')
        for target in ('native', 'zx'):
            path = Path(temp) / ('with-args.' + target)
            result = run(COMPILER, 'build', args_source, '--target', target, '-o', path)
            assert result[1] == 0, result
            command = [ROOT / 'ziran', 'run', path, '--'] if target == 'zx' else [path]
            result = run(*command, *arguments)
            assert result == expected, (target, result)
    print('PASS C exit status and writable arguments, interpreted and native')


if __name__ == '__main__':
    main()
