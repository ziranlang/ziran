"""Optional-content fixtures with independent band colors and Poppler comparisons."""
from pathlib import Path
import subprocess
import tempfile

from operators import stream


GROUPS = [f'<< /Type /OCG /Name ({name}) >>'.encode() for name in ('Roads', 'Labels', 'Terrain')]
ALL = '8 0 R 9 0 R 10 0 R'
DEFAULT = '/BaseState /OFF /ON [8 0 R 10 0 R]'
PROPS = '/A 8 0 R /B 9 0 R /C 10 0 R'
BANDS = ' '.join(f'/OC /{name} BDC {40*i} 0 40 80 re f EMC' for i, name in enumerate('ABC'))


def page(document, config=DEFAULT, props=PROPS, marks=BANDS, groups=ALL, extra=(), resources=''):
    catalog = f'/OCProperties << /OCGs [{groups}] /D << {config} >> >>' if config is not None else ''
    return document(marks, resources=f'/Properties << {props} >> {resources}',
                    catalog=catalog, extra=[*GROUPS, *extra])


def membership(document, spec):
    md = f'<< /Type /OCMD {spec} >>'.encode()
    return page(document, props='/A 11 0 R /B 9 0 R /C 8 0 R', extra=[md])


def objects(document, group, kind):
    if kind == 'Form':
        obj = stream(f'/Type /XObject /Subtype /Form /BBox [0 0 1 1] /OC {group}', '0 0 1 1 re f')
    else:
        color = '/ImageMask true' if kind == 'ImageMask' else '/ColorSpace /DeviceGray'
        obj = stream(f'/Type /XObject /Subtype /Image /Width 1 /Height 1 /BitsPerComponent 1 '
                     f'/OC {group} {color}', '\0')
    return page(document, marks='40 0 0 80 0 0 cm /Mark Do', resources='/XObject << /Mark 11 0 R >>', extra=[obj])


def compare_layers(document, read, check, reference=None):
    def bands(pdf):
        paint = read(pdf)[4]
        return ''.join({'000000': '1', 'ffffff': '0'}[paint(x, 40)] for x in (20, 60, 100))

    def compare(key, documents, wanted):
        if reference:
            assert len(documents) == len(wanted.split())
            for pdf, pattern in zip(documents, wanted.split()):
                reference(key, pdf, pattern)
        else:
            check(key, [bands(pdf) for pdf in documents], wanted.split())

    compare('Catalog/OCProperties', [page(document, None), page(document)], '111 101')
    compare('OptContentProperties/D', [page(document, ''), page(document, '/OFF [8 0 R]')], '111 011')
    compare('OptContentProperties/OCGs', [page(document, '/BaseState /OFF', groups=g)
                                         for g in ('8 0 R', ALL)], '011 000')
    compare('ArrayOfOCGindirect/*', [page(document, '/BaseState /OFF', groups=g)
                                    for g in ('9 0 R 10 0 R', '9 0 R 8 0 R')], '100 001')
    compare('OptContentConfig/BaseState', [page(document, '/BaseState /'+s) for s in ('ON', 'OFF')], '111 000')
    compare('OptContentConfig/ON', [page(document, '/BaseState /OFF /ON ['+g+']')
                                    for g in ('9 0 R', '8 0 R 10 0 R')], '010 101')
    compare('OptContentConfig/OFF', [page(document, '/OFF ['+g+']') for g in ('8 0 R', '10 0 R')], '011 110')
    compare('ArrayOfOptContentGroups/*', [page(document, '/OFF [8 0 R '+g+']')
                                          for g in ('9 0 R', '10 0 R')], '001 010')
    compare('Resource/Properties', [page(document, props=p) for p in (PROPS, '/A 9 0 R /B 8 0 R /C 10 0 R')], '101 011')
    compare('DictionaryOfDictionaries/*', [page(document, props=PROPS.replace('10 0 R', g))
                                           for g in ('8 0 R', '9 0 R')], '101 100')
    for kind in ('Form', 'Image', 'ImageMask'):
        key = 'XObjectFormType1' if kind == 'Form' else 'XObject' + kind
        compare(key+'/OC', [objects(document, g, kind) for g in ('8 0 R', '9 0 R')], '100 000')
    compare('OptContentMembership/OCGs', [membership(document, '/OCGs '+g) for g in ('9 0 R', '[8 0 R 9 0 R]')], '001 101')
    compare('OptContentMembership/P', [membership(document, '/OCGs [8 0 R 9 0 R] /P /'+mode)
                                        for mode in ('AllOn', 'AnyOn', 'AllOff', 'AnyOff')], '001 101 001 101')
    compare('ArrayOfOCG/*', [membership(document, '/P /AllOn /OCGs [8 0 R '+g+']')
                              for g in ('10 0 R', '9 0 R')], '101 001')
    compare('OptContentMembership/VE', [membership(document, '/OCGs [8 0 R] '+v)
                                        for v in ('', '/VE [/Not 8 0 R]')], '101 001')
    for key, expressions in [('0', ('/And 8 0 R 9 0 R', '/Or 8 0 R 9 0 R')),
                             ('1', ('/Not 9 0 R', '/Not 10 0 R')),
                             ('*', ('/And 8 0 R 10 0 R [/Not 9 0 R]', '/And 8 0 R 10 0 R [/Not 8 0 R]'))]:
        compare('VisibilityExpressionArray/'+key, [membership(document, '/VE ['+e+']') for e in expressions],
                '001 101' if key == '0' else '101 001')


