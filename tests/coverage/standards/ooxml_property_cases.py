"""Read explicit properties in isolated OPC fragments, without inferring layout support."""
import ctypes as ct
from hashlib import sha256
import io
import json
from pathlib import Path
import subprocess
from xml.sax.saxutils import quoteattr
import zipfile

from ooxml_properties import DATA, ROOTS


class Value(ct.Structure):
    _fields_ = [('text', ct.c_void_p), ('number', ct.c_int64)]


KINDS = {'bool': 1, 'integer': 2, 'percent': 3, 'hex': 4, 'byte': 4, 'color': 4}


def expected(category, text):
    if category == 'bool':
        return int(text in ('true', '1', 'on'))
    if category == 'integer':
        return int(text)
    if category == 'percent':
        return int(text[:-1]) * 1000
    if category in ('hex', 'byte', 'color'):
        return int(text, 16)
    return 0


def package(name, strict, path, attr, value, fault=None):
    base, year = ('http://purl.oclc.org/ooxml/', '/') if strict else ('http://schemas.openxmlformats.org/', '/2006/')
    namespaces = {'w': 'wordprocessingml', 'p': 'presentationml', 'a': 'drawingml', 'c': 'drawingml'}
    declarations = ' xmlns:other="urn:foreign"' + ''.join(
        f' xmlns:x{k}="{base}{ns}{year}{"chart" if k == "c" else "main"}"' for k, ns in namespaces.items())
    rel = base + 'officeDocument' + year + 'relationships/'
    parts = {}
    root = path.split('/')[0]
    route = ROOTS[name][root]
    hops = route.split('/') if route else []
    ids = [f'link{i}' for i in range(len(hops))]
    folder = 'word' if name == 'docx' else 'ppt'
    main = 'w:document' if name == 'docx' else 'p:presentation'
    source = ''
    for index, kind in enumerate(['officeDocument', *hops]):
        target = f'{folder}/main.xml' if not index else f'part{index}.xml'
        rid = ids[index - 1] if index else 'entry'
        external = ' TargetMode="External"' if index and fault == 'external' else ''
        links = f'{folder}/_rels/{source}.rels' if source else '_rels/.rels'
        parts[links] = ('<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
                        f'<Relationship Id="{rid}" Type="{rel}{kind}" Target="{target}"{external}/></Relationships>')
        source = target.split('/')[-1]
        tag = main if not index else ('p:sldMaster' if kind == 'slideMaster' else 'p:sld')
        parts[f'{folder}/{source}'] = f'<x{tag}{declarations}/>'
    # Alias every namespace. The foreign attribute with the same local name must never win.
    key = ('x' if ':' in attr else '') + attr
    attrs = f' other:{attr.split(":")[-1]}="decoy"'
    if value is not None:
        attrs += f' {key}={quoteattr(value)}'
    tags = ['x' + tag for tag in path.split('/')]
    xml = ''.join('<' + t + (declarations if i == 0 else '') + (attrs if i == len(tags) - 1 else '') + '>'
                  for i, t in enumerate(tags)) + ''.join(f'</{t}>' for t in reversed(tags))
    parts[f'{folder}/{source}'] = xml + ('<' if fault == 'malformed' else '')
    stream = io.BytesIO()
    with zipfile.ZipFile(stream, 'w') as archive:
        for key, text in parts.items():
            archive.writestr(zipfile.ZipInfo(key), text.encode(), compress_type=zipfile.ZIP_DEFLATED)
    return stream.getvalue(), '/'.join(ids)


def measure(name, folder, sources, root, artifacts):
    library = Path(folder) / 'properties.so'
    subprocess.run(['cc', '-std=c99', '-O2', '-Wall', '-Wextra', '-Werror', '-fPIC', '-shared',
                    '-ffunction-sections', '-fdata-sections', '-Wl,--gc-sections', '-fvisibility=hidden',
                    *sources, '-x', 'c', '-', '-o', str(library)], cwd=root, check=True, text=True,
                   input='''#include "src/documents/ooxml.h"
#include <stdlib.h>
__attribute__((visibility("default")))
int read_value(const unsigned char *bytes, size_t n, const char *ids, const char *path,
               const char *attr, size_t index, int kind, OoxmlValue *value) {
    return ziran_ooxml_property(bytes, n, ids, path, attr, index, kind, value);
}
__attribute__((visibility("default"))) void dispose(void *text) { free(text); }
''')
    artifacts['properties'] = sha256(library.read_bytes()).hexdigest()
    native = ct.CDLL(str(library))
    native.read_value.argtypes = [ct.c_char_p, ct.c_size_t, ct.c_char_p, ct.c_char_p, ct.c_char_p,
                                  ct.c_size_t, ct.c_int, ct.POINTER(Value)]
    native.dispose.argtypes = [ct.c_void_p]
    native.dispose.restype = None

    def read(raw, ids, path, attr, category, occurrence=0):
        value = Value()
        status = native.read_value(raw, len(raw), ids.encode(), path.encode(), attr.encode(), occurrence,
                                   KINDS.get(category, 0), ct.byref(value))
        try:
            text = ct.string_at(value.text).decode() if value.text else None
            return status, text, value.number
        finally:
            native.dispose(value.text)

    for fault in ('external', 'malformed'):
        path = 'c:chartSpace/c:chart/c:plotArea/c:valAx/c:axPos'
        raw, ids = package(name, True, path, 'val', 'b', fault)
        if read(raw, ids, path, 'val', 'enum') != (-1, None, 0):
            raise ValueError(f'Accepted {fault} property part')
    for category, spelling, result in [('bool', 'off', 0), ('percent', '12.375%', 12375),
                                       ('percent', '75000', 75000), ('hex', 'ff00aa', 16711850),
                                       ('integer', '-340', -340), ('percent', '1%2%', None),
                                       ('bool', 'other', None), ('hex', 'ZZ', None), ('integer', '4x', None)]:
        raw, ids = package(name, False, path, 'val', spelling)
        wanted = (-1, None, 0) if result is None else (1, spelling, result)
        if read(raw, ids, path, 'val', category) != wanted:
            raise ValueError(f'Incorrect {category} conversion: {spelling}')
    with DATA.open() as cases:
        for suite, feature, path, attr, category, first, second in map(json.loads, cases):
            if suite != name:
                continue
            digest = sha256()
            actual, wanted = [], []
            for value in (first, second, None):
                raw, ids = package(name, feature.startswith('ecma1.'), path, attr, value)
                digest.update(sha256(raw).digest())
                actual.append(read(raw, ids, path, attr, category))
                wanted.append((1, value, expected(category, value)) if value is not None else (0, None, 0))
                if value == first:
                    actual.append(read(raw, ids, path, attr, category, 1))
                    wanted.append((0, None, 0))
                    actual.append(read(raw, ids, path + '/a:ext', attr, category))
                    wanted.append((0, None, 0))
            if feature in artifacts or digest.hexdigest() in artifacts.values():
                raise ValueError(f'Duplicate property evidence: {feature}')
            artifacts[feature] = digest.hexdigest()
            state = 'pass' if actual == wanted else 'fail'
            yield dict(id=feature, feature=feature, status=state, backends={'c99/native': state},
                       detail=f'Explicit {category} at {path}/@{attr}\nExpected {wanted!r}\nObserved {actual!r}')
