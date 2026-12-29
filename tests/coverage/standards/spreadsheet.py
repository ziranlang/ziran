"""Observe a native ZX client and independently inspect the files it writes."""
import gzip
from hashlib import sha256
import io
import json
import os
from pathlib import Path
import subprocess
import xml.etree.ElementTree as ET
import zipfile

import office
import spreadsheet_cases
import spreadsheet_model

ROOT = Path(__file__).resolve().parents[3]
CLIENT = Path(__file__).with_suffix('.ts')
PIN = office.HERE / 'spreadsheet-inputs.json'
PORTABLE = 'typescript/zx-spreadsheet'
BACKEND = 'typescript/zx-libspreadsheet'
LIBRARY = 'libspreadsheet-1.12'
GNM = '{http://www.gnumeric.org/v10.dtd}'
ODF = 'urn:oasis:names:tc:opendocument:xmlns:'
O, T, M, S, N, FO, TEXT = ['{' + ODF + name + ':1.0}' for name in
                           ('office', 'table', 'manifest', 'style', 'datastyle', 'xsl-fo-compatible', 'text')]
MIME = 'application/vnd.oasis.opendocument.spreadsheet'


def inputs(name):
    paths = [Path(__file__), CLIENT, PIN, CLIENT.with_name('verify_office.py'), *office.parts(name)]
    paths.append(Path(spreadsheet_cases.__file__))
    if name in ('ods', 'xlsx'):
        paths.extend(spreadsheet_model.inputs(name))
    if name == 'gnumeric':
        import gnumeric_fragments as gnm
        paths.extend([Path(gnm.__file__), gnm.DATA, gnm.HEADER, CLIENT.with_name('spreadsheet_xsd.py')])
        paths.extend(p for p in gnm.fragments.inputs() if p not in (gnm.fragments.DATA, ROOT / 'src/documents/ooxml_models.h'))
    if name == 'ods':
        import odf_fragments
        import odf_readers
        import odf_structure
        paths.extend([Path(odf_fragments.__file__), odf_fragments.MANIFEST, odf_fragments.HEADER,
                      ROOT / 'modules/text/regex.h', Path(odf_readers.__file__), Path(odf_structure.__file__),
                      odf_structure.HEADER, odf_structure.SCHEMA, ROOT / 'src/documents/odf.h',
                      *(ROOT / path for path in odf_readers.SOURCES)])
    if name == 'xlsx':
        import spreadsheet_fragments
        import spreadsheet_structure
        paths.extend(spreadsheet_fragments.inputs())
        paths.extend(spreadsheet_structure.inputs())
    for module in ('spreadsheet', 'formula', 'zip', 'csv', 'process'):
        directory = ROOT / 'modules' / module
        paths.extend(p for folder in (directory, directory / 'functions') if folder.is_dir()
                     for p in folder.iterdir() if p.suffix in ('.c', '.h', '.ts', '.json'))
    for module, files in [('gnumeric', ['workbook.ts', 'sheet_objects.h']),
                          ('process', ['process.ts', 'arguments.h'])]:
        directory = ROOT / 'modules' / module
        manifest = directory / 'native.json'
        paths += [manifest, directory / 'zx-package.json']
        paths += [directory / filename for filename in files + json.loads(manifest.read_text())['native']['sources']]
    return paths + [ROOT / 'modules/formula/decimal.h', ROOT / 'src/zx/provider_abi.c',
                    ROOT / 'src/compiler/driver/run_image.c', ROOT / 'tools/native-env']


def gnumeric(path):
    root = ET.fromstring(gzip.decompress(path.read_bytes()))
    if root.tag != GNM + 'Workbook':
        raise ValueError('Expected Gnumeric v10 XML')
    sheets = root.findall(f'{GNM}Sheets/{GNM}Sheet')
    sheet = sheets[0]

    def cell(col, kind, table=sheet):
        item = table.find(f'{GNM}Cells/{GNM}Cell[@Row="0"][@Col="{col}"]')
        if item is None:
            return ''
        return item.text if item.get('ValueType') == kind else None

    def style(col):
        for region in sheet.findall(f'{GNM}Styles/{GNM}StyleRegion'):
            if (int(region.get('startRow')) == 0 and
                    int(region.get('startCol')) <= col <= int(region.get('endCol'))):
                return region.find(GNM + 'Style')
        return None

    def hidden(row):
        for item in sheet.findall(f'{GNM}Rows/{GNM}RowInfo'):
            if 0 <= row - int(item.get('No')) < int(item.get('Count', '1')):
                return item.get('Hidden') in ('1', 'true')
        return False

    def bold(item):
        font = item.find(GNM + 'Font') if item is not None else None
        return font is not None and font.get('Bold') in ('1', 'true')

    number = cell(1, '40')
    amount = style(1)
    fmt = amount.get('Format') if amount is not None else None
    return dict(sheets=[item.findtext(GNM + 'Name') for item in sheets],
                index=[item.text for item in root.findall(f'{GNM}SheetNameIndex/{GNM}SheetName')],
                text=cell(0, '60'), number=float(number) if number else None,
                decimals=fmt, formula=cell(2, None),
                boolean=cell(3, '20') in ('TRUE', '1'), sparse=[cell(i, '60') for i in (4, 5, 6)],
                bold=[bold(style(i)) for i in (0, 1)], hidden=[hidden(i) for i in (1, 2)],
                merged=sheet.findtext(f'{GNM}MergedRegions/{GNM}Merge'),
                second=cell(0, '60', sheets[1]) if len(sheets) > 1 else None)


