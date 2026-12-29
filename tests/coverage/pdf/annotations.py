"""Annotation fixtures with independently varied metadata, appearances and visibility."""
import zlib

from operators import stream


# Required subtype data, independent of the appearance streams used for rendering.
QUADS = '/QuadPoints [10 30 30 30 10 10 30 10]'
TYPES = {
    'Text': '', 'Link': '/Dest [3 0 R /Fit]',
    'FreeText': '/DA (/Helv 12 Tf 0 g)', 'Line': '/L [10 10 30 30]',
    'Square': '', 'Circle': '', 'Polygon': '/Vertices [10 10 30 10 20 30]',
    'PolyLine': '/Vertices [10 10 30 10 20 30]', 'Highlight': QUADS,
    'Underline': QUADS, 'Squiggly': QUADS, 'StrikeOut': QUADS,
    'Stamp': '', 'Caret': '', 'Ink': '/InkList [[10 10 30 30]]',
    'FileAttachment': '/FS << /Type /Filespec /F (readme.txt) /EF << /F 12 0 R >> >>',
    'Sound': '/Sound 13 0 R', 'Movie': '/Movie << /F (clip.mov) >>',
    'Widget': '/FT /Btn /T (Option) /V /On', 'Screen': '',
    'PrinterMark': '/MN /Registration', 'TrapNet': '/LastModified (D:20240302000000Z)',
    'Popup': '', 'Redact': QUADS, 'Projection': '',
    'RichMedia': '/RichMediaContent << /Configurations [<< /Subtype /Video /Instances [] >>] >>',
    'Watermark': '', '3D': '/3DD 14 0 R',
}
MARKUP = {'Text', 'FreeText', 'Line', 'Square', 'Circle', 'Polygon', 'PolyLine',
          'Highlight', 'Underline', 'Squiggly', 'StrikeOut', 'Stamp', 'Caret',
          'Ink', 'FileAttachment', 'Sound', 'Redact', 'Projection'}
FORM = '/Type /XObject /Subtype /Form /BBox [0 0 20 20] /Resources << /ExtGState << /Paint << /ca 1 /BM /Multiply >> >> >>'
RED = stream(FORM, '/Paint gs 1 0 0 rg 0 0 20 20 re f')
BLUE = stream(FORM, '/Paint gs 0 0 1 rg 0 0 20 20 re f')


def fixture(document, kind, **changes):
    fields = dict(Type='/Annot', P='4 0 R', StructParent='3', Lang='(es-PY)', ca='0.5', BM='/Multiply',
                  Rect='[10 10 30 30]', Contents='(Review notes)', NM='(entry-A)',
                  M='(D:20240102030405Z)', F='4', C='[1 0 0]', Border='[0 0 3]',
                  AP='<< /N << /On 9 0 R /Off 10 0 R >> >>', AS='/On')
    if kind in MARKUP:
        fields.update(T='(Ada)', Subj='(First draft)', CA='0.25', CreationDate='(D:20230305120000Z)')
    if kind in ('Text', 'Popup'):
        fields['Open'] = 'false'
    if kind in MARKUP:
        fields['RC'] = '(<body>Draft</body>)'
    fields.update(changes)
    entries = ' '.join(f'/{key} {value}' for key, value in fields.items())
    annotation = f'<< /Subtype /{kind} {entries} {TYPES[kind]} >>'
    extras = [annotation.encode(), RED, BLUE, b'<< /Type /OCG /Name (Notes) >>',
              stream('/Type /EmbeddedFile', 'Notes'), stream('/Type /Sound /R 8000', '\x80'),
              stream('/Type /3D /Subtype /U3D', '')]
    # Object 15 is an independent annotation on the same page. Object 16
    # points back to the markup annotation for the popup case.
    extras.extend([b'<< /Type /Annot /Subtype /Text /Rect [60 10 70 20] /NM (first) >>',
                   b'<< /Type /Annot /Subtype /Popup /Rect [50 40 90 70] /Parent 8 0 R >>',
                   stream('/Filter /FlateDecode', zlib.compress('<body>Café</body>'.encode()).decode('latin1'))])
    extras.extend([b'<< /Type /Filespec /F (review.txt) /AFRelationship /Data /EF << /F 19 0 R >> >>',
                   stream('/Type /EmbeddedFile /Subtype /text#2Fplain /Params << /Size 5 /ModDate (D:20230305) >>', 'Notes')])
    refs = '8 0 R'
    if 'IRT' in fields or 'Parent' in fields:
        refs += ' 15 0 R'
    if 'Popup' in fields:
        refs += ' 16 0 R'
    catalog = '/Version /2.0 /OCProperties << /OCGs [11 0 R] /D << /BaseState /ON /OFF [11 0 R] >> >>'
    if kind == 'Widget':
        catalog += ' /AcroForm << /Fields [8 0 R] >>'
    return document('', attributes=f'/Annots [{refs}]', extra=extras, catalog=catalog)


