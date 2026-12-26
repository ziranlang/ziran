"""Annotation fixtures with independently varied metadata, appearances and visibility."""
from operators import stream


# Required subtype data, independent of the appearance streams used for rendering.
QUADS = '/QuadPoints [10 30 30 30 10 10 30 10]'
TYPES = {
    'Text': '/Name /Note', 'Link': '/Dest [3 0 R /Fit]',
    'FreeText': '/DA (/Helv 12 Tf 0 g)', 'Line': '/L [10 10 30 30]',
    'Square': '', 'Circle': '', 'Polygon': '/Vertices [10 10 30 10 20 30]',
    'PolyLine': '/Vertices [10 10 30 10 20 30]', 'Highlight': QUADS,
    'Underline': QUADS, 'Squiggly': QUADS, 'StrikeOut': QUADS,
    'Stamp': '/Name /Approved', 'Caret': '', 'Ink': '/InkList [[10 10 30 30]]',
    'FileAttachment': '/FS << /Type /Filespec /F (readme.txt) /EF << /F 12 0 R >> >>',
    'Sound': '/Sound 13 0 R', 'Movie': '/Movie << /F (clip.mov) >>',
    'Widget': '/FT /Btn /T (Option) /V /On', 'Screen': '',
    'PrinterMark': '/MN /Registration', 'TrapNet': '/LastModified (D:20240302000000Z)',
    'Watermark': '', '3D': '/3DD 14 0 R',
}
MARKUP = {'Text', 'FreeText', 'Line', 'Square', 'Circle', 'Polygon', 'PolyLine',
          'Highlight', 'Underline', 'Squiggly', 'StrikeOut', 'Stamp', 'Caret',
          'Ink', 'FileAttachment', 'Sound'}
FORM = '/Type /XObject /Subtype /Form /BBox [0 0 20 20] /Resources << /ExtGState << /Paint << /ca 1 /BM /Multiply >> >> >>'
RED = stream(FORM, '/Paint gs 1 0 0 rg 0 0 20 20 re f')
BLUE = stream(FORM, '/Paint gs 0 0 1 rg 0 0 20 20 re f')


def fixture(document, kind, **changes):
    fields = dict(Rect='[10 10 30 30]', Contents='(Review notes)', NM='(entry-A)',
                  M='(D:20240102030405Z)', F='4', C='[1 0 0]', Border='[0 0 3]',
                  AP='<< /N << /On 9 0 R /Off 10 0 R >> >>', AS='/On')
    if kind in MARKUP:
        fields.update(T='(Ada)', Subj='(First draft)', CA='0.25', CreationDate='(D:20230305120000Z)')
    fields.update(changes)
    entries = ' '.join(f'/{key} {value}' for key, value in fields.items())
    annotation = f'<< /Type /Annot /Subtype /{kind} /P 4 0 R {entries} {TYPES[kind]} >>'
    extras = [annotation.encode(), RED, BLUE, b'<< /Type /OCG /Name (Notes) >>',
              stream('/Type /EmbeddedFile', 'Notes'), stream('/Type /Sound /R 8000', '\x80'),
              stream('/Type /3D /Subtype /U3D', '')]
    catalog = '/OCProperties << /OCGs [11 0 R] /D << /BaseState /ON /OFF [11 0 R] >> >>'
    if kind == 'Widget':
        catalog += ' /AcroForm << /Fields [8 0 R] >>'
    return document('', attributes='/Annots [8 0 R]', extra=extras, catalog=catalog)


def compare_annotations(document, read, check):
    for kind in TYPES:
        prefix = 'Annot' + ('TrapNetwork' if kind == 'TrapNet' else kind) + '/'

        def observe(**changes):
            return read(fixture(document, kind, **changes), annotations=True)

        original, pixel = observe()
        if not original:
            raise ValueError(f'No annotation for {kind}')
        check(prefix + 'Subtype', original['Subtype'], kind)
        cases = {'Contents': ('(Reviewed)', 'Review notes', 'Reviewed'),
                 'NM': ('(entry-B)', 'entry-A', 'entry-B'),
                 'M': ('(D:20250203040506Z)', 'D:20240102030405Z', 'D:20250203040506Z'),
                 'F': ('36', 4, 36), 'C': ('[0 0 1]', '#ff0000', '#0000ff'),
                 'Border': ('[0 0 5]', 3, 5),
                 'Rect': ('[20 15 40 35]', [10, 10, 30, 30], [20, 15, 40, 35])}
        if kind in MARKUP:
            cases.update(T=('(Omar)', 'Ada', 'Omar'), Subj=('(Final draft)', 'First draft', 'Final draft'),
                         CA=('0.75', 0.25, 0.75), CreationDate=('(D:20240607120000Z)', 'D:20230305120000Z', 'D:20240607120000Z'))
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
