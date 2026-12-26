"""Black-box structural tests for the native typed PDF object reader.

The oracle uses the inventory and independent hand-written PDF encodings. It
never loads SDK tables. Compare per-slot outputs in four separate objects,
including a type or choice violation when the declaration restricts values.
"""
from collections import defaultdict
from hashlib import sha256
import json
from pathlib import Path
import re
import subprocess

HERE = Path(__file__).resolve().parent
# Stream models from the PDF object tables. Encryption dictionary Length is a
# key size, not the byte count of a stream.
STREAMS = set('''3DStream AFEmbeddedFileStream CMapStream EmbeddedFileStream
FontFile FontFile2 FontFile3CIDType0 FontFile3OpenType FontFile3Type1 FontFileType1
FunctionType0 FunctionType4 HalftoneType10 HalftoneType16 HalftoneType6 ICCProfileStream
Metadata ObjectStream PatternType1 ShadingType4 ShadingType5 ShadingType6 ShadingType7
SoundObject Stream Thumbnail ToUnicodeCMapStream XObjectFormPS XObjectFormPSpassthrough
XObjectFormPrinterMark XObjectFormTrapNet XObjectFormType1 XObjectImage XObjectImageMask
XObjectImageSoftMask XRefStream'''.split())


def types(row):
    names = row['syntax'].partition(' (since ')[0].split(';')
    return [re.sub(r'^fn:\w+\([^,]+,(.*)\)$', r'\1', name) for name in names]


def specimen(kind, index, variant, choices):
    """PDF wire encoding, observed primitive kind and decoded value or size."""
    n = 2 + index + 71 * variant if variant < 3 else 11 + index
    if kind == 'name':
        value = choices[variant % len(choices)] if choices else f'Note {n}'
        return '/' + value.replace(' ', '#20'), 'name', value
    if kind == 'boolean':
        value = ('false', 'true')[n % 2]
        return value, 'boolean', value
    if kind in ('integer', 'bitmask'):
        return str(n), 'integer', str(n)
    if kind == 'number':
        return f'{n}.250', 'number', f'{n}.25'
    if kind == 'null':
        return 'null', 'null', 'null'
    if kind in ('string-byte', 'string'):
        return f'<00 aF {n:02X}>', 'string', f'00af{n:02x}'
    if kind == 'string-text':
        value = f'Café {n}'
        return '<feff' + value.encode('utf-16-be').hex() + '>', 'string', value
    if kind in ('date', 'string-ascii'):
        value = f'D:202403{1+n%28:02d}120000Z' if kind == 'date' else f'Section {n}'
        return '(' + value + ')', 'string', value
    if kind in ('matrix', 'rectangle'):
        values = f'1 0 0 1 {n} 4' if kind == 'matrix' else f'0 0 {n} 30'
        return '[' + values + ']', 'array', values
    if kind == 'array':
        return '[' + ' '.join(map(str, range(n))) + ']', 'array', str(n)
    if kind == 'dictionary':
        return '<< ' + ' '.join(f'/K{i} {i}' for i in range(1 + variant)) + ' >>', 'dictionary', str(1 + variant)
    if kind in ('name-tree', 'number-tree'):
        leaf = '/Names [(a) 3]' if kind == 'name-tree' else '/Nums [1 3]'
        limits = '/Limits [(a) (a)]' if kind == 'name-tree' else '/Limits [1 1]'
        return '<< ' + leaf + (' ' + limits if variant else '') + ' >>', 'dictionary', str(1 + bool(variant))
    if kind == 'stream':
        return f'<< /Length {n} >>\nstream\n' + 'X' * n + '\nendstream', 'stream', str(n)
    raise ValueError(kind)