def transformed(document, kind='Square', matrix='1 0 0 1 0 0', box='10 5 30 15',
                normal='9 0 R', rect='20 20 100 60', layer='11 0 R'):
    note = (f'<< /Type /Annot /Subtype /{kind} /Rect [{rect}] /F 4 /AS /Chosen '
            f'/AP << /N {normal} >> {TYPES[kind]} >>').encode()
    form = stream(f'/Type /XObject /Subtype /Form /BBox [{box}] /Matrix [{matrix}] /OC {layer}',
                  '10 5 10 10 re f')
    groups = [b'<< /Type /OCG /Name (Visible) >>', b'<< /Type /OCG /Name (Hidden) >>']
    return document('', attributes='/Annots [8 0 R]', extra=[note, form, BLUE, *groups],
                    catalog='/OCProperties << /OCGs [11 0 R 12 0 R] /D << /OFF [12 0 R] >> >>')


def compare_appearances(document, read, check):
    for kind, suffix in [('Square', ''), ('PrinterMark', 'PrinterMark'), ('TrapNet', 'TrapNet')]:
        def sample(**fields):
            pixel = read(transformed(document, kind, **fields))[4]
            return ''.join({'ffffff': '-', '000000': 'K', '0000ff': 'B'}[pixel(x, y)]
                           for y in (30, 50) for x in (40, 80))
        key = 'Appearance'+suffix
        check(key+'/N', [sample(normal=n) for n in ('9 0 R', '10 0 R')], ['K-K-', 'BBBB'])
        check(key+'SubDict/*', [sample(normal=f'<< /Other 10 0 R /Chosen {n} 0 R >>')
                                 for n in (9, 10)], ['K-K-', 'BBBB'])
        if suffix:
            form = 'XObjectForm'+suffix
            check(form+'/OC', [sample(layer=g) for g in ('11 0 R', '12 0 R')], ['K-K-', '----'])
            check(form+'/BBox', [sample(box=b) for b in ('10 5 30 15', '10 5 20 15')], ['K-K-', 'KKKK'])
            check(form+'/Matrix', [sample(matrix=m) for m in ('0 1 -1 0 10 20', '0 -1 1 0 5 30')],
                  ['KK--', '--KK'])