def verify(probe):
    from run import document
    from test_transfer import render, splash

    totals = [0, 0]

    def reference(key, pdf, pattern):
        expected = b''.join((b'\0' if bit == '1' else b'\xff')*120 for bit in pattern)*80
        actual = render(probe, pdf, 120, 80)
        other = splash(pdf)
        assert actual == expected, (key, pattern)
        assert len(other) == len(expected)
        bad = [i//3 for i in range(0, len(other), 3) if other[i:i+3] != expected[i:i+3]]
        if bad:
            # Splash includes the right edge of the enlarged 1x1 image.
            assert key in ('XObjectImage/OC', 'XObjectImageMask/OC') and pattern == '100'
            assert other == (b'\0'*123 + b'\xff'*237)*80
        totals[0] += 1
        totals[1] += len(bad)

    compare_layers(document, None, None, reference)
    nested = '/OC /B BDC /Span BMC /OC /A BDC 0 0 40 80 re f EMC EMC 40 0 40 80 re f EMC 80 0 40 80 re f'
    reference('nested', page(document, marks=nested), '001')
    for state, pattern in [('8 0 R', '100'), ('9 0 R', '000')]:
        note = (f'<< /Type /Annot /Subtype /Square /Rect [0 0 40 80] /F 4 /OC 13 0 R '
                '/AP << /N 12 0 R >> >>').encode()
        appearance = stream('/Type /XObject /Subtype /Form /BBox [0 0 40 80]', '0 0 40 80 re f')
        md = f'<< /Type /OCMD /P /AllOn /OCGs [10 0 R {state}] >>'.encode()
        pdf = document('', attributes='/Annots [11 0 R]', extra=[*GROUPS, note, appearance, md],
                       catalog=f'/OCProperties << /OCGs [{ALL}] /D << {DEFAULT} >> >>')
        reference('annotation', pdf, pattern)
    # Hidden glyphs advance the text position but leave no pixels or text.
    def text(commands):
        pdf = page(document, marks=f'BT /F1 16 Tf 4 30 Td {commands} (Visible) Tj ET')
        return subprocess.check_output([probe, '0', '120'], input=pdf, timeout=10)
    hidden = text('/OC /B BDC (Gone) Tj EMC')
    control = text('3 Tr (Gone) Tj 0 Tr')
    assert hidden.split(b'\n', 1)[1] == control.split(b'\n', 1)[1][4:]
    assert hidden.split(b'\n', 1)[1].startswith(b'Visible')
    assert hidden != text('')
    print(totals[0], 'pages', totals[1], 'different pixels')


if __name__ == '__main__':
    from run import HERE, MODULE

    with tempfile.TemporaryDirectory() as tmp:
        probe = Path(tmp) / 'probe'
        flags = subprocess.check_output(['pkg-config', '--cflags', '--libs', 'cairo', 'zlib'], text=True)
        subprocess.run(['cc', '-std=c99', '-O3', '-I', MODULE, HERE / 'probe.c', MODULE / 'reader.c',
                        '-o', probe, *flags.split(), '-lm'], check=True)
        verify(probe)