def repeated(parent, tags, attribute, limit):
    # A saved file can describe the unused part of a million-row grid in one tag.
    items = []
    for child in parent:
        if child.tag in tags:
            count = int(child.get(T + attribute, '1'))
            if count < 1:
                raise ValueError(f'Invalid {attribute}')
            items.extend([child] * min(count, limit - len(items)))
            if len(items) == limit:
                break
    return items


def ods(path):
    data = path.read_bytes()
    with zipfile.ZipFile(io.BytesIO(data)) as archive:
        info = archive.getinfo('mimetype')
        # ODF 1.2 Part 3 §3.3 also constrains the local header's extra field.
        mime = (info.header_offset == 0 and info.compress_type == zipfile.ZIP_STORED
                and data[28:30] == b'\0\0' and archive.read(info) == MIME.encode())
        manifest = ET.fromstring(archive.read('META-INF/manifest.xml'))
        media = {item.get(M + 'full-path'): item.get(M + 'media-type')
                 for item in manifest.findall(M + 'file-entry')}
        root = ET.fromstring(archive.read('content.xml'))
        docs = [ET.fromstring(archive.read('styles.xml'))] if 'styles.xml' in archive.namelist() else []
        docs.append(root)
        namespaces = dict(pair for _, pair in ET.iterparse(io.BytesIO(archive.read('content.xml')), events=['start-ns']))
    if root.tag != O + 'document-content' or root.get(O + 'version') != '1.2':
        raise ValueError('Expected ODF 1.2 spreadsheet content')
    sheets = root.findall(f'{O}body/{O}spreadsheet/{T}table')
    rows = repeated(sheets[0], {T + 'table-row'}, 'number-rows-repeated', 3)

    def cells(row):
        return repeated(row, {T + 'table-cell', T + 'covered-table-cell'}, 'number-columns-repeated', 7)

    def text(cell):
        if not cell.get(O + 'value-type') and not len(cell) and not cell.get(T + 'formula'):
            return ''
        if cell.get(O + 'value-type') == 'string':
            return '\n'.join(''.join(p.itertext()) for p in cell.findall(TEXT + 'p'))
        return None

    first = cells(rows[0])
    joined = cells(rows[1])
    styles = {item.get(S + 'name'): item for doc in docs for item in doc.iter(S + 'style')
              if item.get(S + 'family') == 'table-cell'}
    formats = {item.get(S + 'name'): item for doc in docs for item in doc.iter(N + 'number-style')}

    def style(cell):
        return styles.get(cell.get(T + 'style-name'), ET.Element('empty'))

    def bold(cell):
        props = style(cell).find(S + 'text-properties')
        return props is not None and props.get(FO + 'font-weight') in ('bold', '700')

    amount = first[1]
    fmt = formats.get(style(amount).get(S + 'data-style-name'))
    digits = fmt.find(N + 'number') if fmt is not None else None
    formula = first[2].get(T + 'formula', '')
    prefix, _, expression = formula.partition(':')
    formula = expression if namespaces.get(prefix) == ODF + 'of:1.2' else None
    merged = (joined[0].get(T + 'number-columns-spanned') == '2'
              and joined[0].get(T + 'number-rows-spanned', '1') == '1'
              and len(joined) > 1 and joined[1].tag == T + 'covered-table-cell')
    return dict(sheets=[item.get(T + 'name') for item in sheets], text=text(first[0]),
                number=float(amount.get(O + 'value')) if amount.get(O + 'value-type') == 'float' else None,
                decimals=int(digits.get(N + 'decimal-places', '0')) if digits is not None else None,
                formula=formula, boolean=(first[3].get(O + 'value-type') == 'boolean' and
                                          first[3].get(O + 'boolean-value') in ('true', '1')),
                sparse=[text(c) for c in first[4:7]], bold=[bold(c) for c in first[:2]],
                merged='A2:B2' if merged else None,
                hidden=[r.get(T + 'visibility') == 'collapse' for r in rows[1:3]],
                second=text(cells(sheets[1].find(T + 'table-row'))[0]) if len(sheets) > 1 else None,
                mimetype=mime, manifest=media.get('/') == MIME and media.get('content.xml') == 'text/xml')