def compare_annotations(document, read, check):
    compare_appearances(document, read, check)
    compare_geometry(document, read, check)
    compare_line_details(document, read, check)
    compare_borders(document, read, check)
    for kind in TYPES:
        prefix = 'Annot' + ('TrapNetwork' if kind == 'TrapNet' else kind) + '/'

        def observe(**changes):
            return read(fixture(document, kind, **changes), annotations=True)

        original, pixel = observe()
        if not original:
            raise ValueError(f'No annotation for {kind}')
        check(prefix + 'Subtype', original['Subtype'], kind)
        def associated(**fields):
            metadata, _ = read(fixture(document, kind, **fields), files=True)
            assert metadata['complete'], kind
            return [(f['annotation'], f['filename'], f['streamNumber']) for f in metadata['files']
                    if f['source'] == 'annotation']
        check(prefix+'AF', [associated(), associated(AF='[18 0 R]')], [[], [(0, 'review.txt', 19)]])
        for key, invalid in [('Type', '/XObject'), ('P', '3 0 R')]:
            bad, _ = observe(**{key: invalid})
            check(prefix + key, [original['complete'], bad['complete']], [1, 0])
        cases = {'StructParent': ('17', 3, 17), 'Lang': ('(fr-CA)', 'es-PY', 'fr-CA'),
                 'ca': ('0.875', 0.5, 0.875), 'BM': ('/Screen', 'Multiply', 'Screen'),
                 'Contents': ('(Reviewed)', 'Review notes', 'Reviewed'),
                 'NM': ('(entry-B)', 'entry-A', 'entry-B'),
                 'M': ('(D:20250203040506Z)', 'D:20240102030405Z', 'D:20250203040506Z'),
                 'F': ('36', 4, 36), 'C': ('[0 0 1]', '#ff0000', '#0000ff'),
                 'Border': ('[0 0 5]', 3, 5),
                 'Rect': ('[20 15 40 35]', [10, 10, 30, 30], [20, 15, 40, 35])}
        if kind in MARKUP:
            cases.update(T=('(Omar)', 'Ada', 'Omar'), Subj=('(Final draft)', 'First draft', 'Final draft'),
                         CA=('0.75', 0.25, 0.75), CreationDate=('(D:20240607120000Z)', 'D:20230305120000Z', 'D:20240607120000Z'))
            cases.update(RC=('17 0 R', '<body>Draft</body>', '<body>Café</body>'),
                         Popup=('16 0 R', -1, 1))
            reply, _ = observe(IRT='15 0 R')
            group, _ = observe(IRT='15 0 R', RT='/Group')
            stale, _ = observe(IRT='15 1 R')
            check(prefix + 'IRT', [original['IRT'], reply['IRT'], stale['IRT'], stale['complete']],
                  [-1, 1, -1, 0])
            check(prefix + 'RT', [original['RT'], reply['RT'], group['RT']], ['', 'R', 'Group'])
            intent = {'Line': 'LineDimension', 'FreeText': 'FreeTextCallout', 'Stamp': 'StampImage',
                      'Polygon': 'PolygonCloud', 'PolyLine': 'PolyLineDimension'}.get(kind, kind)
            cases['IT'] = ('/'+intent, '', intent)
        if kind in ('Circle', 'FreeText', 'Ink', 'Line', 'Link', 'PolyLine', 'Polygon', 'Square', 'Widget'):
            style, _ = observe(BS='<< /W 7 >>')
            check(prefix+'BS', [original['Border'], style['Border']], [3, 7])
            if kind == 'Square':
                default, _ = observe(BS='<< /S /S >>')
                check('BorderStyle/W', [default['Border'], style['Border']], [1, 7])
        if kind in ('Text', 'Popup'):
            cases['Open'] = ('true', 0, 1)
        if kind == 'Popup':
            cases['Parent'] = ('15 0 R', -1, 1)
        if kind in ('Text', 'Stamp', 'Sound', 'FileAttachment'):
            icon = {'Text': 'Key', 'Stamp': 'Approved', 'Sound': 'Mic', 'FileAttachment': 'Paperclip'}[kind]
            cases['Name'] = ('/'+icon, '', icon)
        if kind == 'Text':
            marked, _ = observe(IRT='15 0 R', State='(Marked)', StateModel='(Marked)')
            reviewed, _ = observe(IRT='15 0 R', State='(Accepted)', StateModel='(Review)')
            check(prefix+'State', [marked['State'], reviewed['State']], ['Marked', 'Accepted'])
            check(prefix+'StateModel', [marked['StateModel'], reviewed['StateModel']], ['Marked', 'Review'])
        for key, (replacement, first, second) in cases.items():
            if kind == 'Square' and key in {'F', 'Rect'}:
                continue  # Already measured by the appearance probes.
            variant, _ = observe(**{key: replacement})
            check(prefix + key, [original[key], variant[key]], [first, second])
        for key, replacement, expected in [('AP', '<< /N << /On 10 0 R /Off 9 0 R >> >>', '0000ff'),
                                            ('AS', '/Off', '0000ff'), ('OC', '11 0 R', 'ffffff')]:
            if kind == 'Square' and key == 'AP':
                continue
            _, changed = observe(**{key: replacement})
            check(prefix + key, [pixel(20, 20), changed(20, 20)], ['ff0000', expected])


