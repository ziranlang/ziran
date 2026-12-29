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
