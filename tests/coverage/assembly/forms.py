"""Audit portable lowering for the x86-64 inventory and execute controlled instruction probes."""
import argparse
from collections import defaultdict
import ctypes
import datetime
from dataclasses import replace
from importlib.metadata import version
from io import BytesIO
from itertools import chain
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

from elftools.elf.elffile import ELFFile
import iced_x86 as x86

import execution
from execution import ROOT, assembly, site
import run as encoding
from floats import float_vectors
from lanes import lane_vectors
from masks import mask_vectors
from packs import pack_vectors
from transfers import transfer_vectors
from packed import load_vectors, packed_vectors, require_host
from scalar import (bit_vectors, carry_vectors, direction_vectors, extended_vectors, integer_vectors,
                    rotate_vectors, store_vectors, vectors)

DIALECTS = ('AT&T', 'Intel')
CODES = {value: name for name, value in vars(x86.Code).items() if type(value) is int}


def lowering(inventory):
    """Never execute the general corpus. It includes privileged and unsafe operations."""
    with TemporaryDirectory(prefix='assembly-lower-') as tmp:
        library = Path(tmp) / 'lower.so'
        subprocess.run(['cc', '-std=c99', '-shared', '-fPIC', 'modules/asm/ziran_asm.c',
                        'modules/elf/ziran_elf.c', 'modules/cpp/cpp.c', '-lm', '-o', library],
                       cwd=ROOT, check=True)
        lower = ctypes.CDLL(str(library)).ziran_asm_lower_x86_64
        lower.argtypes = [ctypes.c_char_p, ctypes.c_size_t, ctypes.c_int,
                          ctypes.POINTER(ctypes.c_void_p), ctypes.c_char_p, ctypes.c_size_t]
        free = ctypes.CDLL(None).free
        free.argtypes = [ctypes.c_void_p]
        free.restype = None
        checks = {}
        for row in inventory['results']:
            statement = row['detail'].split(' · ')[0]
            prefix = '.intel_syntax noprefix\n' if row['id'].endswith('/Intel') else ''
            source = f'{prefix}.text\n.globl main\nmain:\n{statement}\nret\n'.encode()
            program = ctypes.c_void_p()
            error = ctypes.create_string_buffer(512)
            ok = lower(source, len(source), 0, ctypes.byref(program), error, len(error))
            if bool(program) != bool(ok) or (not ok and not error.value):
                raise ValueError(f'Invalid lowering response for {row["id"]}')
            free(program)
            checks[row['id']] = '' if ok else error.value.decode()
        return checks


def program(batch, dialect):
    lines = ['.text', '.globl main', 'main:']
    if dialect:
        lines += ['.intel_syntax noprefix', 'push rbp', 'mov rbp, rsp']
    else:
        lines += ['pushq %rbp', 'movq %rsp, %rbp']
    for index, vector in enumerate(batch):
        lines += [pair[dialect].replace('@', str(index)) for pair in vector.setup]
        lines += [f'.Ltarget{index}:', vector.target[dialect].replace('@', str(index)), f'.Lafter{index}:']
        lines += [pair[dialect].replace('@', str(index)) for pair in vector.observe]
        lines += ['movzx edi, al' if dialect else 'movzbl %al, %edi', 'call putchar']
    lines += ['xor eax, eax' if dialect else 'xorl %eax, %eax', 'leave', 'ret']
    return '\n'.join(lines) + '\n'


def decode(source, count):
    # Keep local symbols to delimit exactly one tested instruction, excluding the harness.
    with TemporaryDirectory(prefix='assembly-gnu-') as tmp:
        obj = Path(tmp) / 'input.o'
        subprocess.run(['as', '--64', '-L', '-o', obj, '-'], input=source.encode(), check=True)
        elf = ELFFile(BytesIO(obj.read_bytes()))
    text = elf.get_section_by_name('.text').data()
    offsets = {s.name: s['st_value'] for s in elf.get_section_by_name('.symtab').iter_symbols()}
    for i in range(count):
        raw = text[offsets[f'.Ltarget{i}']:offsets[f'.Lafter{i}']]
        inst = x86.Decoder(64, raw).decode()
        if inst.is_invalid or inst.len != len(raw):
            raise ValueError(f'Expected one GNU instruction at target {i}')
        yield CODES[inst.code], raw.hex()


