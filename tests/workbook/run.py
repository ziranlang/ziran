#!/usr/bin/env python3
"""Check native spreadsheet imports and saves with authored inputs and independent XML/CSV reads."""
import argparse
import csv
import gzip
import io
import json
import os
from pathlib import Path
import shlex
import subprocess
import tempfile
import xml.etree.ElementTree as ET
from xml.sax.saxutils import escape
import zipfile

ROOT = Path(__file__).resolve().parents[2]
VALUES = [['alpha', '2'], ['comma,quote"', '3']]
MAIN = 'http://schemas.openxmlformats.org/spreadsheetml/2006/main'
OFFICE = 'urn:oasis:names:tc:opendocument:xmlns:office:1.0'
TABLE = 'urn:oasis:names:tc:opendocument:xmlns:table:1.0'
TEXT = 'urn:oasis:names:tc:opendocument:xmlns:text:1.0'


def fixtures(directory):
    paths = {kind: directory / ('input.' + kind) for kind in ('csv', 'ods', 'xlsx', 'gnumeric')}
    paths['csv'].write_text('alpha,2\r\n"comma,quote""",3\r\n')
    cells = ''.join(f'<gnm:Cell Row="{r}" Col="{c}" ValueType="{40 if c else 60}">{escape(value)}</gnm:Cell>'
                    for r, row in enumerate(VALUES) for c, value in enumerate(row))
    paths['gnumeric'].write_text('<?xml version="1.0"?><gnm:Workbook xmlns:gnm="http://www.gnumeric.org/v10.dtd"><gnm:Version Epoch="1" Major="12" Minor="57" Full="1.12.57"/><gnm:SheetNameIndex><gnm:SheetName>Sheet1</gnm:SheetName></gnm:SheetNameIndex><gnm:Sheets><gnm:Sheet><gnm:Name>Sheet1</gnm:Name><gnm:MaxCol>1</gnm:MaxCol><gnm:MaxRow>1</gnm:MaxRow><gnm:Cells>' + cells + '</gnm:Cells></gnm:Sheet></gnm:Sheets></gnm:Workbook>')
    rows = ''.join('<table:table-row>' + ''.join(
        (f'<table:table-cell office:value-type="float" office:value="{v}"><text:p>{v}</text:p></table:table-cell>' if c else
         f'<table:table-cell office:value-type="string"><text:p>{escape(v)}</text:p></table:table-cell>')
        for c, v in enumerate(row)) + '</table:table-row>' for row in VALUES)
    with zipfile.ZipFile(paths['ods'], 'w') as archive:
        archive.writestr('mimetype', 'application/vnd.oasis.opendocument.spreadsheet')
        archive.writestr('META-INF/manifest.xml', '<manifest:manifest xmlns:manifest="urn:oasis:names:tc:opendocument:xmlns:manifest:1.0" manifest:version="1.2"><manifest:file-entry manifest:full-path="/" manifest:media-type="application/vnd.oasis.opendocument.spreadsheet"/><manifest:file-entry manifest:full-path="content.xml" manifest:media-type="text/xml"/></manifest:manifest>')
        archive.writestr('content.xml', f'<office:document-content xmlns:office="{OFFICE}" xmlns:table="{TABLE}" xmlns:text="{TEXT}" office:version="1.2"><office:body><office:spreadsheet><table:table table:name="Sheet1">{rows}</table:table></office:spreadsheet></office:body></office:document-content>')
    rows = ''.join(f'<row r="{r+1}">' + ''.join(
        f'<c r="{chr(65+c)}{r+1}"><v>{v}</v></c>' if c else
        f'<c r="A{r+1}" t="inlineStr"><is><t>{escape(v)}</t></is></c>'
        for c, v in enumerate(row)) + '</row>' for r, row in enumerate(VALUES))
    with zipfile.ZipFile(paths['xlsx'], 'w') as archive:
        archive.writestr('[Content_Types].xml', '<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types"><Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/><Default Extension="xml" ContentType="application/xml"/><Override PartName="/xl/workbook.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml"/><Override PartName="/xl/worksheets/sheet1.xml" ContentType="application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml"/></Types>')
        archive.writestr('_rels/.rels', '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships"><Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" Target="xl/workbook.xml"/></Relationships>')
        archive.writestr('xl/workbook.xml', f'<workbook xmlns="{MAIN}" xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships"><sheets><sheet name="Sheet1" sheetId="1" r:id="rId1"/></sheets></workbook>')
        archive.writestr('xl/_rels/workbook.xml.rels', '<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships"><Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet" Target="worksheets/sheet1.xml"/></Relationships>')
        archive.writestr('xl/worksheets/sheet1.xml', f'<worksheet xmlns="{MAIN}"><sheetData>{rows}</sheetData></worksheet>')
    return paths


