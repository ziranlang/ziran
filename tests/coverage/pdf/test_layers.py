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


def appearance_cases(document):
    # Independent gates on the annotation and the selected normal form.
    catalog = f'/OCProperties << /OCGs [{ALL}] /D << /BaseState /ON /OFF [9 0 R] >> >>'
    for named in (False, True):
        normal = '/AS /Shown /AP << /N << /Shown 12 0 R >> >>' if named else '/AP << /N 12 0 R >>'
        for parent, layer, member, pattern in [(8, 8, 8, '100'), (8, 9, 8, '000'), (9, 8, 8, '000'),
                                               (8, 13, 8, '100'), (8, 13, 9, '000')]:
            note = (f'<< /Type /Annot /Subtype /Square /Rect [0 0 40 80] /F 4 '
                    f'/OC {parent} 0 R {normal} >>').encode()
            form = stream(f'/Type /XObject /Subtype /Form /BBox [0 0 40 80] /OC {layer} 0 R',
                          '0 0 40 80 re f')
            md = f'<< /Type /OCMD /P /AllOn /OCGs [10 0 R {member} 0 R] >>'.encode()
            pdf = document('', attributes='/Annots [11 0 R]', catalog=catalog,
                           extra=[*GROUPS, note, form, md])
            yield pdf, pattern, parent == 8, layer == 8 or (layer == 13 and member == 8)


def ghostscript(pdf):
    ppm = subprocess.check_output(['gs', '-q', '-dBATCH', '-dNOPAUSE', '-sDEVICE=ppmraw',
                                   '-dLastPage=1', '-dPrinted=false', '-sOutputFile=-', '-'],
                                  input=pdf, timeout=10)
    return ppm.split(b'\n255\n', 1)[1]


def viewer_cases(document):
    def language(tag, preferred=''):
        return f'/Usage << /Language << /Lang ({tag}) {preferred} >> >>'

    def user(kind, names):
        return f'/Usage << /User << /Type /{kind} /Name {names} >> >>'

    view = 'es-PY,Ana,Editor,Studio'
    on = '/Preferred /ON'
    lang = '/AS ['+rule('Language')+']'
    who = '/AS ['+rule('User')+']'
    yield 'OptContentUsage/Language', view, [configured(document, lang, a) for a in ('', language('fr'))], '111 011'
    yield 'OptContentLanguage/Lang', view, [configured(document, lang, language('es-AR', on),
                                                       language(tag), language('es', on))
                                            for tag in ('es-py', 'fr', 'es-PY-x')], '010 101 101'
    yield 'OptContentLanguage/Preferred', view, [configured(document, lang, language('es', flag),
                                                           language('es-AR', on), language('est', on))
                                                 for flag in ('', '/Preferred /OFF', on)], '010 010 110'
    yield 'OptContentUsage/User', view, [configured(document, who, a) for a in ('', user('Ind', '(Joe)'))], '111 011'
    yield 'OptContentUser/Type', view, [configured(document, who, user(kind, '(Ana)'),
                                                  user(kind, '(Editor)'), user(kind, '(Studio)'))
                                        for kind in ('Ind', 'Ttl', 'Org')], '100 010 001'
    yield 'OptContentUser/Name', view, [configured(document, who, user('Ind', names))
                                        for names in ('(ana)', '[(Joe) (Ana)]', '<FEFF0041006E0061>')], '011 111 111'


def compare_layers(document, read, check, reference=None):
    def bands(pdf, view=None):
        paint = read(pdf, view=view)[4]
        return ''.join({'000000': '1', 'ffffff': '0'}[paint(x, 40)] for x in (20, 60, 100))

    def compare(key, documents, wanted):
        if reference:
            assert len(documents) == len(wanted.split())
            for pdf, pattern in zip(documents, wanted.split()):
                reference(key, pdf, pattern)
        else:
            check(key, [bands(pdf) for pdf in documents], wanted.split())

    if not reference:
        for key, view, pages, patterns in viewer_cases(document):
            check(key, [bands(pdf, view) for pdf in pages], patterns.split())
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
        pages = [objects(document, g, kind) for g in ('8 0 R', '9 0 R')]
        patterns = ['100', '000']
        if kind == 'Form' and not reference:
            for pdf, pattern, _, _ in appearance_cases(document):
                pages.append(pdf)
                patterns.append(pattern)
        compare(key+'/OC', pages, ' '.join(patterns))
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


