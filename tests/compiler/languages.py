#!/usr/bin/env python3
"""A portable compiler made for one language compiles it like the native compiler, and
names any language that it was made without. Run after building build/ziran-compile."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
HOST = ROOT / 'build/ziran-compile'
ENV = dict(os.environ, ZIRAN_ROOT=str(ROOT))
# Each compiler's name for tools/bootstrap.py, with a program of its language.
PROGRAMS = {
    'c99': ('main.c', '#include <stdio.h>\n#include <stdlib.h>\nint main(void) {\n'
            '  int *n = calloc(2, sizeof *n);\n  n[1] = 2;\n  printf("hi %d\\n", n[1]);\n'
            '  free(n);\n  return 0;\n}\n', 'C'),
    'typescript': ('main.ts', 'const n: number[] = [1, 2]\nconsole.log("hi", n.length)\n',
                   'TypeScript'),
    'go': ('main.go', 'package main\n\nimport "fmt"\n\nfunc main() {\n'
           '\tn := []int{1, 2}\n\tfmt.Println("hi", len(n))\n}\n', 'Go'),
    'java': ('Main.java', 'class Main {\n  public static void main(String[] a) {\n'
             '    int[] n = {1, 2};\n    System.out.println("hi " + n.length);\n  }\n}\n', 'Java'),
    'kotlin': ('main.kt', 'fun main() {\n  println("hi ${listOf(1, 2).size}")\n}\n', 'Kotlin'),
    'python': ('main.py', 'print("hi", len([1, 2]))\n', 'Python'),
    'lua': ('main.lua', 'local n = {1, 2}\nprint("hi " .. #n)\n', 'Lua'),
    'pascalscript': ('main.ps', "program Main;\nbegin\n  Writeln('hi 2');\nend.\n", 'Pascal Script'),
}
# Each compiler also has the languages that its own one needs.
NEEDS = {'c99': set(), 'typescript': set(), 'lua': set(), 'go': {'typescript'},
         'java': {'typescript'}, 'kotlin': {'typescript'},
         'pascalscript': {'typescript'}, 'python': {'typescript'}}
# Programs that only print one text take a shorter way through the compiler.
PRINTS = {'c99': ('print.c', '#include <stdio.h>\nint main(void) {\n  puts("hi 2");\n}\n'),
          'lua': ('print.lua', 'print("hi 2")\n')}


def compile_with(command, source, output):
    return subprocess.run([*command, 'build', source, '--target', 'zx', '-o', output],
                          cwd=ROOT, env=ENV, capture_output=True, text=True, timeout=100)


def check(work, name, selected=None):
    tool = ROOT / 'src/compiler/tools/bootstrap.py'
    paths = subprocess.check_output(['python3', tool, '--languages', name, '--sources'],
                                    cwd=ROOT, text=True).splitlines()
    included = {p.split('/')[3] for p in paths if p.startswith('src/compiler/frontends/')}
    assert included == NEEDS[name] | {name}, (name, included)
    assert ('src/compiler/shared/jvm/jvm.c' in paths) == (name in ('java', 'kotlin')), name
    image = work / f'{name}.zx'
    subprocess.run(['python3', tool, '--languages', name,
                    '-o', image], cwd=ROOT, env=ENV, check=True, stdout=subprocess.DEVNULL)
    compiler = [HOST, 'run', image, '--']
    version = (ROOT / 'VERSION').read_text().strip()
    identity = subprocess.check_output([*compiler, '--version'], env=ENV, text=True)
    assert identity == f'Ziran {version} {",".join(sorted(included))}\n', identity
    refused = work / f'{name}-wrong-version.zx'
    mismatch = subprocess.run([*compiler, 'build', work / PROGRAMS[name][0], '-o', refused,
                               '--sdk-version', 'different'], env=ENV, capture_output=True, text=True)
    assert mismatch.returncode and 'does not match different' in mismatch.stderr, mismatch.stderr
    assert not refused.exists()
    for language, (file, _, title) in PROGRAMS.items():
        if selected and language != selected:
            continue
        has = language in NEEDS[name] | {name}
        output = work / f'{name}-{language}.zx'
        result = compile_with(compiler, work / file, output)
        if has:
            assert not result.returncode, (name, language, result.stderr[-600:])
            assert output.read_bytes() == (work / f'native-{language}.zx').read_bytes(), \
                f'the {name} compiler makes another image of {file} than the native one'
        else:
            assert result.returncode and f'this compiler has no {title} support' in result.stderr, \
                (name, language, result.returncode, result.stderr[-600:])
            assert not output.exists(), (name, language)
    if name in PRINTS:
        file = PRINTS[name][0]
        result = compile_with(compiler, work / file, work / f'{name}-print.zx')
        assert not result.returncode, (name, result.stderr[-600:])
        assert (work / f'{name}-print.zx').read_bytes() == \
            (work / f'native-print-{name}.zx').read_bytes(), (name, file)
    return image.stat().st_size


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--frontend', choices=PROGRAMS)
    selected = parser.parse_args().frontend
    names = [selected] if selected else list(PROGRAMS)
    with tempfile.TemporaryDirectory(prefix='ziran-languages-') as directory:
        work = Path(directory)
        programs = [(language, *program[:2]) for language, program in PROGRAMS.items()
                    if language in names]
        programs += [(f'print-{language}', *program) for language, program in PRINTS.items()
                     if language in names]
        for language, file, text in programs:
            (work / file).write_text(text)
            image = work / f'native-{language}.zx'
            result = compile_with([HOST], work / file, image)
            assert not result.returncode, (language, result.stderr)
            shown = subprocess.check_output([HOST, 'run', image], env=ENV, text=True)
            assert shown == 'hi 2\n', (language, shown)
        sizes = {name: check(work, name, selected) for name in names}
    if not selected:
        assert sizes['c99'] < sizes['typescript'], sizes
    print('PASS each language has its own compiler:', sizes)


if __name__ == '__main__':
    main()