# Values are in default user space. Keep shape data independent of /Rect and /AP.
GEOMETRY = [
    (('Highlight', 'Underline', 'StrikeOut', 'Squiggly', 'Redact', 'Link'), 'QuadPoints',
     [10, 30, 38, 30, 10, 24, 38, 24],
     [10, 30, 38, 30, 10, 24, 38, 24, 10, 18, 27.5, 18, 10, 12, 27.5, 12]),
    (('Polygon', 'PolyLine'), 'Vertices', [5, 5, 20, 30, 35, 5], [5, 5, 20, 30, 35, 5, 20, 10]),
    (('Line',), 'L', [2, 4, 36, 32], [36, 32, -2.5, 4]),
    (('Ink',), 'InkList', [[5, 8, 20, 22]], [[5, 8, 20, 22], [21, 18, 24.5, 30, 32, 19]]),
    (('FreeText',), 'CL', [2, 2, 10, 12], [2, 2, 5, 12, 10, 12]),
    (('Square', 'Circle', 'FreeText', 'Caret'), 'RD', [1, 2, 3, 4], [4, 3, 2, 0.5]),
]
FILLED = ('Square', 'Circle', 'Line', 'Polygon', 'PolyLine', 'Redact')


def shape(document, kind, fields, extra=(), refs='8 0 R'):
    required = {'FreeText': '/DA (/F1 12 Tf 0 g) /IT /FreeTextCallout', 'Link': '/Dest [3 0 R /Fit]'}
    note = f'<< /Type /Annot /Subtype /{kind} /Rect [-5 0 40 40] {required.get(kind, "")} {fields} >>'
    return document('', attributes=f'/Annots [{refs}]', extra=[note.encode(), *extra])


EFFECT_KINDS = ('Square', 'Circle', 'FreeText', 'Polygon', 'PolyLine')


def border_cases(document):
    for kind in EFFECT_KINDS:
        base = '' if kind == 'FreeText' else TYPES[kind]
        yield kind, shape(document, kind, base+' /Border [2 3 4 [1 2]]')
        for style in 'SBDIU':
            dash = '/D [5 2]' if style == 'D' else ''
            bs = f'<< /Type /Border /W 2 /S /{style} {dash} >>'.encode()
            yield kind, shape(document, kind, base+' /BS 9 0 R /BE 10 0 R', [bs, b'<< /S /C /I 2 >>'])


def compare_borders(document, read, check):
    def note(fields, extra=(), kind='Square'):
        base = '' if kind == 'FreeText' else TYPES[kind]
        return read(shape(document, kind, base+' '+fields, extra), annotations=True)[0]

    for index, (replacement, expected) in enumerate([('6', 6), ('7', 7), ('8', 8), ('[4 5]', [4, 5])]):
        values = ['1', '2', '3', '[2 1]']
        def legacy():
            item = note('/Border ['+' '.join(values)+']', [replacement.encode()])
            assert item['complete']
            return [*item['radii'], item['Border'], item['dashes']][index]
        first = legacy()
        values[index] = '9 0 R'
        check(f'ArrayOf_4AnnotBorderCharacteristics/{index}', [first, legacy()],
              [[1, 2, 3, [2, 1]][index], expected])
    check('BorderStyle/Type', [note('/BS << /Type /'+t+' >>')['complete'] for t in ('Border', 'Other')], [1, 0])
    check('BorderStyle/S', [note(f'/BS << /S /{t} >>')['style'] for t in 'SBDIU'], list('SBDIU'))
    check('BorderStyle/D', [note(f'/BS << /S /D {d} >>')['dashes'] for d in ('', '/D [2.5 0 3]')],
          [[3], [2.5, 0, 3]])
    for kind in EFFECT_KINDS:
        got = [note('/BE 9 0 R', [value], kind) for value in (b'<< >>', b'<< /S /C /I 1.5 >>')]
        check(f'Annot{kind}/BE', [(r['complete'], r['effect'], r['intensity']) for r in got],
              [(1, 'S', 0), (1, 'C', 1.5)])
    check('BorderEffect/S', [note(f'/BE << /S /{t} /I 1 >>')['effect'] for t in 'SC'], ['S', 'C'])
    check('BorderEffect/I', [note('/BE << /S /C /I 9 0 R >>', [v])['intensity'] for v in (b'0.5', b'2')], [0.5, 2])
    item = note('/Border [1 2 8 [2]] /BS << /W 0 /S /U /D [4] >>')
    assert (item['Border'], item['style'], item['radii'], item['dashes']) == (0, 'U', [0, 0], [])
    assert note('/Border [2 3 1 []]')['style'] == 'S'
    assert note('/BE /Invalid', kind='Line')['complete']
    for bad in ('/BS << /S /X >>', '/BS << /W -1 >>', '/BS << /S /D /D [0 0] >>',
                '/BS << /S /D /D [1 -2] >>', '/BS << /S /D /D 9 1 R >>', '/BE << /S /C /I 3 >>',
                '/BE << /S /Cloud >>', '/Border [1 2]', '/Border [1 2 3 4]', '/Border [0 0 1 [/X]]'):
        item = note(bad+' /RD [1 2 3 4]')
        assert not item['complete'] and item['RD'] == [1, 2, 3, 4] and not item['dashes']
    for count in (64, 65):
        data = shape(document, 'Square', '/BS << /S /D /D 9 0 R >>', [b'['+b'1 '*1024+b']'], '8 0 R '*count)
        assert read(data, annotations=True)[0]['complete'] == (count == 64)
    for style in ('D', 'U'):
        item, pixel = read(fixture(document, 'Square', BS=f'<< /S /{style} >>'), annotations=True)
        assert item['style'] == style and pixel(20, 20) == 'ff0000'


