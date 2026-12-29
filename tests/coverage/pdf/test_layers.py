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


def configured(document, config, a='', b='', c='', props=PROPS):
    groups = [f'<< /Type /OCG /Name ({i}) {spec} >>'.encode() for i, spec in enumerate((a, b, c))]
    return document(BANDS, resources=f'/Properties << {props} >>', extra=groups,
                    catalog=f'/OCProperties << /OCGs [{ALL}] /D << {config} >> >>')


def rule(category='View', event='View', groups=ALL):
    return f'<< /Event /{event} /Category [/{category}] /OCGs [{groups}] >>'


def configuration_cases(document):
    off = '/BaseState /OFF '
    design = '/Intent /Design'
    both = '/Intent [/Design /View]'
    yield 'OptContentConfig/Intent', [configured(document, off+'/Intent '+i, design, both)
                                      for i in ('/View', '/Design', '[/View /Design]', '[]', '/All')], '100 001 000 111 000'
    yield 'OptContentGroup/Intent', [configured(document, off, i) for i in (design, both)], '100 000'
    hide = '/Usage << /View << /ViewState /OFF >> >>'
    zoom = '/Usage << /Zoom << /min 1 /max 2 >> >>'
    view = '/AS ['+rule()+']'
    yield 'OptContentConfig/AS', [configured(document, cfg, hide) for cfg in ('', view)], '111 011'
    yield 'ArrayOfOCUsage/*', [configured(document, '/AS ['+rule(groups='8 0 R')+r+']', hide, hide)
                               for r in ('', rule(groups='9 0 R'))], '011 001'
    yield 'OptContentUsageApplication/Event', [configured(document, '/AS ['+rule(event=e)+']', hide)
                                               for e in ('Print', 'Export', 'View')], '111 111 011'
    yield 'OptContentUsageApplication/OCGs', [configured(document, '/AS ['+rule(groups=g)+']', hide, hide)
                                              for g in ('', '8 0 R', '9 0 R')], '111 011 101'
    yield 'OptContentUsageApplication/Category', [configured(document, '/AS ['+rule(k)+']',
                                                  '/Usage << /View << /ViewState /OFF >> /Zoom << /min 1 >> >>')
                                                  for k in ('Zoom', 'View /Zoom', 'Zoom /View')], '111 011 011'
    yield 'OptContentGroup/Usage', [configured(document, view, a) for a in ('', hide)], '111 011'
    for category in ('View', 'Print', 'Export'):
        cfg = '/AS ['+rule(category)+']'
        def usage(state):
            return f'/Usage << /{category} << /{category}State /{state} >> >>'
        yield 'OptContentUsage/'+category, [configured(document, cfg, a) for a in ('/Usage << >>', usage('OFF'))], '111 011'
        yield f'OptContent{category}/{category}State', [configured(document, '/OFF [8 0 R] '+cfg, usage(v))
                                                       for v in ('ON', 'OFF')], '111 011'
    cfg = off+'/AS ['+rule('Zoom')+']'
    yield 'OptContentUsage/Zoom', [configured(document, cfg, a) for a in ('/Usage << >>', zoom)], '000 100'
    yield 'OptContentZoom/min', [configured(document, cfg, zoom.replace('min 1', 'min '+v))
                                 for v in ('1', '1.01')], '100 000'
    yield 'OptContentZoom/max', [configured(document, cfg, zoom.replace('max 2', 'max '+v))
                                 for v in ('1', '1.01')], '000 100'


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

    if not reference:
        for case in configuration_cases(document):
            compare(*case)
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
    count = 0
    for key, pages, patterns in configuration_cases(document):
        assert len(pages) == len(patterns.split())
        for pdf, pattern in zip(pages, patterns.split()):
            expected = b''.join((b'\0' if bit == '1' else b'\xff')*120 for bit in pattern)*80
            assert render(probe, pdf, 120, 80) == expected, (key, pattern)
            # Ghostscript consults ViewState even without AS. Compare only
            # explicit View rules targeting all groups for these paired cases.
            if key in ('OptContentGroup/Usage', 'OptContentUsage/View', 'OptContentView/ViewState'):
                ppm = subprocess.check_output(['gs', '-q', '-dBATCH', '-dNOPAUSE', '-sDEVICE=ppmraw',
                                               '-dLastPage=1', '-dPrinted=false', '-sOutputFile=-', '-'],
                                              input=pdf, timeout=10)
                # Ghostscript keeps an explicit OFF despite ViewState ON.
                other = ppm.split(b'\n255\n', 1)[1]
                if key == 'OptContentView/ViewState' and pattern == '111':
                    assert other == (b'\xff'*120 + b'\0'*240)*80
                else:
                    assert other == expected, (key, pattern)
            count += 1
    # Reuse the same file across scales, including both boundaries.
    pdf = configured(document, '/AS ['+rule('Zoom')+']', '/Usage << /Zoom << /min 1 /max 2 >> >>')
    for edge, visible in [(60, False), (120, True), (180, True), (240, False)]:
        rgb = subprocess.check_output([probe, '0', str(edge)], input=pdf, timeout=10).split(b'\n', 2)[2]
        assert rgb == ((b'\0' if visible else b'\xff')*edge + b'\0'*(2*edge))*(2*edge//3)
    for spec, pattern in [('/P /AnyOn /OCGs [8 0 R 9 0 R]', '001'),
                          ('/VE [/Not 8 0 R]', '101'), ('/VE [/Or 8 0 R 9 0 R]', '001')]:
        props = f'/A << /Type /OCMD {spec} >> /B 9 0 R /C 8 0 R'
        pdf = configured(document, '/OFF [9 0 R]', '/Intent /Design', props=props)
        assert render(probe, pdf, 120, 80) == b''.join((b'\0' if x == '1' else b'\xff')*120 for x in pattern)*80
    print(count, 'configuration pages')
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
