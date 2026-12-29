"""Exercise namespace dispatch and model changes in the portable C99 reader.

Use the module's consumer that prints evaluated cells, styles, geometry, objects,
printing settings and converted chart data. Neither ZIP nor source XML bytes are
part of this comparison. A failed open can never stand in for a changed model.
"""
from functools import lru_cache
from hashlib import sha256
import io
import json
from pathlib import Path
import subprocess
import zipfile

from lxml import etree as ET

import spreadsheet_variants as variants

BACKEND = 'c99/spreadsheet'
MODULE = variants.DOCUMENTS.parents[1]
CLIENT = MODULE / 'tests/files.c'


def manifest(name):
    return Path(__file__).with_name(f'spreadsheet_{name}.jsonl')


def cases(name):
    with manifest(name).open() as rows:
        for line in rows:
            row = json.loads(line)
            yield (row['source'], row['part'], row['node'], row['attribute'], row['field'],
                   row['change'], row['features'])


def inputs(name):
    return [CLIENT, Path(__file__), Path(variants.__file__), manifest(name),
            *sorted(variants.DOCUMENTS.glob('*.' + name))]


def compile_reader(scratch):
    program = scratch / 'workbook-model'
    formula, archive = MODULE.parent / 'formula', MODULE.parent / 'zip'
    sources = [CLIENT, *sorted(p for p in MODULE.glob('*.c') if p.name != 'workbook.c'),
               *(formula / f'{unit}.c' for unit in ('value', 'typed', 'parse', 'evaluate', 'format', 'rewrite')),
               *sorted((formula / 'functions').glob('*.c')),
               *(archive / f'{unit}.c' for unit in ('archive', 'build', 'codecs', 'deflate'))]
    subprocess.run([Path(__file__).resolve().parents[3] / 'tests/standalone-cc', '-std=c99', '-O1', *sources, '-lm', '-o', program], check=True, timeout=180)
    return program


def package(parts):
    data = io.BytesIO()
    with zipfile.ZipFile(data, 'w') as archive:
        for name, content in parts.items():
            archive.writestr(zipfile.ZipInfo(name), content)
    return data.getvalue()


def edits(data, index, attribute):
    root = ET.fromstring(data)
    node = list(root.iter())[index]
    name = ET.QName(attribute or node.tag).localname
    foreign = '{urn:ziran:unrelated}' + name
    if attribute:
        value = node.attrib.pop(attribute)
        absent = ET.tostring(root)
        node.set(foreign, value)
        ignored = ET.tostring(root)
    else:
        node.tag = foreign
        ignored = ET.tostring(root)
        node.getparent().remove(node)
        absent = ET.tostring(root)
    return name, absent, ignored


def difference(left, right):
    """First changed model record and a readable window around its changed value."""
    for i, (a, b) in enumerate(zip(left, right)):
        if a != b:
            break
    else:
        i = min(len(left), len(right))
    start = left.rfind(b'\n', 0, i) + 1
    kind = left[start:start + 12].split(b' ', 1)[0].split(b'\n', 1)[0]
    if kind.startswith(b'<'):
        kind = b'workbook XML'
    # A filter may contain multiple conditions. Compare the full expression
    # when removing its range, including the column, operators and operands.
    end = i + 36
    if kind == b'sheet' and left.startswith(b'Filters><gnm:Filter ', i):
        closing = b'</gnm:Filters>'
        end = left.index(closing, i) + len(closing)
    return [s.decode('utf-8', 'replace') for s in
            (kind, left[max(start, i - 30):i], left[i:end], right[i:i + 36])]


def observe(program, path, data):
    path.write_bytes(data)
    output = subprocess.check_output([program, path], timeout=10)
    if not output.startswith(b'book '):
        raise ValueError(f'{path}: workbook did not open: {output[:180]!r}')
    return output


def execute(name, scratch, results, artifacts):
    program = compile_reader(scratch)
    artifacts['workbook-model'] = sha256(program.read_bytes()).hexdigest()
    path = scratch / f'model.{name}'

    @lru_cache(maxsize=2)
    def document(source, strict):
        return variants.parts_for(source, strict)

    @lru_cache(maxsize=8)
    def baseline(source, strict, member):
        parts = document(source, strict)
        normalized = ET.tostring(ET.fromstring(parts[member]))
        data = package({**parts, member: normalized})
        return observe(program, path, data), sha256(data).digest()

    for source, member, index, attr, field, expected, features in cases(name):
        strict = features[0].startswith('ecma1.')
        parts = document(source, strict)
        actual, absent, foreign = edits(parts[member], index, attr)
        if field != actual:
            raise ValueError(f'{source}/{member}: expected {field}, found {actual}')
        original, original_hash = baseline(source, strict, member)
        removed = package({**parts, member: absent})
        unrelated = package({**parts, member: foreign})
        omitted = observe(program, path, removed)
        ignored = observe(program, path, unrelated)
        observed = difference(original, omitted)
        passed = original != omitted and ignored == omitted and observed == expected
        state = 'pass' if passed else 'fail'
        digest = sha256(original_hash + sha256(removed).digest() + sha256(unrelated).digest()).hexdigest()
        detail = (f'{source} / {member} · XML node {index} · {"@" if attr else ""}{field}\n'
                  f'Expected model change {expected!r}\nObserved {observed!r}\n'
                  f'Foreign namespace matches omission: {ignored == omitted}')
        for key in features:
            artifacts[key] = digest
            results.append(dict(id=key, feature=key, status=state, backends={BACKEND: state}, detail=detail))