ENDING_NAMES = ['None', 'Square', 'Circle', 'Diamond', 'OpenArrow', 'ClosedArrow',
                'Butt', 'ROpenArrow', 'RClosedArrow', 'Slash']
LINE_VALUES = {'LL': ('-7.5', 0, -7.5), 'LLE': ('2.5', 0, 2.5), 'LLO': ('1', 0, 1),
               'Cap': ('true', 0, 1), 'CP': ('/Top', 'Inline', 'Top'), 'CO': ('[-3 4.5]', [0, 0], [-3, 4.5])}


def ending_cases(document):
    for kind in ('Line', 'PolyLine', 'Polygon', 'FreeText'):
        single = kind == 'FreeText'
        base = '/CL [10 10 20 30]' if single else TYPES[kind]
        for i, name in enumerate(ENDING_NAMES):
            ends = [name] if single else [name, ENDING_NAMES[9-i]]
            value = '/'+name if single else '[/' + name + ' /' + ends[1] + ']'
            ref = '9 0 R' if i % 2 else value
            yield kind, shape(document, kind, base+' /LE '+ref, [value.encode()] if i % 2 else []), ends


def line_case(document, fields='', extra=()):
    return shape(document, 'Line', TYPES['Line']+' /Contents (Length) '+fields, extra)


def compare_line_details(document, read, check):
    def note(data):
        return read(data, annotations=True)[0]

    pairs = {}
    for kind, data, expected in ending_cases(document):
        result = note(data)
        pairs.setdefault(kind, []).append(((result['complete'], result['LE']), (1, expected)))
    for kind, cases in pairs.items():
        actual, expected = zip(*cases)
        check(f'Annot{kind}/LE', actual, expected)
    for i in range(2):
        observed = []
        for name in ('Circle', 'Slash'):
            pair = ['/None', '/None']
            pair[i] = '9 0 R'
            observed.append(note(line_case(document, '/LE ['+' '.join(pair)+']', [('/'+name).encode()]))['LE'])
        check(f'ArrayOf_2LineEndingsNames/{i}', observed,
              [['None', n] if i else [n, 'None'] for n in ('Circle', 'Slash')])
    for key, (value, default, expected) in LINE_VALUES.items():
        base = '/LL 5' if key in ('LLE', 'LLO') else '/Cap true' if key in ('CO', 'CP') else ''
        direct = note(line_case(document, f'{base} /{key} {value}'))
        indirect = note(line_case(document, f'{base} /{key} 9 0 R', [value.encode()]))
        check('AnnotLine/'+key, [note(line_case(document, base))[key], direct[key], indirect[key],
                                 direct['complete'], indirect['complete']], [default, expected, expected, 1, 1])
    for bad in ('/LE [/Circle]', '/LE [/Butt /Bogus]', '/LE [/None /None /None]', '/LE /Circle',
                '/LL (2)', '/LLE -1', '/LLO -1', '/Cap 1', '/CP /Left', '/CO [1 2 3]', '/CO [2 /X]', '/CO 9 1 R'):
        item = note(line_case(document, bad))
        assert not item['complete'] and item['L'] == [10, 10, 30, 30] and item['CO'] == [0, 0]
    assert note(shape(document, 'Square', '/LE /Unknown /Cap 1'))['complete']
    for ending in ('Circle', 'ClosedArrow'):
        item, pixel = read(fixture(document, 'Line', LE=f'[/{ending} /None]', Cap='true'), annotations=True)
        assert item['LE'][0] == ending and pixel(20, 20) == 'ff0000'