def independent_read(path):
    if path.suffix == '.csv':
        return list(csv.reader(io.StringIO(path.read_text(), newline='')))
    if path.suffix == '.gnumeric':
        data = path.read_bytes()
        document = ET.fromstring(gzip.decompress(data) if data[:2] == b'\x1f\x8b' else data)
        cells = { (int(node.attrib['Row']), int(node.attrib['Col'])): node.text or ''
                  for node in document.iter() if node.tag.split('}')[-1] == 'Cell' }
        return [[cells.get((r, c), '') for c in range(2)] for r in range(2)]
    with zipfile.ZipFile(path) as archive:
        assert archive.read('mimetype') == b'application/vnd.oasis.opendocument.spreadsheet'
        document = ET.fromstring(archive.read('content.xml'))
    rows = document.findall(f'.//{{{TABLE}}}table-row')[:2]
    result = []
    for row in rows:
        fields = []
        for cell in row.findall(f'{{{TABLE}}}table-cell'):
            value = cell.attrib.get(f'{{{OFFICE}}}value')
            if value is None:
                value = '\n'.join(''.join(p.itertext()) for p in cell.findall(f'{{{TEXT}}}p'))
            fields.extend([value] * min(2, int(cell.attrib.get(f'{{{TABLE}}}number-columns-repeated', '1'))))
        result.append(fields[:2])
    return result


def styled_ods(path):
    """Add a number style that needs both mandatory and optional decimal places."""
    target = path.with_name('precision.ods')
    style = 'urn:oasis:names:tc:opendocument:xmlns:style:1.0'
    number = 'urn:oasis:names:tc:opendocument:xmlns:datastyle:1.0'
    definitions = '''<office:automatic-styles>
      <number:number-style style:name="Decimals"><number:number number:min-integer-digits="1"
        number:decimal-places="4" number:min-decimal-places="2" number:grouping="true"/></number:number-style>
      <style:style style:name="Amount" style:family="table-cell" style:data-style-name="Decimals"/>
    </office:automatic-styles>'''
    with zipfile.ZipFile(path) as source, zipfile.ZipFile(target, 'w') as archive:
        for name in source.namelist():
            data = source.read(name)
            if name == 'content.xml':
                data = data.decode().replace('<office:document-content ',
                                             f'<office:document-content xmlns:style="{style}" xmlns:number="{number}" ')
                data = data.replace('<office:body>', definitions + '<office:body>')
                data = data.replace('office:value-type="float"', 'table:style-name="Amount" office:value-type="float"')
            archive.writestr(name, data)
    return target


