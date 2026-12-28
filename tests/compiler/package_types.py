#!/usr/bin/env python3
"""Declared types mean the same from a library's source and from its image: the
right uses check, each wrong statement is refused, and no foreign type is stored."""
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'spec/zx-spec/tests'))
from descriptor_fixtures import NONE, image as descriptor_image

CASES = Path(__file__).with_name('package_types')
COMPILE = ROOT / 'build/ziran-compile'
ENV = {**os.environ, 'ZIRAN_ROOT': str(ROOT)}
WRONG = '// Every statement below is wrong.\n'


def run(*command, good=True):
    result = subprocess.run(command, cwd=ROOT, env=ENV, capture_output=True, text=True, timeout=120)
    if good and result.returncode:
        raise SystemExit(f'{command}\n{result.stdout}{result.stderr}')
    return result


def records(image):
    """The number of type records an image stores."""
    graph = json.loads(run(COMPILE, 'inspect', image, '--graph').stdout)
    return graph.get('descriptors', {'count': 0})['count']


def same_from_image(work, library, used, invalid):
    image = work / f'{Path(library).stem}.zx'
    run(COMPILE, 'build', work / library, '-o', image)
    text = (CASES / invalid).read_text()
    first = text[:text.index(WRONG)].count('\n') + 2
    statement, at = {}, 0  # line number to the statement it belongs to
    for number, line in enumerate(text.splitlines()[first - 1:], first):
        statement[number] = at
        at += line.endswith(';') and not line.startswith(' ')
    for source in (library.removesuffix('.ts'), image.name):
        for name in (used, invalid):
            body = (CASES / name).read_text()
            (work / name).write_text(body.replace(f'"./{library.removesuffix(".ts")}"', f'"./{source}"'))
        run(COMPILE, 'check', work / used)
        result = run(COMPILE, 'check', work / invalid, good=False)
        found = {int(n) for n in re.findall(rf'{invalid}:(\d+):\d+: TS', result.stdout + result.stderr)}
        if not result.returncode or {statement.get(n) for n in found} != set(range(at)):
            raise SystemExit(f'{source}: refused lines {sorted(found)} of {statement}\n'
                             f'{result.stdout}{result.stderr}')
    return image, at


def recursive_interfaces(work):
    """DOM-style sibling interfaces refer back to one another through methods."""
    size = 10
    source = work / 'tree.ts'
    lines = []
    for i in range(size):
        lines.append(f'export interface Tree{i} {{ id{i}: number;')
        lines.extend(f'  other{j}(): Tree{j};' for j in range(size) if i != j)
        lines.append('}')
    lines.append('export function first(root: Tree0): Tree0 { return root; }')
    source.write_text('\n'.join(lines) + '\n')
    run(COMPILE, 'build', source, '-o', work / 'tree.zx')
    path = 'first(root)' + ''.join(f'.other{i}()' for i in range(1, size)) + '.other0().other2()'
    consumer = work / 'read.ts'
    for extension in ('ts', 'zx'):
        for code, member in (('', 'id2'), ('TS2339', 'id0'), ('TS2554', 'other1(4).id1')):
            consumer.write_text(f'import {{ Tree0, first }} from "./tree.{extension}";\n'
                                f'export function read(root: Tree0): number {{ return {path}.{member}; }}\n')
            result = run(COMPILE, 'check', consumer, good=not code)
            if code and (not result.returncode or code not in result.stderr + result.stdout):
                raise SystemExit(f'tree.{extension}: expected {code} for {member}\n'
                                 f'{result.stdout}{result.stderr}')