def vector_groups():
    return (chain(packed_vectors(), load_vectors()), lane_vectors(), float_vectors(),
            chain(pack_vectors(), mask_vectors()), transfer_vectors())


def check_vector_controls():
    # Every vector observation must distinguish the target from an omitted operation.
    with TemporaryDirectory(prefix='assembly-control-') as tmp:
        binary = Path(tmp) / 'control'
        for group in vector_groups():
            vectors = list(group)
            controls = [replace(v, target=('nop', 'nop')) for v in vectors]
            for dialect in range(2):
                subprocess.run(['cc', '-x', 'assembler', '-', '-Wl,-z,noexecstack', '-o', binary],
                               input=program(controls, dialect).encode(), timeout=30, check=True)
                result = execution.run(binary)
                if result.returncode or result.stderr or len(result.stdout) != len(vectors):
                    raise ValueError('Failed GNU vector negative control')
                for v, byte in zip(vectors, result.stdout):
                    if byte == v.expected:
                        raise ValueError(f'No-op also passed for {v.target[dialect]}')


def programs():
    start = 0
    groups = (chain(vectors(), direction_vectors(), carry_vectors(), rotate_vectors(), bit_vectors()),
              *vector_groups())
    for group in groups:
        items = list(group)
        for i in range(0, len(items), 12):
            batch = items[i:i + 12]
            yield start, batch
            start += len(batch)
    # Isolate probes for instruction groups still under development.
    for vector in chain(store_vectors(), integer_vectors(), extended_vectors()):
        yield start, [vector]
        start += 1


def measure(saved=None):
    batches, targets = {}, defaultdict(list)
    for start, batch in programs():
        expected = ''.join(chr(v.expected) for v in batch)
        previous = None
        for dialect, syntax in enumerate(DIALECTS):
            source = program(batch, dialect)
            key = f'{start}/{syntax}'
            decoded = list(decode(source, len(batch)))
            if previous is not None and previous != decoded:
                raise ValueError(f'Dialects disagree on GNU instruction forms in {key}')
            previous = decoded
            if saved is None:
                result = execution.probe(source, 0, {'stdin': '', 'stdout': expected})
            else:
                result = saved[key]
            if (result['source'] != source or result['reference'] != 0 or
                    result['reference_output'] != expected or result['stdin']):
                raise ValueError(f'Stale reference or changed source for {key}')
            batches[key] = result
            for i, (name, data) in enumerate(decoded):
                targets[name + '/' + syntax].append([key, i, data])
            if saved is None:
                print(key, ' '.join(f'{k}={result.get(k)}' for k in ('build', 'zx', 'export', 'native')),
                      flush=True)
    if saved is not None and batches != saved:
        raise ValueError('Unexpected saved batch')
    return batches, targets


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check-saved', action='store_true')
    parser.add_argument('--publish', action='store_true')
    parser.add_argument('--require-complete', action='store_true')
    args = parser.parse_args()
    if version('iced-x86') != '1.21.0':
        raise ValueError('Expected iced-x86 1.21.0')
    if not args.check_saved:
        require_host()
        check_vector_controls()
    encoding.check_saved('x86-64', 64)
    inventory = site.read_snapshot('x86-64')['x86-64']
    checks = lowering(inventory)
    key = assembly.FORMS
    saved = site.read_snapshot(key)[key] if args.check_saved else None
    batches, targets = measure(saved['batches'] if saved else None)
    utc = saved['utc'] if saved else datetime.datetime.now(datetime.UTC).date().isoformat()
    suite = assembly.form_suite(inventory, checks, batches, targets, utc)
    if saved and suite != saved:
        raise ValueError('Inconsistent instruction coverage evidence')
    if args.publish:
        catalog = site.saved_cards()
        assembly.render_forms(site, catalog, suite)
        assembly.render_execution(site, catalog, site.read_snapshot(assembly.EXECUTION)[assembly.EXECUTION])
        site.format_catalog(catalog, [key, assembly.EXECUTION])
    counts = site.catalog_counts(key, suite)
    print(key, 'passed, failing, untested', counts)
    if counts[1] or (args.require_complete and counts[2]):
        raise SystemExit('Incomplete portable execution coverage')


if __name__ == '__main__':
    main()
