"""Single-change probes on the pinned packages, each with a workbook oracle."""
import zipfile

DATA = 'xl/worksheets/data.xml'
STYLES = 'xl/styles.xml'
STRINGS = 'xl/sharedStrings.xml'
XLSX = {
    'CT_Sheet/attribute:name': ('xl/workbook.xml', 'name="Notes"', 'name="Memo"', 'sheets', ['Costs & Tax', 'Memo']),
    'CT_Cell/attribute:r': (DATA, 'r="G1"', 'r="F1"', 'sparse', ['', 'tail', '']),
    'CT_Cell/attribute:s': (DATA, 's="2"', 's="0"', 'decimals', '12'),
    'CT_Cell/attribute:t': (DATA, 't="b"', 't="n"', 'boolean', '1'),
    'CT_Cell/element:v': (DATA, '<v>12</v>', '<v>19</v>', 'number', '19'),
    'CT_Cell/element:f': (DATA, 'B1*2', 'B1+5', 'formula', ['=B1+5', '17']),
    'CT_Cell/element:is': ('xl/worksheets/notes.xml', 'Other sheet', 'Inline &amp; Co', 'second', 'Inline & Co'),
    'CT_Row/attribute:hidden': (DATA, 'hidden="1"', 'hidden="0"', 'hidden', [False, False]),
    'CT_Row/element:c': (DATA, '<c r="G1" t="s"><v>0</v></c>', '', 'sparse', ['', '', '']),
    'CT_MergeCell/attribute:ref': (DATA, 'A2:B2', 'A2:C2', 'merged', [1, 0, 1, 2]),
    'CT_Font/element:b': (STYLES, '<b/>', '', 'bold', [False, False]),
    'CT_Xf/attribute:fontId': (STYLES, 'fontId="1"', 'fontId="0"', 'bold', [False, False]),
    'CT_Xf/attribute:numFmtId': (STYLES, 'numFmtId="2"', 'numFmtId="1"', 'decimals', '12'),
    'CT_Rst/element:t': (STRINGS, '<t>tail</t>', '<t>last</t>', 'sparse', ['', '', 'last']),
    'CT_Sst/element:si': (STRINGS, '<si><t>tail</t></si>', '<si><r><t>end</t></r></si>', 'sparse', ['', '', 'end']),
}
ODS = {
    'table-table-attlist/attribute:table:name': ('table:name="Notes"', 'table:name="Memo"', 'sheets', ['Costs & Tax', 'Memo']),
    'table-table-cell-attlist/attribute:table:formula': ('[.B1]*2', '[.B1]+5', 'formula', ['=B1+5', '17']),
    'table-table-cell-attlist/attribute:table:number-columns-repeated': ('number-columns-repeated="2"', 'number-columns-repeated="1"', 'sparse', ['', 'tail', '']),
    'table-table-cell-attlist/attribute:table:style-name': ('table:style-name="amount"', '', 'decimals', '12'),
    'table-table-cell-attlist-extra/attribute:table:number-columns-spanned': ('number-columns-spanned="2"', 'number-columns-spanned="3"', 'merged', [1, 0, 1, 2]),
    'table-table-row-attlist/attribute:table:visibility': ('visibility="collapse"', 'visibility="visible"', 'hidden', [False, False]),
    'common-decimal-places-attlist/attribute:number:decimal-places': ('decimal-places="2"', 'decimal-places="3"', 'decimals', '12.000'),
    'common-value-and-type-attlist/attribute:office:boolean-value': ('boolean-value="true"', 'boolean-value="false"', 'boolean', 'FALSE'),
    'common-value-and-type-attlist/attribute:office:value': ('office:value="12"', 'office:value="19"', 'number', '19'),
    'style-text-properties-attlist/attribute:fo:font-weight': ('font-weight="bold"', 'font-weight="normal"', 'bold', [False, False]),
    'text-p/element:text:p': ('<text:p>Other sheet</text:p>', '<text:p>One</text:p><text:p>Two</text:p>', 'second', 'One\nTwo'),
    'table-table-cell/element:table:table-cell': ('<table:table-cell table:number-columns-repeated="2"/>', '', 'sparse', ['tail', '', '']),
}


def probes(name):
    if name == 'ods':
        for key, case in ODS.items():
            yield 'schema.rng/' + key, ('content.xml', *case)
    if name == 'xlsx':
        for part in ('ecma1', 'ecma4'):
            for key, case in XLSX.items():
                yield part + '.zip/sml.xsd/' + key, case


def package(name, key, case, path):
    import office
    member, old, new, _, _ = case
    with zipfile.ZipFile(path, 'w') as out:
        for source in office.parts(name):
            part = source.relative_to(office.FIXTURES / name).as_posix()
            data = source.read_bytes()
            if part == member:
                if data.count(old.encode()) != 1:
                    raise ValueError(f'{key}: expected one mutation site')
                data = data.replace(old.encode(), new.encode())
                if key.endswith('attribute:table:number-columns-spanned'):
                    data = data.replace(b'<table:covered-table-cell/>', b'<table:covered-table-cell/>' * 2)
            if key.startswith('ecma1.'):
                data = data.replace(b'http://schemas.openxmlformats.org/spreadsheetml/2006/main',
                                    b'http://purl.oclc.org/ooxml/spreadsheetml/main')
                data = data.replace(b'http://schemas.openxmlformats.org/officeDocument/2006/relationships',
                                    b'http://purl.oclc.org/ooxml/officeDocument/relationships')
            out.writestr(zipfile.ZipInfo(part), data, compress_type=(zipfile.ZIP_STORED if part == 'mimetype'
                                                                    else zipfile.ZIP_DEFLATED))