def compare(rows, observations):
    results = []
    for row in rows:
        direction, _, key = row['id'].partition('-')
        if direction not in observations:
            continue
        values = observations[direction]
        actual = values[key] if values is not None else None
        expected = json.dumps(row['expected'], ensure_ascii=False)
        observed = json.dumps(actual, ensure_ascii=False)
        state = 'pass' if observed == expected else 'fail'
        results.append(dict(id=row['id'], feature=row['id'], status=state, backends={BACKEND: state},
                            detail=f'Expected {expected}\nObserved {observed}'))
    return results


def execute(name, rows, scratch, tools):
    def pkg(flag):
        return subprocess.check_output(['pkg-config', flag, LIBRARY], text=True).strip()

    version = pkg('--modversion')
    if version != '1.12.57':
        raise ValueError(f'Expected libspreadsheet 1.12.57, found {version}')
    if office.input_digest(name) != json.loads(PIN.read_text())[name]:
        raise ValueError(f'{name}: validate the fixture against its pinned schemas first')
    image, source, target = scratch / 'spreadsheet.zx', scratch / f'input.{name}', scratch / f'output.{name}'
    office.pack(name, source)
    env = dict(os.environ, ZIRAN_ROOT=str(ROOT), BUILD_DIR=str(scratch), MAKEFLAGS='-j1', LC_ALL='C.UTF-8')
    for key in ('DISPLAY', 'WAYLAND_DISPLAY', 'XAUTHORITY', 'DBUS_SESSION_BUS_ADDRESS'):
        env.pop(key, None)
    subprocess.run([tools['compiler'], 'source', CLIENT, '-o', image], cwd=ROOT, env=env, check=True, timeout=180)
    paths = dict(tools, image=image, input=source, libspreadsheet=Path(pkg('--variable=libdir')) / 'libspreadsheet.so')
    if name in ('ods', 'xlsx'):
        plugin = 'openoffice' if name == 'ods' else 'excel'
        paths[plugin] = Path(pkg('--variable=gnumeric_libdir')) / f'plugins/{plugin}/{plugin}.so'

    def freeze():
        return {key: sha256(path.read_bytes()).hexdigest() for key, path in paths.items()}

    target.unlink(missing_ok=True)
    args = [tools['compiler'], 'run', image, '--', source, target]
    cases = list(spreadsheet_cases.probes(name))
    for i, (key, case) in enumerate(cases):
        path = scratch / f'probe-{i}.{name}'
        spreadsheet_cases.package(name, key, case, path)
        paths[key] = path
        args.append(path)
    before = freeze()
    # A provider assertion must never earn a pass from otherwise valid JSON.
    env['G_DEBUG'] = ','.join(filter(None, [env.get('G_DEBUG'), 'fatal-criticals']))
    output = subprocess.check_output(args, cwd=ROOT, env=env, timeout=180, text=True)
    after = freeze()
    changed = [key for key in before if after[key] != before[key]]
    if changed:
        raise ValueError(f'{name}: execution inputs changed: {", ".join(changed)}')
    result = json.loads(output)
    observations = {'import': result['observed'], 'export': None}
    if result['saved'] and target.exists():
        before['output'] = sha256(target.read_bytes()).hexdigest()
        observations['export'] = {'gnumeric': gnumeric, 'ods': ods, 'xlsx': xlsx}[name](target)
    results = compare(rows, observations)
    if cases:
        base, *changed = result['portable']
        if len(changed) != len(cases):
            raise ValueError(f'{name}: incomplete portable observations')
        imports = {r['id']: r for r in compare(rows, {'import': base})}
        if name == 'xlsx':
            for reopened in compare(rows, {'import': result['reopened']}):
                check = imports[reopened['id']]
                check['detail'] += '\nPortable reopen of Excel export: ' + reopened['detail']
                if reopened['status'] != 'pass':
                    check['status'] = 'fail'
        for row in results:
            if row['id'] in imports:
                check = imports[row['id']]
                row['backends'][PORTABLE] = check['status']
                row['detail'] += '\nPortable ' + check['detail']
                if check['status'] == 'fail':
                    row['status'] = 'fail'
        for (key, (_, old, new, field, expected)), actual in zip(cases, changed):
            values = [base[field], actual[field]]
            wanted = [office.IMPORT[field], expected]
            state = 'pass' if json.dumps(values) == json.dumps(wanted) else 'fail'
            results.append(dict(id=key, feature=key, status=state, backends={PORTABLE: state},
                                detail=f'{old!r} → {new!r}\n{field}: expected {wanted!r}\nObserved {values!r}'))
        spreadsheet_model.execute(name, scratch, results, before)
    if cases or name == 'gnumeric':
        start = len(results)
        inventory = json.loads((ROOT / 'tests/coverage' / name / 'inventory.json').read_text())
        if name == 'gnumeric':
            import gnumeric_fragments
            gnumeric_fragments.execute(scratch, results, before)
        elif name == 'ods':
            import odf_fragments
            import odf_readers
            native = odf_readers.build(scratch)
            odf_readers.structure_results(native, name, results, before)
            odf_fragments.measure(native, inventory, results, before, 'spreadsheet')
        else:
            import spreadsheet_fragments
            import spreadsheet_structure
            spreadsheet_structure.execute(scratch, results, before)
            spreadsheet_fragments.execute(scratch, inventory, results, before)
        for result in results[start:]:
            key = result['feature']
            before[key] = before.pop(result['id'])
            result['id'] = key
        # Keep the pinned order and all untested declarations even on a partial run.
        rows[:] = inventory['features']
    return results, before