def build_case(document, model, rows, constraints):
    slots = [row['id'].split('/')[1] for row in rows]
    array = slots[0] in ('0', '0*') or (slots == ['*'] and (model.startswith('ArrayOf') or model.endswith('Array')))
    expected = defaultdict(dict)
    objects = [None] * 4
    for variant in range(4):
        values = []
        # A second group checks stride and wildcard dispatch beyond the first element.
        repeated = [i for i, key in enumerate(slots) if key.endswith('*')] if array else []
        for pos, i in enumerate([*range(len(rows)), *repeated]):
            row, slot = rows[i], slots[i]
            key = str(pos) if array else ('LocalKey' if slot == '*' else slot)
            constraint = constraints.get(row['id'], {})
            # The fourth container omits fixed fields or reverses an explicit
            # reference constraint. Stream lengths must remain well-formed.
            if variant == 3 and not array and slot != '*' and not (model in STREAMS and key == 'Length'):
                reference = constraint.get('reference')
                if reference:
                    ref = 0
                    wire = 'true'
                    if reference == 'direct':
                        objects.append(b'true')
                        ref = len(objects) + 7
                        wire = f'{ref} 0 R'
                    values.append(f'/{key} {wire}')
                    record = [slot, 'reference', 'unknown', '', ref, 0]
                else:
                    record = [slot, 'missing' if constraint.get('required') else 'absent', 'null', '', 0, 0]
                expected[row['id']][variant + 8, key] = record
                continue
            choices = constraint.get('choices', [])
            valid = types(row)
            candidates = [t for t in valid if t != 'null'] or ['null']
            kind = candidates[variant % len(candidates)] if variant < 3 else candidates[0]
            wire, primitive, value = specimen(kind, pos, variant, choices)
            status = 'ok'
            if model in STREAMS and key == 'Length':
                wire = value = str(7 + variant)
            elif variant == 2:
                if choices:
                    wire, primitive, value, status = '/OutsideEnumeration', 'name', 'OutsideEnumeration', 'choice'
                elif 'boolean' not in valid:
                    wire, primitive, value, status = 'true', 'boolean', '', 'type'
                elif 'name' not in valid:
                    wire, primitive, value, status = '/Other', 'name', '', 'type'
                elif 'number' not in valid:
                    wire, primitive, value, status = '7.125', 'number', '', 'type'
                else:
                    # Exercise stream dispatch, including unions that exclude streams.
                    wire, primitive, value = specimen('stream', pos, variant, [])
                    if 'stream' not in valid:
                        value, status = '', 'type'
            if kind == 'null' and status == 'ok' and not array:
                # ISO 32000 treats a null dictionary value as an absent entry.
                status, value = 'absent', ''
            ref = 0
            if constraint.get('reference') == 'indirect' or primitive == 'stream':
                objects.append(wire.encode())
                ref = len(objects) + 7
                wire = f'{ref} 0 R'
            if variant == 1 and choices and len(choices) == 1 and constraint.get('reference') != 'direct' and not ref:
                # Keep a fixed name constant, change its representation to a reference.
                objects.append(wire.encode())
                ref = len(objects) + 7
                wire = f'{ref} 0 R'
            values.append(wire if array else f'/{key} {wire}')
            expected[row['id']][variant + 8, key] = [slot, status, primitive, value, ref, 0]
        body = ' '.join(values)
        if array:
            container = f'[{body}]'
        elif model in STREAMS:
            container = f'<< {body} >>\nstream\n' + 'x' * (7 + variant) + '\nendstream'
        else:
            container = f'<< {body} >>'
        objects[variant] = container.encode()
    return document('', extra=objects), expected


def measure(probe, document):
    inventory = json.loads((HERE / 'inventory.json').read_text())
    constraints = json.loads((HERE / 'constraints.json').read_text())
    models = defaultdict(list)
    for row in inventory['features']:
        if 'syntax' in row:
            models[row['category']].append(row)
    for model, rows in models.items():
        data, expected = build_case(document, model, rows, constraints)
        output = subprocess.check_output([probe, '--inspect', model], input=data, timeout=10)
        observed = {}
        for line in output.splitlines():
            number, key, *record = json.loads(line)
            if (number, key) in observed:
                raise ValueError(f'Duplicate field {model}/{key}')
            observed[number, key] = record
        for feature, variants in expected.items():
            failures = [f'{k}: expected {v!r}, got {observed.get(k)!r}' for k, v in variants.items()
                        if observed.get(k) != v]
            status = 'fail' if failures else 'pass'
            detail = '; '.join(failures) or '; '.join(f'{number}/{key} {record[1]} {record[2]} {record[3]}'
                                                     for (number, key), record in variants.items())
            yield dict(id='structure/' + feature, feature=feature, status=status,
                       backends={'c99/linux': status}, detail='Typed object read. ' + detail,
                       input_sha256=sha256(data).hexdigest())
