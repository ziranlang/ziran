"""Check remaining XLSX declarations using isolated Strict, OPC and Transitional XML.

Regenerate the independent XMLSchema examples with this script and the directory
containing the three ZIPs pinned by office.SOURCES. Normal runs are offline.
"""
import ctypes as ct
import gzip
from hashlib import sha256
import json
from pathlib import Path
import subprocess
import sys
import tempfile

from lxml import etree as ET

import office
import ooxml_fragments as fragments
import spreadsheet_cases
import spreadsheet_model
import spreadsheet_xsd

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
DATA = HERE / 'spreadsheet_fragments.jsonl.gz'


def remaining():
    inventory = json.loads((HERE.parent / 'xlsx/inventory.json').read_text())
    keys = {row['id'] for row in inventory['features']}
    keys -= {row['id'] for row in office.inventory('xlsx')}
    keys -= {key for key, _ in spreadsheet_cases.probes('xlsx')}
    keys -= {key for *_, group in spreadsheet_model.cases('xlsx') for key in group}
    with gzip.open(spreadsheet_xsd.DATA, 'rt') as placements:
        keys -= {json.loads(line)[0] for line in placements}
    return keys


def refresh(cache):
    wanted = remaining()
    rows = {}
    for edition in office.OFFICE['xlsx']:
        with tempfile.TemporaryDirectory() as tmp:
            folder = Path(tmp)
            fragments.unpack(cache, edition, folder)
            parts = fragments.prepare(folder, edition, include_sml=True)
            model = fragments.Examples(folder, parts, ('xml',), validate=False)
            model.remaining = wanted
            check = ET.XMLSchema(file=str(folder / 'master.xml'))
            errors = {}
            for key, example in model.fixtures(edition, check):
                if isinstance(example, str):
                    errors.setdefault(example, key)
                else:
                    rows[key] = example
            for error, key in list(errors.items())[:12]:
                print(key, error[:240])
            print(edition, len(rows), 'cumulative examples,', len(errors), 'distinct errors')
    if rows.keys() != wanted:
        raise ValueError(f'{len(wanted - rows.keys())} missing cases: {sorted(wanted - rows.keys())[:5]}')
    with gzip.GzipFile(DATA, 'wb', mtime=0) as out:
        for key in sorted(rows):
            out.write((json.dumps([key, *rows[key]], separators=(',', ':')) + '\n').encode())


def inputs():
    documents = ROOT / 'src/documents'
    return [Path(__file__), DATA, Path(fragments.__file__), HERE / 'ooxml_structure.py',
            HERE / 'ooxml_models.py', documents / 'ooxml_models.h', ROOT / 'modules/text/regex.h',
            documents / 'ooxml_fragment.c', documents / 'ooxml_fragment.h']


def build(folder, artifacts, suite="xlsx"):
    flags = ["-DGNUMERIC_MODELS"] if suite == "gnumeric" else []
    library = Path(folder) / f'{suite}-fragments.so'
    exports = Path(folder) / f'{suite}-fragments.map'
    exports.write_text('{ global: ooxml_check_fragment; local: *; };')
    subprocess.run(['cc', *flags, '-std=c99', '-O2', '-Wall', '-Wextra', '-Werror', '-fPIC',
                    '-ffunction-sections', '-fdata-sections', '-shared', '-Wl,--gc-sections,-z,defs',
                    f'-Wl,--version-script={exports}', 'src/documents/ooxml_fragment.c',
                    'modules/spreadsheet/xml.c', '-o', str(library)], cwd=ROOT, check=True)
    artifacts[f'{suite}-fragment-reader'] = sha256(library.read_bytes()).hexdigest()
    check = ct.CDLL(str(library)).ooxml_check_fragment
    check.argtypes = [ct.c_char_p, ct.c_char_p, ct.c_char_p, ct.c_size_t]
    check.restype = ct.c_int
    return check


def compare(check, wanted, results, artifacts, data=DATA, label="XLSX"):
    pending = set(wanted)
    digests = set()
    with gzip.open(data, 'rt') as stream:
        for line in stream:
            feature, uri, category, name, positive, negative = json.loads(line)
            if feature not in pending:
                raise ValueError(f'Unexpected or duplicate {label} fragment {feature}')
            pending.remove(feature)
            samples = [positive.encode(), negative.encode()]
            digest = sha256(b''.join(sha256(raw).digest() for raw in samples)).hexdigest()
            if digest in digests or positive == negative:
                raise ValueError(f'Duplicate {label} fragment evidence for {feature}')
            digests.add(digest)
            actual = [check(uri.encode(), name.encode(), raw, len(raw)) for raw in samples]
            state = 'pass' if actual == [1, 0] else 'fail'
            key = feature + '/fragment'
            artifacts[key] = digest
            detail = (f'{label} XML fragment for {category} {name} in {uri}. '
                      f'XMLSchema expected [1, 0] (valid, invalid). Native reader observed {actual}.')
            results.append(dict(id=key, feature=feature, status=state, backends={'c99/native': state}, detail=detail))
    if pending:
        raise ValueError(f'Missing {label} fragment examples for {sorted(pending)[:5]}')


def execute(folder, inventory, results, artifacts):
    wanted = {r['id'] for r in inventory['features']} - {r['feature'] for r in results}
    compare(build(folder, artifacts), wanted, results, artifacts)


if __name__ == '__main__':
    refresh(Path(sys.argv[1]))