def verify_appearance_geometry(probe):
    from annotations import transformed
    from run import document
    from test_transfer import render, splash

    # The left half of the form moves to a different half of the annotation.
    # Bounds are in page points, independent of the appearance transform code.
    for matrix, bounds in [('1 0 0 1 0 0', (20, 20, 60, 60)),
                           ('2 0 0 3 42 -10', (20, 20, 60, 60)),
                           ('-1 0 0 1 0 0', (60, 20, 100, 60)),
                           ('0 1 -1 0 10 20', (20, 20, 100, 40)),
                           ('0 -1 1 0 5 30', (20, 40, 100, 60))]:
        pdf = transformed(document, matrix=matrix)
        left, bottom, right, top = bounds
        expected = bytes(0 if left <= x < right and bottom <= y < top else 255
                         for y in reversed(range(80)) for x in range(120) for _ in range(3))
        assert render(probe, pdf, 120, 80) == expected, matrix
        assert splash(pdf) == expected, matrix
        assert ghostscript(pdf) == expected, matrix
    # Shear maps the left edge from x=20 to x=46 2/3 across 40 rows.
    # Check every pixel outside the slanted edges' antialiasing footprints.
    pdf = transformed(document, matrix='1 0 1 1 0 0')
    rasters = render(probe, pdf, 120, 80), splash(pdf), ghostscript(pdf)
    checked = 0
    for y in range(80):
        left = 20 + (y + .5 - 20)*2/3
        right = left + 80/3
        for x in range(120):
            inside = 20 <= y < 60
            if inside and min(abs(x+.5-left), abs(x+.5-right)) <= 1:
                continue
            offset = 3*((79-y)*120+x)
            expected = b'\0'*3 if inside and left < x+.5 < right else b'\xff'*3
            assert rasters[0][offset:offset+3] == rasters[2][offset:offset+3] == expected, (x, y)
            # Splash shades one scanline just below the sheared bottom edge.
            if y == 19 and 20 <= x <= 46:
                expected = bytes([223 if x < 46 else 234])*3
            assert rasters[1][offset:offset+3] == expected, (x, y)
            checked += 1
    print('Appearance geometry: 48000 axis-aligned pixels and', checked, 'shear pixels per renderer')


def verify(probe):
    from run import document
    from test_transfer import render, splash

    verify_appearance_geometry(probe)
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
                # PDF 1.7 pp. 382, 385-386: viewer AS adjustments follow
                # the initial OFF list. Ghostscript retains that OFF here.
                other = ghostscript(pdf)
                if key == 'OptContentView/ViewState' and pattern == '111':
                    assert other == (b'\xff'*120 + b'\0'*240)*80
                else:
                    assert other == expected, (key, pattern)
            count += 1
    for key, view, pages, patterns in viewer_cases(document):
        assert len(pages) == len(patterns.split())
        for pdf, pattern in zip(pages, patterns.split()):
            expected = b''.join((b'\0' if bit == '1' else b'\xff')*120 for bit in pattern)*80
            rgb = subprocess.check_output([probe, '--view', view], input=pdf, timeout=10).split(b'\n', 2)[2]
            assert rgb == expected, (key, pattern)
            assert render(probe, pdf, 120, 80) == b'\0'*28800
    # Hold Usage fixed while toggling only the automatic adjustment.
    # An initial OFF is reversed by ViewState ON only with a View rule.
    for rules, shown in [('', False), ('/AS ['+rule()+']', True)]:
        pdf = configured(document, '/BaseState /ON /OFF [8 0 R] '+rules,
                         '/Usage << /View << /ViewState /ON >> >>')
        expected = (b'\0' if shown else b'\xff')*120 + b'\0'*240
        assert render(probe, pdf, 120, 80) == expected*80
    painted = (b'\0'*120 + b'\xff'*240)*80
    blank = b'\xff'*28800
    for index, (pdf, pattern, parent_on, form_on) in enumerate(appearance_cases(document)):
        expected = painted if pattern == '100' else blank
        assert render(probe, pdf, 120, 80) == expected, ('appearance', index)
        # Ghostscript observes the form gate, Splash the parent gate.
        # The viewer must honor both, including after selecting a named state.
        assert ghostscript(pdf) == (painted if form_on else blank), ('Ghostscript', index)
        assert splash(pdf) == (painted if parent_on else blank), ('Splash', index)
    print('10 appearance pages, 96000 analytical pixels')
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
