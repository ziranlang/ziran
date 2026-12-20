#!/usr/bin/env python3
"""Run standalone wire checks using only C99 executables and Python's standard library."""

import argparse
import hashlib
import importlib
import json
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile


def verify_inventory(root):
    inventory = root / 'SOURCE-INVENTORY.json'
    if not inventory.exists():
        return None  # In-checkout use has the canonical mapping, not an exported inventory.
    raw = inventory.read_bytes()
    record = json.loads(raw)
    if record['format'] != 1:
        raise ValueError('unsupported inventory format')
    for item in record['files']:
        content = (root / item['path']).read_bytes()
        if len(content) != item['bytes'] or hashlib.sha256(content).hexdigest() != item['sha256']:
            raise ValueError(f'exported source differs from inventory: {item["path"]}')
    return hashlib.sha256(raw).hexdigest()


def invoke(reader, saved, valid):
    result = subprocess.run([str(reader), str(saved)], capture_output=True,
                            text=True, timeout=60)
    if result.returncode != (0 if valid else 1) or 'Sanitizer' in result.stderr:
        raise RuntimeError(f'{saved.name}: exit {result.returncode}: {result.stderr[-2000:]}')
    if valid:
        return json.loads(result.stdout)
    return None


def check_case(reader, work, records, name, valid, data):
    saved = work / f'{len(records):04d}.zx'
    saved.write_bytes(data)
    layout = invoke(reader, saved, valid)
    records.append({'path': saved.name, 'case': name, 'valid': valid,
                    'sha256': hashlib.sha256(data).hexdigest()})
    return layout


def framing(reader, work, records, spec):
    section = spec.split('## Reference vector', 1)[1]
    reference = bytes.fromhex(re.search(r'```hex\n(.*?)```', section, re.S)[1])
    layout = check_case(reader, work, records, 'reference-vector', True, reference)
    assert layout['modules'] == layout['functions'] == layout['instructions'] == 1
    mutations = [(0, b'ZX00'), (4, struct.pack('<I', 99)),
                 (8, struct.pack('<I', len(reference) + 4)), (12, struct.pack('<I', 1)),
                 (16, struct.pack('<I', 0xffffffff)), (20, struct.pack('<I', 0xffffffff)),
                 (layout['padding'], b'\x01'), (layout['instruction'], b'\xff'),
                 (layout['instruction'] + 1, b'\xff'),
                 (layout['instruction'] + 2, b'\xff\xff'),
                 (layout['instruction'] + 2, b'\xfe\xff')]
    malformed = [reference[:offset] + replacement + reference[offset + len(replacement):]
                 for offset, replacement in mutations]
    for stop in range(len(reference)):
        data = bytearray(reference[:stop])
        if stop >= 12:
            struct.pack_into('<I', data, 8, stop)
        malformed.append(data)
    trailing = bytearray(reference + bytes(4))
    struct.pack_into('<I', trailing, 8, len(trailing))
    malformed.append(trailing)
    for index, data in enumerate(malformed):
        check_case(reader, work, records, f'malformed-framing-{index}', False, data)
    return len(malformed)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--root', type=Path, default=Path.cwd(), help='package or SDK root')
    parser.add_argument('--reader', type=Path, required=True, help='standalone zx01-check executable')
    parser.add_argument('--oracle', type=Path, required=True, help='standalone SSA oracle executable')
    parser.add_argument('--saved-image', type=Path, action='append', default=[],
                        help='existing real image to check without compiling or executing it')
    parser.add_argument('--fixtures', type=Path,
                        help='retain the binary corpus and expected results in a new/empty directory')
    args = parser.parse_args()
    root, reader, oracle = args.root.resolve(), args.reader.resolve(), args.oracle.resolve()
    inventory = verify_inventory(root)
    oracle_result = subprocess.run([str(oracle)], check=True, timeout=120,
                                   capture_output=True, text=True)
    sys.path.insert(0, str(root / 'tests/zx-image'))
    counts, records = {}, []
    retained = args.fixtures.resolve() if args.fixtures else None
    if retained:
        if retained.exists() and (not retained.is_dir() or any(retained.iterdir())):
            raise ValueError('fixture destination must be new or empty')
        retained.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='zx01-conformance-') as temporary:
        work = retained or Path(temporary)
        for name in ('descriptor', 'ssa', 'capability', 'memory_operand', 'signature', 'intrinsic'):
            fixture = importlib.import_module(name + '_fixtures')
            # No production mode, SDK build, host runtime or Node import is invoked.
            count = 0
            for case, valid, data in fixture.fixtures():
                check_case(reader, work, records, name + ':' + case, valid, data)
                count += 1
            counts[name] = count
        counts['malformed_framing'] = framing(
            reader, work, records, (root / 'docs/zx/image.md').read_text())
        if retained:
            (retained / 'manifest.json').write_text(
                json.dumps({'format': 1, 'files': records}, indent=2, sort_keys=True) + '\n')
    images = []
    for saved in args.saved_image:
        saved = saved.resolve()
        layout = invoke(reader, saved, True)
        images.append({'path': str(saved), 'sha256': hashlib.sha256(saved.read_bytes()).hexdigest(),
                       'layout': layout})
    print(json.dumps({'result': 'pass', 'scope': 'wire-framing-descriptors-ssa-capabilities-memory-signatures-intrinsics',
                      'fixtures': counts, 'oracle': oracle_result.stdout.strip(),
                      'inventory_sha256': inventory, 'saved_images': images},
                     sort_keys=True))


if __name__ == '__main__':
    main()
