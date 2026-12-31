#!/usr/bin/env python3
"""Compare current full and selected native compilers, without timing them.

Run python3 -B tests/compiler/modular_identity.py with zx01-check installed in
spec/zx-spec/build. Use --group NAME to repeat one selection. Every comparison
uses the same input path and fresh outputs, including source-line information.
"""
import argparse
from pathlib import Path
import subprocess
import sys
import tempfile

import languages

ROOT = languages.ROOT
sys.path.insert(0, str(ROOT / 'src/compiler/tools'))
import bootstrap

RUNNER = ROOT / 'build/ziran-run'
FRONTENDS = ROOT / 'src/compiler/frontends'
SUM = b'a + b =  5\ndone\n'
# The SDK sum examples cover five packages. For the other three, take real
# programs and their expected stdout from the frontend's own fixture list.
EXAMPLES = {
    'c99': 'main.c', 'typescript': 'main.ts', 'java': 'Main.java',
    'lua': 'main.lua', 'python': 'main.py',
}
FIXTURES = {'go': 'go-frontend', 'kotlin': 'kotlin-lines', 'pascalscript': 'pascal-flow'}
MIXED = {'lua-c': ('lua', 'c99'), 'kotlin-java': ('kotlin', 'java'),
         'typescript-c': ('typescript', 'c99')}
GROUPS = [*languages.PROGRAMS, *MIXED, 'package']


def build_selection(names):
    selected = bootstrap.select(names, portable=False)
    expected = set(names).union(*(languages.NEEDS[name] for name in names))
    if selected != expected or selected == set(bootstrap.LANGUAGES):
        raise AssertionError(f'unexpected selection for {names}: {selected}')
    subprocess.run(['make', '-s', '-j1', 'compiler-languages', 'LANGUAGES=' + ','.join(names)],
                   cwd=ROOT, check=True)
    compiler = languages.HOST.with_name('ziran-compile-' + '-'.join(sorted(selected)))
    # An accidental full build under a selection's name would match every byte.
    omitted = next(name for name in languages.PROGRAMS if name not in selected)
    filename, program, title = languages.PROGRAMS[omitted]
    with tempfile.TemporaryDirectory(prefix='identity-omitted-') as directory:
        source = Path(directory) / filename
        source.write_text(program)
        output = Path(directory) / 'unexpected.zx'
        result = languages.compile_with([compiler], source, output)
        if (not result.returncode or output.exists() or
                f'this compiler has no {title} support' not in result.stderr):
            raise AssertionError(f'{compiler.name} failed the {omitted} omission check: {result.stderr[-500:]}')
    return compiler


def compare(label, source, compiler, work, expected):
    images = []
    for name, tool in [('full', languages.HOST), ('selected', compiler)]:
        output = work / f'{label}-{name}.zx'
        result = languages.compile_with([tool], source, output)
        if result.returncode:
            raise RuntimeError(f'{label} {tool.name}: {result.stderr[-1000:]}')
        subprocess.run([bootstrap.READER, output], check=True, stdout=subprocess.DEVNULL,
                       cwd=ROOT, timeout=30)
        if expected is not None:
            actual = subprocess.check_output([RUNNER, output], env=languages.ENV,
                                             cwd=ROOT, timeout=30)
            if actual != expected:
                raise AssertionError(f'{label} {name}: {actual!r} != {expected!r}')
        images.append(output)
    if images[0].read_bytes() != images[1].read_bytes():
        raise AssertionError(f'{label}: different images {list(map(bootstrap.digest, images))}')
    print('PASS', label, compiler.name, bootstrap.digest(images[0]), flush=True)
    return images[1]


def single(name, work):
    compiler = build_selection([name])
    filename, program, _ = languages.PROGRAMS[name]
    source = work / filename
    source.write_text(program)
    compare(name + '-test', source, compiler, work, b'hi 2\n')
    if name in EXAMPLES:
        source = ROOT / 'examples/sum' / EXAMPLES[name]
        expected = SUM
    else:
        package = bootstrap.TOOLS['load_package'](name)
        [(filename, oracle)] = [(path, oracle) for label, path, oracle in package.FIXTURES
                                if label == FIXTURES[name]]
        source = FRONTENDS / name / filename
        expected = oracle(package.ROOT, work).encode()
    compare(name + '-example', source, compiler, work, expected)


def imports(group, work):
    if group in ('typescript-c', 'package'):
        typed = work / 'typed'
        subprocess.run([sys.executable, '-B', ROOT / 'tests/compiler/typed_imports.py',
                        '--prepare', typed], cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
        if group == 'package':
            api = typed / 'api.c'
            image = compare('producer', api, build_selection(['c99']), work, None)
            api.unlink()
            image.replace(typed / 'api.zx')
            # Only the binary contract is available to the C-free consumer.
            for sidecar in typed.glob('api.zx.*'):
                sidecar.unlink()
            compare(group, typed / 'consumer-zx.ts', build_selection(['typescript']), work, b'42\n')
            return
        source = typed / 'consumer-c.ts'
        (typed / 'api.zx').unlink()
        expected = b'42\n'
    elif group == 'lua-c':
        (work / 'sum.c').write_text('int sum(int a, int b) { return a+b; }\n')
        source = work / 'main.lua'
        source.write_text('local lib = require("./sum.c")\nprint(lib.sum(3,4))\n')
        expected = b'7\n'
    else:
        (work / 'client').mkdir()
        (work / 'values').mkdir()
        source = work / 'client/Main.kt'
        source.write_text('package client\nimport values.Sum as Numbers\n'
                          'fun main() { println(Numbers.add(3, 4)) }\n')
        (work / 'values/Sum.java').write_text('package values; public class Sum { '
                                              'public static int add(int a, int b) { return a+b; } }\n')
        expected = b'7\n'
    compare(group, source, build_selection(MIXED[group]), work, expected)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--group', choices=GROUPS, action='append')
    groups = parser.parse_args().group or GROUPS
    inventory = set(bootstrap.LANGUAGES)
    if set(EXAMPLES) | set(FIXTURES) != inventory or set(languages.PROGRAMS) != inventory:
        raise AssertionError('update the identity corpus for the frontend inventory')
    subprocess.run(['make', '-s', '-j1', 'build/ziran-compile', 'build/ziran-run'], cwd=ROOT, check=True)
    for repo in (ROOT, bootstrap.COMPILER):
        revision = subprocess.check_output(['git', 'rev-parse', 'HEAD'], cwd=repo, text=True)
        print(repo.name, revision.strip(), flush=True)
    host = bootstrap.digest(languages.HOST)
    for group in groups:
        with tempfile.TemporaryDirectory(prefix='compiler-identity-') as directory:
            if group in languages.PROGRAMS:
                single(group, Path(directory))
            else:
                imports(group, Path(directory))
        if bootstrap.digest(languages.HOST) != host:
            raise RuntimeError('full compiler changed during the run')
    print('PASS', len(groups), 'identity groups')


if __name__ == '__main__':
    main()
