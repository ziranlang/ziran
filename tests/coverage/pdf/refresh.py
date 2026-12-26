"""Regenerate the PDF reader inventory from the pinned Arlington release tree."""
from hashlib import sha256
from io import BytesIO
import json
from pathlib import Path
import sys
from urllib.request import urlopen
from zipfile import ZipFile

REV = '2120429bd7cc19e9af34cf135635bb96f9e9c4ba'
PROJECT = 'pdf-association/arlington-pdf-model'
URL = f'https://codeload.github.com/{PROJECT}/zip/{REV}'
DIGEST = 'a991201c674d85e01fa9080016f8f1d2e7facfac51c4968ad1d3c18bbd69ac2e'
REFERENCE = 'https://pdfa.org/resource/iso-32000-2/'
# ISO 32000-2 Annex A, including the compatibility and Type 3 font operators.
OPERATORS = {
    'Graphics state': 'q Q cm w J j M d ri i gs',
    'Paths': 'm l c v y h re S s f F f* B B* b b* n W W*',
    'Text': '''BT ET Tc Tw Tz TL Tf Tr Ts Td TD Tm T* Tj TJ ' "''',
    'Type 3 fonts': 'd0 d1',
    'Color': 'CS cs SC SCN sc scn G g RG rg K k sh',
    'Images and XObjects': 'BI ID EI Do',
    'Marked content': 'MP DP BMC BDC EMC',
    'Compatibility': 'BX EX',
}
BEHAVIOR = {
    'invalid': 'Reject non-PDF input', 'range': 'Reject a page past the end',
    'edge': 'Bound raster dimensions', 'order': 'Follow page sequence, not object order',
    'text': 'Extract visible page text', 'flate': 'Decode a Flate content stream',
    'inherited': 'Inherit page dimensions', 'background': 'White page background',
    'aspect': 'Scale a landscape page to the requested long edge',
}


def structural_constraints(data):
    # Keep independently sourced fixture constraints outside the SDK. The
    # behavioral oracle uses the published inventory for the type alternatives.
    if sha256(data).hexdigest() != DIGEST:
        raise ValueError('Arlington archive digest changed')
    cases = {}
    with ZipFile(BytesIO(data)) as archive:
        for path in sorted(archive.namelist()):
            if '/tsv/latest/' not in path or not path.endswith('.tsv'):
                continue
            for line in archive.read(path).decode('utf-8-sig').splitlines()[1:]:
                key, kind, _, _, required, indirect, _, _, possible, *_ = line.split('\t')
                spec = {}
                if required == 'TRUE':
                    spec['required'] = True
                if indirect in {'TRUE', 'fn:MustBeDirect()'}:
                    spec['reference'] = 'indirect' if indirect == 'TRUE' else 'direct'
                if kind == 'name' and possible.startswith('[') and possible.endswith(']'):
                    values = possible[1:-1].split(',')
                    if all(v and all(c.isascii() and (c.isalnum() or c in '._+-') for c in v) for v in values):
                        spec['choices'] = values
                if spec:
                    cases[f'{Path(path).stem}/{key}'] = spec
    return cases


def build(data):
    if sha256(data).hexdigest() != DIGEST:
        raise ValueError('Arlington archive digest changed')
    features = []
    with ZipFile(BytesIO(data)) as archive:
        for path in sorted(archive.namelist()):
            if '/tsv/latest/' not in path or not path.endswith('.tsv'):
                continue
            table = Path(path).stem
            url = f'https://github.com/{PROJECT}/blob/{REV}/tsv/latest/{table}.tsv'
            lines = archive.read(path).decode('utf-8-sig').splitlines()
            if not lines[0].startswith('Key\tType\t'):
                raise ValueError(path)
            for number, line in enumerate(lines[1:], 2):
                key, kind, since, *_ = line.split('\t')
                features.append(dict(id=f'{table}/{key}', name=f'{table} / {key}',
                                     category=table, syntax=f'{kind} (since {since})',
                                     url=f'{url}#L{number}'))
    for group, ops in OPERATORS.items():
        for op in ops.split():
            features.append(dict(id='operator/' + op, name=op, category=group, url=REFERENCE))
    for key, label in BEHAVIOR.items():
        features.append(dict(id='reader/' + key, name=label, category='Reader', url=REFERENCE))
    if len(features) != len({f['id'] for f in features}):
        raise ValueError('Duplicate PDF feature')
    source = dict(name='PDF Association Arlington PDF Model, all latest TSV keys',
                  version='PDF 2.0 · Arlington ' + REV[:12], license='Apache-2.0',
                  url=URL, sha256=DIGEST, definitions=REFERENCE)
    return {'$schema': '../inventory.schema.json', 'suite': 'pdf', 'sources': [source],
            'features': features, 'excluded': []}


if __name__ == '__main__':
    data = Path(sys.argv[1]).read_bytes() if len(sys.argv) > 1 else urlopen(URL, timeout=120).read()
    inventory = build(data)
    Path(__file__).with_name('constraints.json').write_text(json.dumps(structural_constraints(data), indent=2) + '\n')
    Path(__file__).with_name('inventory.json').write_text(json.dumps(inventory, indent=2, ensure_ascii=False) + '\n')
    print(len(inventory['features']), 'PDF features')