def geometry_cases(document):
    for kinds, key, first, second in GEOMETRY:
        for kind in kinds:
            direct = shape(document, kind, f'/{key} {str(first).replace(",", "")}')
            indirect = shape(document, kind, f'/{key} 9 0 R', [str(second).replace(',', '').encode()])
            yield kind, key, [(direct, first), (indirect, second)]
    for kind in FILLED:
        yield kind, 'IC', [(shape(document, kind, TYPES[kind]+' /IC '+value), color)
                           for value, color in [('[0.5]', '#808080'), ('[0 1 0]', '#00ff00'),
                                                ('[1 0 0 0]', '#00ffff'), ('[]', '')]]


def compare_geometry(document, read, check):
    def note(data):
        return read(data, annotations=True)[0]

    for kind, key, cases in geometry_cases(document):
        results = [note(data) for data, _ in cases]
        check(f'Annot{kind}/{key}', [(r['complete'], r[key]) for r in results],
              [(1, expected) for _, expected in cases])
    for kind, key, bad in [('Ink', 'InkList', '[[1 2 3 4] [1 2 3]]'), ('Line', 'L', '[1 2 /X 4]'),
                           ('Polygon', 'Vertices', '[1 2 3 4]'), ('Link', 'QuadPoints', '[1 2 3 4]'),
                           ('FreeText', 'CL', '[1 2 3 4 5]'), ('Circle', 'RD', '9 1 R')]:
        result = note(shape(document, kind, f'/{key} {bad}', [b'[1 2 3 4]']))
        assert not result['complete'] and result[key] == [], (kind, result)
    bad_color = note(shape(document, 'Square', '/IC [1 0] /RD [1 2 3 4]'))
    assert not bad_color['complete'] and not bad_color['IC'] and bad_color['RD'] == [1, 2, 3, 4]
    # Indirect strokes share PDF objects, but each occurrence consumes output space.
    for count in (64, 65):
        repeated = '/InkList [' + '9 0 R ' * count + ']'
        result = note(shape(document, 'Ink', repeated, [b'[' + b'1 2 '*512 + b']']))
        assert result['complete'] == (count == 64)
        assert len(result['InkList']) == (64 if count == 64 else 0)
    for copies in (2, 3):
        fields = '/InkList [' + '9 0 R ' * 32 + ']'
        result = note(shape(document, 'Ink', fields, [b'[' + b'1 2 '*512 + b']'], '8 0 R ' * copies))
        assert result['complete'] == (copies == 2) and len(result['InkList']) == 32
    result = note(shape(document, 'Ink', '/InkList [9 0 R]', [b'[10 0 R 1 2 3]', b'8.25']))
    assert result['complete'] and result['InkList'] == [[8.25, 1, 2, 3]]