def bounded_text(work):
    """An image's names stay names in everything written from them, and what is
    written or read back has an end."""
    texts = ['T', 'a"; export const x = 1; //', '[a]: any; b', '[key: string]', 'new',
             '*/', 'typeof']
    member = [[0, 1], [2, NONE, 4, 4, 0, 0, 5, 0, 0, 6, 0, 0, 8, 0, 0]]
    data = bytearray(descriptor_image(2, member, 2, texts=texts))
    assert data[24:25] == b'm'
    data[24:25] = b'('  # The export's own name.
    odd = work / 'odd.zx'
    odd.write_bytes(data)
    run(COMPILE, 'build', odd, '-o', work / 'odd-out.zx')
    written = (work / 'odd-out.zx.d.ts').read_text()
    for text in (r'"a\"; export const x = 1; //": number', '"[a]: any; b": number',
                 '[key: string]: number', '"*/": number', 'as "(" }'):
        if text not in written:
            raise SystemExit(f'{text} is missing from\n{written}')
    if (work / 'odd-out.zx.h').read_text().count('*/') != 1:
        raise SystemExit('a name ends a comment of the C header')

    names = work / 'names.ts'
    names.write_text('export const m: { "a😀": number; "a→b": number; Ωμ: number; b: number } =\n'
                     '  { "a😀": 1, "a→b": 2, Ωμ: 3, b: 4 };\n')
    run(COMPILE, 'build', names, '-o', work / 'names.zx')
    written = (work / 'names.zx.d.ts').read_text()
    if not all(text in written for text in ('"a😀": number', '"a→b": number', '"Ωμ": number', ' b: number')):
        raise SystemExit(f'a member is not quoted in\n{written}')

    shapes = work / 'shapes.ts'
    shapes.write_text('export interface Point { across: number; copy(): Point }\n'
                      'export interface Box { low: Point; high: Point }\n'
                      'export function middle(box: Box): Point { return box.low; }\n'
                      'export function corner(box: Box): Point { return box.high; }\n')
    run(COMPILE, 'build', shapes, '-o', work / 'shapes.zx')
    for suffix in ('h', 'lua'):
        written = (work / f'shapes.zx.{suffix}').read_text()
        if written.count('across: number') != 1 or 'Box) => Point' not in written:
            raise SystemExit(f'a named type is not written out exactly once in\n{written}')
    inspected = run(COMPILE, 'inspect', work / 'shapes.zx')
    if inspected.stdout.count('across: number') != 1:
        raise SystemExit('the inspector does not write a named type out exactly once')

    client = work / 'client.ts'
    client.write_text('import { m } from "./type.zx";\nexport const n = m;\n')
    # Many named types, each as large as one may be.
    large, at, names = [[0, 1]], 0, []
    for step in range(19):
        large.append([10, 2, at, at])
        at = 2 + 4 * step
    end = at + 4
    for name in range(40):
        large.append([2, 3 + name, 1, 0, at, 0])
        names += [0, end + 6 * name, 0]
    fields = [w for k in range(40) for w in (3 + k, names[3 * k + 1], 0)]
    for label, source, image, error in (
            ('too large', work / 'type.zx', descriptor_image(2, large + [[2, NONE, 40, *fields]], end + 240,
                                           texts=[f'N{k}' for k in range(40)]),
             'too large to print'),
            ('symbol', work / 'type.zx', descriptor_image(2, [[0, 1], [2, 3, 1, 0, 0, 0]], 2, texts=['a→b']),
             'the type name a→b is not an identifier'),
            ('keyword', client, descriptor_image(2, [[9, 3], [3, 1, 0, 0, 0], [11, 1, 0, 2]], 7,
                                         texts=['typeof']), 'the keyword typeof')):
        (work / 'type.zx').write_bytes(image)
        for suffix in ('', '.d.ts'):
            (work / f'client.zx{suffix}').write_text('earlier build')
        result = run(COMPILE, 'build', source, '-o', work / 'client.zx', good=False)
        if result.returncode != 1 or error not in result.stderr:
            raise SystemExit(f'{label}: {result.returncode} {result.stderr[-300:]}')
        left = {file.name: file.read_text() for file in work.glob('client.zx*')}
        if left != dict.fromkeys(('client.zx', 'client.zx.d.ts'), 'earlier build'):
            raise SystemExit(f'{label}: the failed build changed {sorted(left)}')

    # A long list in a source file needs no deep stack.
    many = work / 'many.ts'
    many.write_text('type U = ' + ' | '.join(f'"k{i}"' for i in range(32768)) + ';\n'
                    'export const x: U = "k5";\n')
    run(COMPILE, 'check', many)