def check_native(binary, directory, env):
    paths = fixtures(directory)

    def invoke(*args):
        return subprocess.run([binary, *args], check=True, env=env, timeout=30,
                              stdout=subprocess.PIPE).stdout

    def read(path):
        return list(csv.reader(io.StringIO(invoke(path).decode(), newline='')))

    for kind, path in paths.items():
        actual = read(path)
        if actual != VALUES:
            raise ValueError(f'{kind} import: {actual!r}')
        print(f'{kind} import OK')
    for kind in ('csv', 'ods', 'gnumeric'):
        output = directory / ('output.' + kind)
        invoke(paths['csv'], output)
        actual = independent_read(output)
        if actual != VALUES or read(output) != VALUES:
            raise ValueError(f'{kind} save/reopen: {actual!r}')
        if kind == 'csv' and output.read_bytes() != invoke(paths['csv']):
            raise ValueError('First-sheet save differs from csvText()')
        print(f'{kind} independent save and reopen OK')
    source = styled_ods(paths['ods'])
    saved = directory / 'saved.ods'
    invoke(source, saved)
    # Cell styles may reference number definitions in either XML part.
    with zipfile.ZipFile(saved) as archive:
        content, styles = (ET.fromstring(archive.read(part)) for part in ('content.xml', 'styles.xml'))
    number = '{urn:oasis:names:tc:opendocument:xmlns:datastyle:1.0}'
    style = '{urn:oasis:names:tc:opendocument:xmlns:style:1.0}'
    definitions = {node.get(style + 'name'): node for part in (styles, content)
                   for node in part.iter(number + 'number-style')}
    cell_styles = {node.get(style + 'name'): node for part in (styles, content)
                   for node in part.iter(style + 'style') if node.get(style + 'family') == 'table-cell'}
    values = [node for node in content.iter(f'{{{TABLE}}}table-cell') if node.get(f'{{{OFFICE}}}value')]
    if len(values) != 2 or independent_read(saved) != VALUES or read(saved) != read(source):
        raise ValueError('ODS styled cell values lost')
    for cell in values:
        key = cell.attrib[f'{{{TABLE}}}style-name']
        pattern = definitions[cell_styles[key].attrib[style + 'data-style-name']]
        places = pattern.find(number + 'number').attrib
        if (places.get(number + 'min-decimal-places'), places.get(number + 'decimal-places')) != ('2', '4'):
            raise ValueError(f'ODS decimal precision lost: {places!r}')
    print('ODS required and optional decimal places OK')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--support-prefix', type=Path)
    args = parser.parse_args()
    env = dict(os.environ)
    if args.support_prefix:
        paths = [str(p) for p in args.support_prefix.rglob('pkgconfig')]
        env['PKG_CONFIG_PATH'] = os.pathsep.join([*paths, env.get('PKG_CONFIG_PATH', '')])
    provider = json.loads((ROOT / 'modules/gnumeric/native.json').read_text())['native']
    flags = shlex.split(subprocess.check_output(['pkg-config', '--cflags', '--libs', *provider['packages']], env=env, text=True))
    # Let Make expand the shared runtime lists, including the desktop host.
    recipe = '.PHONY: workbook-sources\nworkbook-sources:\n\t@echo $(ZX_CORE) $(ZX_POSIX_HOST) $(ZX_JSON_HOST)\n'
    sources = subprocess.check_output(['make', '-s', '--no-print-directory', '-f', 'Makefile',
                                       '-f', '-', 'workbook-sources'], input=recipe, cwd=ROOT,
                                      env=env, text=True).split()
    sources += ['src/zx/execute.c', *('modules/gnumeric/' + p for p in provider['sources']), 'tests/workbook/probe.c']
    with tempfile.TemporaryDirectory(prefix='ziran-workbook-') as temporary:
        directory = Path(temporary)
        (directory / 'ziran').symlink_to(ROOT / 'modules', target_is_directory=True)
        core, binary = directory / 'core', directory / 'probe'
        subprocess.run(['tests/standalone-cc', '-std=c99', '-pedantic-errors', '-Wall', '-Wextra', '-Werror',
                        '-I', directory, 'tests/workbook/core.c', '-o', core], cwd=ROOT, env=env, check=True)
        subprocess.run([core], check=True)
        subprocess.run(['cc', '-std=gnu11', '-O1', '-Isrc', *sources, *flags, '-lm', '-ldl', '-o', binary], cwd=ROOT, env=env, check=True)
        check_native(binary, directory, env)


if __name__ == '__main__':
    main()