def independent_geometry():
    from io import BytesIO
    import json
    from pathlib import Path
    import subprocess
    import tempfile
    import pymupdf
    from pypdf import PdfReader
    from run import HERE, MODULE, document

    def points(vertices):
        # MuPDF gives top-down coordinates for this unrotated 80-point page.
        return [v for x, y in vertices for v in (x, 80-y)]

    with tempfile.TemporaryDirectory() as tmp:
        probe = Path(tmp) / 'probe'
        flags = subprocess.check_output(['pkg-config', '--cflags', '--libs', 'cairo', 'zlib'], text=True)
        subprocess.run(['cc', '-std=c99', '-O3', '-Wall', '-Wextra', '-Werror', '-I', MODULE,
                        HERE / 'probe.c', MODULE / 'reader.c', '-o', probe, *flags.split(), '-lm'], check=True)
        def inspect(data):
            output = subprocess.check_output([probe, '0', '120'], input=data, timeout=10)
            note = json.loads(output.split(b'\n', 2)[1])
            assert note['complete']
            return note, PdfReader(BytesIO(data)).pages[0]['/Annots'][0].get_object()

        for kind, data in border_cases(document):
            note, obj = inspect(data)
            with pymupdf.open(stream=bytes(data), filetype='pdf') as pdf:
                page = pdf[0]
                border = page.first_annot.border
                assert note['Border'] == border['width'] and note['dashes'] == list(border['dashes'])
                if '/BS' in obj:
                    bs, be = obj['/BS'], obj['/BE']
                    assert note['style'] == bs['/S'][1:] == border['style']
                    assert note['intensity'] == be['/I'] == border['clouds']
                    assert note['effect'] == be['/S'][1:] and note['dashes'] == bs.get('/D', [])
                else:
                    assert [*note['radii'], note['Border'], note['dashes']] == obj['/Border']
        note, obj = inspect(shape(document, 'Square', '/BE << /S /C /I 1.5 >>'))
        assert note['intensity'] == obj['/BE']['/I'] == 1.5
        print('30 border fixtures matched MuPDF and pypdf. Fractional cloud intensity matched pypdf.')
        for kind, data, expected in ending_cases(document):
            note, obj = inspect(data)
            raw = [obj['/LE']] if kind == 'FreeText' else obj['/LE']
            assert note['LE'] == expected == [name[1:] for name in raw]
            if kind != 'FreeText':
                with pymupdf.open(stream=bytes(data), filetype='pdf') as pdf:
                    page = pdf[0]
                    assert page.first_annot.line_ends == tuple(ENDING_NAMES.index(n) for n in expected)
        fields = ' '.join(f'/{key} {value}' for key, (value, _, _) in LINE_VALUES.items())
        note, obj = inspect(line_case(document, fields))
        for key in LINE_VALUES:
            raw = obj['/'+key]
            assert note[key] == (raw[1:] if key == 'CP' else raw.value if key == 'Cap' else raw)
        print('40 ending fixtures and line caption/leader values matched pypdf. MuPDF confirmed 30 paired endings.')
        total = 0
        for kind, key, cases in geometry_cases(document):
            for data, expected in cases:
                output = subprocess.check_output([probe, '0', '120'], input=data, timeout=10)
                note = json.loads(output.split(b'\n', 2)[1])
                assert note['complete'] and note[key] == expected, (kind, key, note)
                obj = PdfReader(BytesIO(data)).pages[0]['/Annots'][0].get_object()
                raw = obj['/'+key]
                assert obj['/Subtype'] == '/'+kind
                if key != 'IC':
                    assert note[key] == raw, (kind, key, raw)
                else:
                    assert note[key] == {(0.5,): '#808080', (0, 1, 0): '#00ff00',
                                         (1, 0, 0, 0): '#00ffff', (): ''}[tuple(raw)]
                total += 1
                if kind == 'Link':  # MuPDF separates links from annotation vertices.
                    continue
                with pymupdf.open(stream=bytes(data), filetype='pdf') as pdf:
                    page = pdf[0]
                    annot = page.first_annot
                    if key == 'IC':
                        assert annot.colors['fill'] == raw, (kind, raw, annot.colors)
                    elif key == 'RD':
                        left, bottom, right, top = annot.rect_delta
                        assert note[key] == [left, bottom, -right, -top]
                    elif key == 'InkList':
                        assert note[key] == [points(stroke) for stroke in annot.vertices]
                    else:
                        assert note[key] == points(annot.vertices), (kind, annot.vertices)
        print(f'{total} annotation fixtures matched pypdf. MuPDF also confirmed non-link shapes and color channels.')


if __name__ == '__main__':
    independent_geometry()