def same_program(work, name):
    """A program is accepted, and does the same, with a package's source and with its image,
    and the TypeScript compiler accepts it with the declarations the image prints."""
    run(COMPILE, 'build', work / f'forms/{name}.ts', '-o', work / f'forms/{name}.zx')
    source = work / f'forms/{name}_used.ts'
    image = work / f'forms/{name}_image.ts'
    image.write_text(source.read_text().replace(f'"./{name}"', f'"./{name}.zx"'))
    output = []
    for program in (source, image):
        run(COMPILE, 'build', program, '-o', program.with_suffix('.zx'))
        output.append(run(COMPILE.with_name('ziran-run'), program.with_suffix('.zx')).stdout)
    if not output[0].strip() or output[0] != output[1]:
        raise SystemExit(f'{name}: from source\n{output[0]}from its image\n{output[1]}')
    run('node', ROOT / 'node_modules/typescript/bin/tsc', '--ignoreConfig', '--noEmit', '--strict',
        '--target', 'esnext', '--module', 'esnext', '--moduleResolution', 'bundler',
        '--lib', 'esnext,dom', source, image)


def published_together(work):
    """The image and its declarations are replaced together, links and permissions stay."""
    source = work / 'published.ts'
    source.write_text('export const answer: number = 42;\n')
    run(COMPILE, 'build', source, '-o', '/dev/null')
    output, real = work / 'published.zx', work / 'real.d.ts'
    real.write_text('old')
    real.chmod(0o640)
    Path(f'{output}.d.ts').symlink_to(real)
    run(COMPILE, 'build', source, '-o', output)
    if (not Path(f'{output}.d.ts').is_symlink() or 'answer' not in real.read_text()
            or real.stat().st_mode & 0o777 != 0o640):
        raise SystemExit('a build replaced the link or the permissions of a declaration file')
    stub = Path(f'{output}.pyi')
    stub.unlink()
    stub.mkdir()
    output.write_text('old')
    result = subprocess.run([COMPILE, 'build', source, '-o', output], capture_output=True)
    if not result.returncode or output.read_text() != 'old' or list(work.glob('published.zx*.??????')):
        raise SystemExit('a failed build replaced a part of its outputs')


def main():
    with tempfile.TemporaryDirectory(prefix='package-types-') as directory:
        work = Path(directory)
        shutil.copytree(CASES, work, dirs_exist_ok=True)
        _, declared = same_from_image(work, 'declared.c', 'used.tsx', 'invalid.tsx')
        library, inferred = same_from_image(work, 'library.ts', 'library_used.ts', 'library_invalid.ts')
        # The library uses react; only its own functions, values and three types are stored.
        text = library.with_name('library.zx.d.ts').read_text()
        names = re.findall(r'^export (?:interface|type) (\w+)', text, re.M)
        if sorted(names) != ['Fixed', 'Links', 'Lookup'] or records(library) > 45:
            raise SystemExit(f'library stores foreign types: {names}, {records(library)} records')
        recursive_interfaces(work)
        bounded_text(work)
        published_together(work)
        forms = ('results', 'shapes', 'unexported', 'arguments')
        for name in forms:
            same_program(work, name)
        # An app exports nothing, so the types it was built from are not in it.
        app = work / 'app.ts'
        app.write_text('import { createContext } from "ziran/react";\nconsole.log(typeof createContext);\n')
        run(COMPILE, 'build', app, '-o', work / 'app.zx')
        if records(work / 'app.zx'):
            raise SystemExit(f'app stores {records(work / "app.zx")} type records')
    print(f'PASS declared types match their image; {declared + inferred} wrong statements refused; no foreign types stored; '
          'odd names quoted; '
          f'{len(forms)} programs are the same from source and image')


if __name__ == '__main__':
    main()
