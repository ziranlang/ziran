"""Versioned specification links and independent spreadsheet fixture inventories."""
import gzip
import hashlib
import json
from pathlib import Path
import zipfile

HERE = Path(__file__).parent / 'formats'
PINS = HERE / 'office-pins.json'
FIXTURES = HERE / 'spreadsheets'
SOURCES = json.loads(PINS.read_text())
OFFICE = {
    'csv': ('rfc',),
    'tsv': ('iana',),
    'gnumeric': ('gnumeric.xsd',),
    'ods': ('odf1.html', 'odf2.html', 'odf3.html', 'schema.rng', 'manifest-schema.rng'),
    'xlsx': ('ecma1.zip', 'ecma2.zip', 'ecma4.zip'),
}
SPREADSHEETS = ('gnumeric', 'ods', 'xlsx')


def reference(name, source=0):
    pin = SOURCES[OFFICE[name][source]]
    return pin.get('definitions', pin['url'])


def parts(name):
    if name == 'gnumeric':
        return [FIXTURES / 'gnumeric.xml']
    return sorted((p for p in (FIXTURES / name).rglob('*') if p.is_file()),
                  key=lambda p: (p.name != 'mimetype', p))


def input_digest(name):
    # Pin authored parts separately from ZIP metadata and the local zlib version.
    hashes = {str(p.relative_to(FIXTURES)): hashlib.sha256(p.read_bytes()).hexdigest()
              for p in parts(name)}
    return hashlib.sha256(json.dumps(hashes, sort_keys=True).encode()).hexdigest()


def pack(name, target):
    if name == 'gnumeric':
        target.write_bytes(gzip.compress(parts(name)[0].read_bytes(), mtime=0))
        return
    with zipfile.ZipFile(target, 'w') as archive:
        for path in parts(name):
            entry = zipfile.ZipInfo(path.relative_to(FIXTURES / name).as_posix())
            archive.writestr(entry, path.read_bytes(), compress_type=zipfile.ZIP_STORED)


# Each row is a distinct observable contract in a named direction. Identifiers
# stay stable when labels change. No counts are inferred from SDK exports.
IMPORT = {
    'sheets': ['Costs & Tax', 'Notes'],
    'text': 'Café & <tea> 😀',
    'number': '12',
    'decimals': '12.00',
    'formula': ['=B1*2', '24'],
    'boolean': 'TRUE',
    'sparse': ['', '', 'tail'],
    'bold': [True, False],
    'merged': [1, 0, 1, 1],
    'hidden': [False, True],
    'second': 'Other sheet',
}
LABELS = {
    'sheets': 'Sheet names and order', 'text': 'Escaped Unicode text',
    'number': 'Numeric value', 'decimals': 'Two decimal places',
    'formula': 'Cell reference and multiplication', 'boolean': 'Boolean value',
    'sparse': 'Empty cells before G1', 'bold': 'Bold only on the heading',
    'merged': 'Merged range A2:B2', 'hidden': 'Hidden third row',
    'second': 'Second sheet content', 'index': 'Sheet name index',
    'mimetype': 'MIME stream at the start of the package',
    'manifest': 'Root and content manifest entries',
}
# Clause and line references identify the relevant representation. For example,
# a formula's expression and its value are checked together, never as two passes.
GNM = {
    'sheets': ('Sheets / Name', 183), 'text': ('ValueType 60', 1152),
    'number': ('ValueType 40', 1150), 'boolean': ('ValueType 20', 1148),
    'decimals': ('Style / Format', 587), 'formula': ('Cells / Cell', 1114),
    'sparse': ('Cell / Col and Row', 1128), 'bold': ('Style / Font', 504),
    'merged': ('MergedRegions', 1243), 'hidden': ('Col_Row / Hidden', 757),
    'second': ('Sheet / Cells', 219), 'index': ('SheetNameIndex', 168),
}
ODF = {
    'sheets': (1, '9.1.2', 'element-table_table'),
    'text': (1, '5.1.3', 'element-text_p'),
    'number': (1, '19.384', 'attribute-office_value'),
    'decimals': (1, '16.27.3', 'element-number_number'),
    'formula': (2, '6.4.4', 'Infix_Operator_MUL'),
    'boolean': (1, '19.367', 'attribute-office_boolean-value'),
    'sparse': (1, '19.675.3', 'attribute-table_number-columns-repeated_element-table_table-cell'),
    'bold': (1, '20.186', 'property-fo_font-weight'),
    'merged': (1, '19.676', 'attribute-table_number-columns-spanned'),
    'hidden': (1, '19.749', 'attribute-table_visibility'),
    'second': (1, '9.1.4', 'element-table_table-cell'),
    'mimetype': (3, '3.3', 'MIME_type_stream'),
    'manifest': (3, '4.3', 'element-manifest_file-entry'),
}
ECMA = {
    'sheets': '18.2.19', 'text': '18.4.8', 'number': '18.3.1.96',
    'decimals': '18.8.30', 'formula': '18.3.1.40', 'boolean': '18.3.1.4',
    'sparse': '18.3.1.4', 'bold': '18.8.2', 'merged': '18.3.1.54',
    'hidden': '18.3.1.73', 'second': '18.3.1.53',
}


def clause(name, key):
    if name == 'gnumeric':
        field, line = GNM[key]
        return field, f'{reference(name)}#L{line}'
    if name == 'ods':
        part, section, anchor = ODF[key]
        return f'Part {part} §{section}', reference(name, part - 1) + '#' + anchor
    return f'Part 1 §{ECMA[key]}', reference(name)


def inventory(name):
    export = dict(IMPORT, number=12.0, decimals=2, boolean=True, formula='=B1*2', merged='A2:B2')
    if name == 'gnumeric':
        export.update(index=IMPORT['sheets'], decimals='0.00')
    elif name == 'ods':
        export.update(mimetype=True, manifest=True, formula='=[.B1]*2')
    rows = []
    for direction, checks in [('Import', IMPORT), ('Export', export)]:
        for key, expected in checks.items():
            section, url = clause(name, key)
            rows.append(dict(id=f'{direction.lower()}-{key}', category=direction,
                             name=f'{LABELS[key]} · {section}', url=url, expected=expected))
    return rows
