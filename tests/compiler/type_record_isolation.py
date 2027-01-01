#!/usr/bin/env python3
"""Check type-record boundaries on Linux using actual headers and ELF relocations.

Run after building ziran-compile, ziran-compile-c99, ziran-run and zx01-check.
Both modes reject every migration dependency, including links to refusing parser
stubs. --strict also verifies the generated standard and DOM declaration records.
"""
import argparse
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / 'src/compiler/tools'))
import bootstrap

RECORDS = 'semantics/types/type_records.c'
VIEWS = 'semantics/types/type_views.c'
LOADER = 'semantics/binding/modules.c'
TYPES = 'semantics/types/types.c'
LIBRARY = 'semantics/types/library.c'

# Ordinary source input, explicit user declaration text and editor output are
# separate from parsing saved signatures or SDK records during a build.
EXPECTED = {
    (LOADER, 'parse_module', 'parse_script_source'),
    (LOADER, 'parse_script_source', 'source_parse'),
    # JavaScript of the project, ambient modules and JSDoc are source input too.
    (LOADER, 'import_js_project_roots', 'parse_script_source'),
    (LOADER, 'index_ambient_modules', 'parse_script_source'),
    (LOADER, 'jsdoc_var_redeclarations', 'parse_script_source'),
    (LOADER, 'compile_source', 'type_views_ts_roots'),
    (RECORDS, 'print_record', 'type_views_ts_type'),
}

def relocations(obj):
    text = subprocess.check_output(['objdump', '-r', obj], text=True,
                                   env=dict(os.environ, LC_ALL='C'))
    caller = None
    for line in text.splitlines():
        if line.startswith('RELOCATION RECORDS FOR '):
            section = re.fullmatch(r'RELOCATION RECORDS FOR \[\.text\.(\w+)\]:', line)
            caller = section[1] if section else None
        elif caller and re.match(r'^[0-9a-f]+\s+R_', line):
            target = re.split('[+-]', line.split()[2])[0].removeprefix('.text.')
            yield caller, target


def inspect(work, unit, flags):
    obj = work / 'unit.o'
    deps = work / 'unit.d'
    subprocess.run(['cc', '-std=gnu11', '-Isrc', *flags, '-ffunction-sections',
                    '-MMD', '-MF', deps, '-c', 'src/compiler/' + unit, '-o', obj],
                   cwd=ROOT, check=True)
    if 'frontends/typescript/' in deps.read_text():
        raise AssertionError(f'{unit} includes private TypeScript headers')
    edges = set(relocations(obj))
    if not edges:
        raise AssertionError(f'no function relocations decoded for {unit}')
    return {(unit, caller, target) for caller, target in edges
            if (unit == LIBRARY and target in {'lex_next', 'token_is', 'token_take'})
            or target in {'source_parse', 'parse_script_source', 'compiler_parse_type', 'parse_type',
                          'parse_type_parameters', 'type_records_source'}
            or target.startswith('type_views_ts')
            or (caller == 'library_declarations' and target == 'load_module')}


def check_builtin_values(work, build):
    # Reading a method checks its value signature. Direct calls can use a
    # separate path. Read the same member on two different receiver types.
    source = work / 'members.ts'

    def check(text, diagnostic=None):
        source.write_text(text)
        result = subprocess.run([build / 'ziran-compile', 'check', source], cwd=ROOT,
                                env=dict(os.environ, ZIRAN_ROOT=str(ROOT)),
                                capture_output=True, text=True, timeout=30)
        if diagnostic:
            if not result.returncode or diagnostic not in result.stderr:
                raise AssertionError((text, result.stderr))
        elif result.returncode:
            raise AssertionError(result.stderr)

    methods = {
        'nums': 'at concat copyWithin entries every fill filter find findIndex findLast '
                'findLastIndex flatMap forEach includes indexOf join keys lastIndexOf map '
                'pop push reduce reduceRight reverse shift slice some sort splice toReversed '
                'toSorted toSpliced toString unshift values with',
        'Array': 'from isArray of',
        'Promise': 'all race reject resolve',
        'String': 'fromCharCode fromCodePoint raw',
    }
    reads = ''.join(f'const read_{owner}_{name} = {owner}.{name};\n'
                    for owner, names in methods.items() for name in names.split())
    check("""const nums = [1, 2];
const texts = ['x'];
const numbers: (start?: number, end?: number) => number[] = nums.slice;
const strings: (start?: number, end?: number) => string[] = texts.slice;
const mapValues = nums.map;
const mapped: string[] = mapValues<string>((value: number) => String(value));
const fold = nums.reduce;
const folded: string = fold<string>((previous: string, n: number) => previous + n, '');
const codes: (...codes: number[]) => string = String.fromCharCode;
const fmt = new Intl.NumberFormat('en');
fmt.format('1.25');
fmt.format('Infinity');
fmt.format('-Infinity');
fmt.format('+Infinity');
function read(request: IDBRequest<string>): string { return request.result; }
function get(ctx: ClassMethodDecoratorContext<object, string>, obj: object): string {
    return ctx.access.get(obj);
}
""" + reads)
    check("new Intl.NumberFormat('en').format('oops');", 'TS2769:')
    check('const wrong: (start?: number) => string[] = [1, 2].slice;', 'TS2322:')
    check('const frozen: readonly number[] = [1]; const append = frozen.push;', 'TS2339:')
    check('function wrong(r: IDBRequest<string>): number { return r.result; }', 'TS2322:')
    print('PASS builtin method values, receiver types and Intl numeric literals')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--strict', action='store_true')
    parser.add_argument('--build-dir', default='build')
    args = parser.parse_args()
    subprocess.run([sys.executable, '-B', Path(__file__).with_name('generic_types.py'),
                    '--build-dir', args.build_dir, '--direct-producer'], cwd=ROOT, check=True)
    if args.strict:
        subprocess.run([sys.executable, '-B', 'src/compiler/frontends/typescript/generate_library.py',
                        '--check'], cwd=ROOT, check=True)
    with tempfile.TemporaryDirectory(prefix='type-records-') as folder:
        work = Path(folder)
        check_builtin_values(work, ROOT / args.build_dir)
        # Verify both external and local call decoding even after all debt is gone.
        probe = work / 'probe.c'
        probe.write_text('extern void source_parse(void);\n'
                         'static void load_module(void) { source_parse(); }\n'
                         'void library_declarations(void) { load_module(); }\n')
        obj = work / 'probe.o'
        subprocess.run(['cc', '-ffunction-sections', '-c', probe, '-o', obj], check=True)
        required = {('library_declarations', 'load_module'), ('load_module', 'source_parse')}
        if not required <= set(relocations(obj)):
            raise AssertionError('cannot detect local and external parser dependencies')
        for language in ('c99', 'lua', 'typescript'):
            selected = bootstrap.select([language], portable=False)
            flags = bootstrap.selection_flags(selected)
            direct = language != 'typescript'
            if direct and not {'-DZIRAN_WITHOUT_TYPESCRIPT', '-DZIRAN_WITHOUT_TREE'} <= set(flags):
                raise AssertionError(f'{language} selected a parser or tree pipeline')
            units = (RECORDS, VIEWS, LOADER) if direct else (RECORDS, VIEWS, LOADER, TYPES, LIBRARY)
            for unit in units:
                edges = inspect(work, unit, flags)
                unexpected = edges - EXPECTED
                if unexpected:
                    raise AssertionError(f'{language} added type dependencies {sorted(unexpected)}')
    print('PASS no pending type migration dependencies.')


if __name__ == '__main__':
    main()
