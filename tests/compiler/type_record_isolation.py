#!/usr/bin/env python3
"""Check type-record boundaries on Linux using actual headers and ELF relocations.

Run after building ziran-compile, ziran-compile-c99, ziran-run and zx01-check.
The default rejects new dependencies. --strict also rejects remaining migration
work. Neither mode treats a link against a refusing parser stub as independence.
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
LIBRARY = 'frontends/typescript/library.c'

# Ordinary source input, explicit user declaration text and editor output are
# separate from parsing saved signatures or SDK records during a build.
EXPECTED = {
    (LOADER, 'parse_module', 'source_parse'),
    (LOADER, 'compile_source', 'type_views_ts_roots'),
    (RECORDS, 'print_record', 'type_views_ts_type'),
    (RECORDS, 'type_records_source', 'source_parse'),
}
TREE_PROJECTION = (LOADER, 'declared_types_text', 'type_views_ts_roots')
PENDING = {
    (RECORDS, 'read_declaration', 'source_parse'),
    (RECORDS, 'read_declaration', 'type_views_ts_signature'),
    (RECORDS, 'read_declaration', 'type_views_ts_template'),
    (LOADER, 'library_declarations', 'load_module'),
    (LOADER, 'declared_types_text', 'type_records_source'),
    (LOADER, 'compile_source', 'type_records_source'),
    (TYPES, 'member_value', 'compiler_parse_type'),
    (TYPES, 'intl_numeric_string', 'compiler_parse_type'),
    (LIBRARY, 'frontend_library_type', 'parse_type'),
    (LIBRARY, 'frontend_library_type', 'parse_type_parameters'),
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
    if unit != LIBRARY and 'frontends/typescript/' in deps.read_text():
        raise AssertionError(f'{unit} includes private TypeScript headers')
    edges = set(relocations(obj))
    if not edges:
        raise AssertionError(f'no function relocations decoded for {unit}')
    return {(unit, caller, target) for caller, target in edges
            if target in {'source_parse', 'compiler_parse_type', 'parse_type',
                          'parse_type_parameters', 'type_records_source'}
            or target.startswith('type_views_ts')
            or (caller == 'library_declarations' and target == 'load_module')}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--strict', action='store_true')
    parser.add_argument('--build-dir', default='build')
    args = parser.parse_args()
    subprocess.run([sys.executable, '-B', Path(__file__).with_name('generic_types.py'),
                    '--build-dir', args.build_dir, '--direct-producer'], cwd=ROOT, check=True)
    with tempfile.TemporaryDirectory(prefix='type-records-') as folder:
        work = Path(folder)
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
        pending = set()
        for language in ('c99', 'lua', 'typescript'):
            selected = bootstrap.select([language], portable=False)
            flags = bootstrap.selection_flags(selected)
            direct = language != 'typescript'
            if direct and not {'-DZIRAN_WITHOUT_TYPESCRIPT', '-DZIRAN_WITHOUT_TREE'} <= set(flags):
                raise AssertionError(f'{language} selected a parser or tree pipeline')
            units = (RECORDS, VIEWS, LOADER) if direct else (LOADER, TYPES, LIBRARY)
            allowed = PENDING if direct else PENDING | {TREE_PROJECTION}
            for unit in units:
                edges = inspect(work, unit, flags)
                unexpected = edges - EXPECTED - allowed
                if unexpected:
                    raise AssertionError(f'{language} added type dependencies {sorted(unexpected)}')
                pending.update(edges & allowed)
    for unit, caller, target in sorted(pending):
        print(f'pending {unit}  {caller} -> {target}')
    if args.strict and pending:
        raise SystemExit(f'{len(pending)} type migration dependencies remain')
    print(f'No new type dependencies. {len(pending)} known dependencies remain.')


if __name__ == '__main__':
    main()