def schema_rows(name):
    inventory = json.loads((ROOT / 'tests/coverage' / name / 'inventory.json').read_text())
    features = {row['id']: row for row in inventory['features']}
    ids = [key for key, _ in spreadsheet_cases.probes(name)]
    ids.extend(key for *_, keys in spreadsheet_model.cases(name) for key in keys)
    return [features[key] for key in ids]


def xlsx(path):
    """Inspect the Linux export independently of both spreadsheet engines."""
    main = '{http://schemas.openxmlformats.org/spreadsheetml/2006/main}'
    rel = 'http://schemas.openxmlformats.org/officeDocument/2006/relationships'
    opc = '{http://schemas.openxmlformats.org/package/2006/relationships}'
    with zipfile.ZipFile(path) as archive:
        def xml(member):
            return ET.fromstring(archive.read(member))

        roots = xml('_rels/.rels').findall(opc + 'Relationship')
        if not any(r.get('Type') == rel + '/officeDocument' and
                   r.get('Target').lstrip('/') == 'xl/workbook.xml' for r in roots):
            raise ValueError('Missing workbook relationship')
        sheets = xml('xl/workbook.xml').findall(f'{main}sheets/{main}sheet')
        links = {r.get('Id'): r for r in xml('xl/_rels/workbook.xml.rels').findall(opc + 'Relationship')}

        def part(link, kind):
            if link.get('Type') != rel + '/' + kind:
                raise ValueError(f'Expected {kind} relationship')
            target = link.get('Target')
            return xml(target[1:] if target.startswith('/') else 'xl/' + target)

        def shared(kind):
            link, = [r for r in links.values() if r.get('Type') == rel + '/' + kind]
            return part(link, kind)

        pages = [part(links[s.get('{' + rel + '}id')], 'worksheet') for s in sheets]
        styles = shared('styles')
        strings = shared('sharedStrings').findall(main + 'si')
    fonts = styles.findall(f'{main}fonts/{main}font')
    formats = styles.findall(f'{main}cellXfs/{main}xf')
    rows = {row.get('r'): row for row in pages[0].findall(f'{main}sheetData/{main}row')}

    def cell(address, sheet=0):
        return pages[sheet].find(f'{main}sheetData/{main}row[@r="1"]/{main}c[@r="{address}"]')

    def text(address, sheet=0):
        c = cell(address, sheet)
        if c is None:
            return ''
        if c.get('t') == 'inlineStr':
            return ''.join(t.text or '' for t in c.iter(main + 't'))
        if c.get('t') != 's':
            return None
        index = int(c.findtext(main + 'v'))
        return ''.join(t.text or '' for t in strings[index].iter(main + 't')) if index >= 0 else None

    def style(address):
        return formats[int(cell(address).get('s', '0'))]

    def bold(address):
        b = fonts[int(style(address).get('fontId', '0'))].find(main + 'b')
        return b is not None and b.get('val', '1') in ('1', 'true')

    number, boolean = cell('B1'), cell('D1')
    merge = pages[0].find(f'{main}mergeCells/{main}mergeCell')
    return dict(sheets=[s.get('name') for s in sheets], text=text('A1'),
                number=float(number.findtext(main + 'v')) if number.get('t', 'n') == 'n' else None,
                decimals=2 if style('B1').get('numFmtId') == '2' else None,
                formula='=' + cell('C1').findtext(main + 'f', ''),
                boolean=boolean.get('t') == 'b' and boolean.findtext(main + 'v') == '1',
                sparse=[text(col + '1') for col in 'EFG'], bold=[bold(a) for a in ('A1', 'B1')],
                merged=merge.get('ref') if merge is not None else None,
                hidden=[rows[r].get('hidden') in ('1', 'true') for r in ('2', '3')],
                second=text('A1', 1))
