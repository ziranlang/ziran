"""Nested page trees, physical dimensions and production boxes."""
from operators import stream
from test_links import linked_index


FORM = '/Type /XObject /Subtype /Form /BBox [0 0 120 80]'
MARK = '0 0 60 80 re f'
CROP = '/CropBox [10 10 110 70]'
BOXES = '/BleedBox [11 11 109 69] /TrimBox [12 12 108 68] /ArtBox [15 15 105 65]'


def nested(document, fields='', leaf='', node_type='Pages', node_parent='2 0 R',
           children='4 0 R 9 0 R', count=2, root_color=10, **options):
    branch = (f'<< /Type /{node_type} /Parent {node_parent} /Kids [{children}] '
              f'/Count {count} {fields} >>').encode()
    other = b'<< /Type /Page /Parent 8 0 R /Contents 6 0 R /MediaBox [0 0 50 70] >>'
    extra = [branch, other, stream(FORM, '1 0 0 rg '+MARK), stream(FORM, '0 0 1 rg '+MARK)]
    options.setdefault('parent', '8 0 R')
    return document('/Mark Do', attributes=leaf, kids='8 0 R 3 0 R', page_count=3,
                    resources=f'/XObject << /Mark {root_color} 0 R >>', extra=extra, **options)


def presentation_document(document, prefs='', catalog='', title='<FEFF00430061006600E9>', info='9 0 R'):
    data = document('1 0 0 rg 10 10 50 60 re f', attributes=CROP+' '+BOXES,
                    catalog=catalog+' /ViewerPreferences 8 0 R',
                    extra=[f'<< {prefs} >>'.encode(), f'<< /Title {title} >>'.encode()])
    # Inserting into the trailer leaves all object and xref offsets intact.
    return data.replace(b'trailer\n<<', b'trailer\n<< /Info '+info.encode()) if info else data


PRINT = ('/PrintScaling /None /Enforce [11 0 R] /Duplex /DuplexFlipLongEdge '
         '/NumCopies 4 /PickTrayByPDFSize true /PrintPageRange [2 2]')
GUIDES = '/CropBox << >> /TrimBox 9 0 R /ArtBox << /W .25 /S /D >> /BleedBox << /C [1 0 0] >>'


def print_document(document, prefs=PRINT, guides=GUIDES, info='8 0 R'):
    return document(MARK, attributes=BOXES+' /BoxColorInfo '+info, catalog='/Version /2.0 /ViewerPreferences 12 0 R',
                    extra=[f'<< {guides} >>'.encode(), b'<< /C [0 .5 1] /W 2 /S /D /D 10 0 R >>',
                           b'[4 0 2 .5 1]', b'/PrintScaling', f'<< {prefs} >>'.encode(), b'2'])


def compare_print(document, read, check):
    def inspect(prefs='', guides='', page=0, **opts):
        meta, pixel = read(print_document(document, prefs, guides, **opts), boxes=True, page=page)
        if not page:
            assert pixel(20, 20) == '000000' and pixel(90, 20) == 'ffffff'
        return meta['presentation']

    def pref(key, name, values, expected):
        cases = [inspect('/'+key+' '+v) for v in values]
        check('ViewerPreferences/'+key, [(p[name], p['complete']) for p in cases], expected)

    pref('PrintScaling', 'printScaling', ['null', '/None', '/AppDefault', 'false'],
         [('AppDefault', 1), ('None', 1), ('AppDefault', 1), ('AppDefault', 0)])
    modes = ['Simplex', 'DuplexFlipShortEdge', 'DuplexFlipLongEdge']
    pref('Duplex', 'duplex', ['null']+['/'+m for m in modes]+['/Wrong'],
         [(None, 1)]+[(m, 1) for m in modes]+[(None, 0)])
    pref('PickTrayByPDFSize', 'pickTrayByPDFSize', ['null', 'true', 'false', '1'], [(0, 1), (1, 1), (0, 1), (0, 0)])
    pref('NumCopies', 'numCopies', ['null', '13 0 R', '0', '2.5', '13 1 R'],
         [(None, 1), (2, 1), (None, 0), (None, 0), (None, 0)])
    check('ViewerPreferences/PrintPageRange', [[inspect('/PrintPageRange '+r, page=i)['printSelected'] for i in (0, 1)]
          for r in ('null', '[1 1]', '[2 2]', '[1 2]', '[1 1 13 0 R 2]')],
          [[None, None], [1, 0], [0, 1], [1, 1], [1, 1]])
    bad = [inspect('/PrintPageRange ['+r+']') for r in ('0 1', '1 3', '2 1', '1 1 2', '1 1 2 13 1 R', '1 1.5', '2 2 1 1')]
    check('ArrayOfIntegersGreaterThanZero/*', [(p['complete'], p['printSelected'], p['printPageRange']) for p in bad],
          [(0, None, [])]*len(bad))
    locked = '/PrintScaling /None /Enforce '
    check('ViewerPreferences/Enforce', [(p['enforcePrintScaling'], p['complete']) for p in
          (inspect(locked+'[]'), inspect(locked+'[11 0 R]'), inspect('/Enforce [/PrintScaling]'), inspect(locked+'/PrintScaling'))],
          [(0, 1), (1, 1), (0, 0), (0, 0)])
    check('ArrayOfNamesForEnforce/*', [(p['enforcePrintScaling'], p['complete']) for p in
          [inspect(locked+'['+v+']') for v in ('/Duplex', '11 1 R', '/PrintScaling /Other', '/PrintScaling')]],
          [(0, 0), (0, 0), (1, 0), (1, 1)])
    all_guides = inspect(guides=GUIDES)['boxGuides']
    check('PageObject/BoxColorInfo', [(len(p['boxGuides']), p['complete']) for p in
          (inspect(guides=GUIDES), inspect(guides=GUIDES, page=1), inspect(info='8 1 R'), inspect(info='null'))],
          [(4, 1), (0, 1), (0, 0), (0, 1)])
    for g, key, rect in zip(all_guides, ('CropBox', 'BleedBox', 'TrimBox', 'ArtBox'),
                            ([0, 0, 120, 80], [11, 11, 109, 69], [12, 12, 108, 68], [15, 15, 105, 65])):
        broken = inspect(guides='/'+key+' 9 1 R')
        check('BoxColorInfo/'+key, [g['box'], g['rect'], broken['complete'], broken['boxGuides']], [key, rect, 0, []])

    def style(fields, name):
        p = inspect(guides='/CropBox << '+fields+' >> /TrimBox 9 0 R')
        assert p['boxGuides'][-1] == all_guides[2]
        return p['boxGuides'][0][name] if p['complete'] else None

    check('BoxStyle/C', [style('/C '+v, 'color') for v in ('null', '[1 .5 0]', '[1 0]', '[0 0 2]')],
          ['#000000', '#ff8000', None, None])
    for i, rgb in enumerate(('800000', '008000', '000080')):
        values = ['0']*3
        values[i] = '.5'
        check('ArrayOf_3RGBNumbers/'+str(i), style('/C ['+' '.join(values)+']', 'color'), '#'+rgb)
    check('BoxStyle/W', [style('/W '+v, 'width') for v in ('null', '.25', '0', '-1')], [1, .25, 0, None])
    check('BoxStyle/S', [style('/D [2 1] /S '+v, 'dashes') for v in ('null', '/S', '/D', '/Bad')], [[], [], [2, 1], None])
    check('BoxStyle/D', [style('/S /D /D '+v, 'dashes') for v in ('null', '10 0 R', '10 1 R')], [[3], [4, 0, 2, .5, 1], None])
    check('ArrayOfDashPatterns/*', [style('/S /D /D ['+v+']', 'dashes') for v in ('0 2', '0 0', '2 -1', '2 false', '13 0 R .5')],
          [[0, 2], None, None, None, [2, .5]])
    assert not inspect('/PrintPageRange ['+'1 1 '*2049+']')['complete']
    assert style('/S /D /D ['+'1 '*257+']', 'dashes') is None


def compare_presentation(document, read, check):
    def result(*args, page=0, **kwargs):
        data = presentation_document(document, *args, **kwargs)
        meta, pixel = read(data, page=page, boxes=True)
        if page == 0:
            assert pixel(20, 20) == 'ff0000' and pixel(100, 20) == 'ffffff'
        return meta

    def view(*args, **kwargs):
        return result(*args, **kwargs)['presentation']

    def spread(layout, direction='', page=0):
        p = view(direction, '/PageLayout /'+layout, page=page)
        assert p['complete'] and p['layout'] == layout
        return p['side'], p['facingPage']

    layouts = ['SinglePage', 'OneColumn', 'TwoColumnLeft', 'TwoColumnRight', 'TwoPageLeft', 'TwoPageRight']
    check('Catalog/PageLayout', [spread(layout) for layout in layouts],
          [('single', -1), ('single', -1), ('left', 1), ('right', -1), ('left', 1), ('right', -1)])
    check('ViewerPreferences/Direction', [spread('TwoPageRight', '/Direction /'+direction, page)
          for direction in ('L2R', 'R2L') for page in (0, 1)],
          [('right', -1), ('left', -1), ('right', 1), ('left', 0)])
    modes = ['UseNone', 'UseOutlines', 'UseThumbs', 'UseOC', 'UseAttachments', 'FullScreen']
    check('Catalog/PageMode', [view('/NonFullScreenPageMode /UseThumbs', '/PageMode /'+m)['windowMode']
                               for m in modes], modes[:-1]+['UseThumbs'])
    check('ViewerPreferences/NonFullScreenPageMode', [view('/NonFullScreenPageMode /'+m, '/PageMode /FullScreen')['windowMode']
                                                     for m in modes[:-1]], modes[:-1])
    assert not view('/NonFullScreenPageMode /FullScreen', '/PageMode /FullScreen')['complete']
    assert not view(catalog='/PageLayout /Unexpected')['complete']
    preferences = [read(document('', catalog=c, extra=[b'<< /Direction /R2L >>']), boxes=True)[0]['presentation']
                   for c in ('', '/ViewerPreferences 8 0 R', '/ViewerPreferences 8 1 R')]
    check('Catalog/ViewerPreferences', [(p['complete'], p['rightToLeft']) for p in preferences],
          [(1, 0), (1, 1), (0, 0)])
    for key in ['HideToolbar', 'HideMenubar', 'HideWindowUI', 'CenterWindow', 'FitWindow']:
        check('ViewerPreferences/'+key, [(v[key], v['complete']) for v in
              (view(), view('/'+key+' true'), view('/'+key+' 1'))], [(0, 1), (1, 1), (0, 0)])
    display = '/DisplayDocTitle true'
    check('ViewerPreferences/DisplayDocTitle', [view(flag)['windowTitle'] for flag in ('', display)], [None, 'Café'])
    check('DocInfo/Title', [view(display, title=t)['windowTitle'] for t in ('(Opening)', '<FEFF00430061006600E9>')],
          ['Opening', 'Café'])
    check('FileTrailer/Info', [(v['complete'], v['windowTitle']) for v in
          (view(display, info=''), view(display), view(display, info='9 1 R'))], [(1, None), (1, 'Café'), (0, None)])
    for key in ('ViewArea', 'ViewClip', 'PrintArea', 'PrintClip'):
        boxes = ['MediaBox', 'CropBox', 'BleedBox', 'TrimBox', 'ArtBox']
        check('ViewerPreferences/'+key, [view('/'+key+' /'+box)[key] for box in boxes],
              [[0, 0, 120, 80], [10, 10, 110, 70], [11, 11, 109, 69], [12, 12, 108, 68], [15, 15, 105, 65]])
        assert view()[key] == [10, 10, 110, 70] and not view('/'+key+' /Unknown')['complete']
        assert view('/'+key+' /ArtBox', page=1)[key] == [0, 0, 40, 60]
    direct = '/OpenAction [3 0 R /XYZ null 36 1]'
    chain = '/OpenAction << /S /Named /N /NextPage /Next << /S /Named /N /PrevPage >> >>'
    check('Catalog/OpenAction', [[(a['page'], a['parent'], a['args']) for a in result(catalog=c)['openActions']]
          for c in ('', direct, chain)], [[], [(1, -1, [None, 36, 1])], [(1, -1, []), (0, 0, [])]])
    for bad in ('[3 1 R /Fit]', '<< /S /Launch /F (never) >>', '<< /S /JavaScript /JS (never) >>', '9 1 R', '/Bad'):
        meta = result(catalog='/OpenAction '+bad)
        assert not meta['openActionsComplete'] and not meta['openActions'] and meta['presentation']['complete']
    data = document('', catalog='/OpenAction 8 0 R', extra=[b'<< /S /Named /N /PrevPage /Next 8 0 R >>'])
    meta = read(data, page=1, boxes=True)[0]
    assert not meta['openActionsComplete'] and [a['page'] for a in meta['openActions']] == [0]
    for ascending in (False, True):
        data = linked_index(document, 480, ascending=ascending, branched=True)
        links = read(data, links=True)[0]
        assert links['complete'] and [a['page'] for a in links['links']] == list(range(1020, 1500))[::1 if ascending else -1]


STYLES = ['R', 'Split', 'Blinds', 'Box', 'Wipe', 'Dissolve', 'Glitter', 'Fly', 'Push', 'Cover', 'Uncover', 'Fade']


def compare_transitions(document, read, check):
    def page(attrs, **options):
        meta, pixel = read(document(MARK, attributes=attrs, **options), boxes=True)
        assert pixel(20, 20) == '000000' and pixel(90, 20) == 'ffffff'
        return meta['presentation']

    def effect(fields):
        p = page('/Trans << '+fields+' >>')
        assert p['complete'], fields
        return p['transition']

    check('PageObject/Dur', [(p['advanceAfter'], p['complete']) for p in
          (page(''), page('/Dur 0'), page('/Dur 8 0 R', extra=[b'2.5']), page('/Dur -1'), page('/Dur (3)'))],
          [(-1, 1), (0, 1), (2.5, 1), (-1, 0), (-1, 0)])
    inherited = page('', tree='/Dur 4 /Trans << /S /Fade >>')
    assert inherited['advanceAfter'] == -1 and inherited['transition'] is None
    check('PageObject/Trans', [(p['transition'] and p['transition']['style'], p['complete']) for p in
          (page(''), page('/Trans << >>'), page('/Trans 8 0 R', extra=[b'<< /S /Fade >>']),
           page('/Trans 8 1 R', extra=[b'<< >>']), page('/Trans []'))],
          [(None, 1), ('R', 1), ('Fade', 1), (None, 0), (None, 0)])
    check('Transition/Type', [page('/Trans << /Type /'+t+' /S /Fade >>')['complete'] for t in ('Trans', 'Page')], [1, 0])
    check('Transition/S', [effect('/S /'+style)['style'] for style in STYLES], STYLES)
    check('Transition/D', [effect('/S /Fade '+d)['duration'] for d in ('', '/D 0', '/D .125')], [1, 0, .125])
    check('Transition/Dm', [effect('/S /'+style+' /Dm /V')['vertical'] for style in ('Split', 'Blinds', 'Box')], [1, 1, 0])
    check('Transition/M', [effect('/S /'+style+' /M /O')['outward'] for style in ('Split', 'Box', 'Fly', 'Blinds')], [1, 1, 1, 0])
    angles = ['Wipe /Di 90', 'Wipe /Di 180', 'Glitter /Di 315', 'Fly /SS .5 /Di /None', 'Cover /Di 270', 'Push']
    check('Transition/Di', [effect('/S /'+a)['direction'] for a in angles], [90, 180, 315, -1, 270, 0])
    check('Transition/SS', [effect('/S /'+style+' /SS .25')['scale'] for style in ('Fly', 'Fade')], [.25, 1])
    check('Transition/B', [effect('/S /'+style+' /B true')['opaque'] for style in ('Fly', 'Cover')], [1, 0])
    for bad in ('Unknown', 'Split /Dm /Z', 'Box /M /X', 'Fade /D -1', 'Fly /SS /Bad', 'Fly /B 1',
                'Glitter /Di 90', 'Wipe /Di 315', 'Fly /Di /None', 'Push /Di 45', 'Fly /D 99 0 R'):
        p = page('/Dur 5 /Trans << /S /'+bad+' >>')
        assert not p['complete'] and p['advanceAfter'] == 5, bad


def metadata_document(document, fields, attrs='', catalog='', extra=()):
    data = document(MARK, attributes=attrs, catalog=catalog, extra=[f'<< {fields} >>'.encode(), *extra])
    return data.replace(b'trailer\n<<', b'trailer\n<< /Info 8 0 R')


def compare_metadata(document, read, check):
    def info(fields='', page=0, **kwargs):
        meta, pixel = read(metadata_document(document, fields, **kwargs), page=page, boxes=True)
        if page == 0:
            assert pixel(20, 20) == '000000' and pixel(90, 20) == 'ffffff'
        return meta['metadata']

    for key, field in [('Author', 'author'), ('Subject', 'subject'), ('Keywords', 'keywords'),
                       ('Creator', 'creator'), ('Producer', 'producer'), ('GTS_PDFXVersion', 'pdfxVersion')]:
        values = [info('/'+key+' '+v, extra=[b'<FEFF004100F1>']) for v in ('null', '(file)', '9 0 R', '9 1 R', '/Wrong')]
        check('DocInfo/'+key, [(m[field], m['complete']) for m in values],
              [(None, 1), ('file', 1), ('Añ', 1), (None, 0), (None, 0)])
    check('DocInfo/Trapped', [(m['trapped'], m['complete']) for m in
          (info(), info('/Trapped /True'), info('/Trapped /False'), info('/Trapped true'))],
          [('Unknown', 1), ('True', 1), ('False', 1), ('Unknown', 0)])
    check('DocInfo/AAPL:Keywords', [(m['appleKeywords'], m['complete']) for m in
          (info(), info('/AAPL:Keywords [(one) 9 0 R]', extra=[b'<FEFF00F1>']), info('/AAPL:Keywords [(one) 5]'))],
          [([], 1), (['one', 'ñ'], 1), (['one'], 0)])
    assert not info('/AAPL:Keywords ['+'(k) '*1025+']')['complete']
    check('Catalog/Lang', [(m['language'], m['complete']) for m in
          (info(), info(catalog='/Lang (es-PY)', page=1), info(catalog='/Lang ()'), info(catalog='/Lang /EN'))],
          [(None, 1), ('es-PY', 1), ('', 1), (None, 0)])
    check('DocInfo/CreationDate', [info('/CreationDate (D:'+v+')')['created'] for v in
          ('2024', '202402', '20240229', '2024022912', '202402291234', '20240229123456Z')],
          ['2024-01-01T00:00:00', '2024-02-01T00:00:00', '2024-02-29T00:00:00',
           '2024-02-29T12:00:00', '2024-02-29T12:34:00', '2024-02-29T12:34:56Z'])
    check('DocInfo/ModDate', [info('/ModDate (D:20250203040506'+zone+')')['modified'] for zone in
          ("+05'45'", "-03'30", 'Z', '')], ['2025-02-03T04:05:06'+z for z in ('+05:45', '-03:30', 'Z', '')])
    values = [info('/ModDate (D:2025)', attrs='/LastModified (D:20240229)', page=i) for i in (0, 1)]
    check('PageObject/LastModified', [(m['modified'], m['pageModified']) for m in values],
          [('2025-01-01T00:00:00', '2024-02-29T00:00:00'), ('2025-01-01T00:00:00', None)])
    for bad in ('202', '2024023', '19000229', '20230229', '202413', '20240431', '2024010124', '202401010060',
                '20240101000060', "20240101000000+24'00'", "20240101000000-01'60'", '20240101Zx'):
        m = info('/Author (Ana) /CreationDate (D:'+bad+')')
        assert not m['complete'] and m['created'] is None and m['author'] == 'Ana', bad
    meta = read(metadata_document(document, '/Title (Keep) /ModDate (bad)',
                catalog='/ViewerPreferences << /DisplayDocTitle true >>'), boxes=True)[0]
    assert not meta['metadata']['complete'] and meta['presentation']['complete']
    assert meta['metadata']['title'] == meta['presentation']['windowTitle'] == 'Keep'


VIEW = '/Type /Viewport /Name <FEFF004100F1> /BBox [90 65 10 5] /Measure 9 0 R'
SCALE = ('/Type /Measure /Subtype /RL /R (1:50) /O [14 9] /CYX .01 '
         '/X [10 0 R << /U (cm) /C 100 >>] /Y [<< /U (cm) /C 25 >>] '
         '/D [<< /U (m) /C 1 >>] /A [<< /U (ha) /C .0001 >>] '
         '/T [<< /U (deg) /C 1 >>] /S [<< /U (%) /C 100 >>]')
UNIT = '/Type /NumberFormat /U (m) /C .5'
STYLE = '/Type /NumberFormat /U (cm) /C 100 /F /F /D 8 /FD true /RT (.) /RD (,) /PS (<) /SS (>) /O /P'


def measured(document, view=VIEW, scale=SCALE, unit=UNIT, style=STYLE, vp='[8 0 R]'):
    return document(MARK, attributes='/VP '+vp, extra=[f'<< {s} >>'.encode() for s in
                    (view, scale.replace('<< /U (cm) /C 100 >>', '11 0 R'), unit, style)])


def compare_viewports(document, read, check):
    def inspect(**opts):
        meta, pixel = read(measured(document, **opts), boxes=True)
        assert pixel(20, 20) == '000000' and pixel(90, 20) == 'ffffff'
        return meta['viewportsComplete'], meta['viewports']

    complete, views = inspect()
    assert complete and len(views) == 1
    v = views[0]
    m = v['measure']
    def invalid(**opts):
        return inspect(**opts) == (0, [])

    other = '<< /BBox [0 0 1 2] >>'
    check('PageObject/VP', [inspect(vp='null'), inspect(vp=f'[8 1 R {other}]'), invalid(vp='8 0 R')],
          [(1, []), (0, [dict(box=[0, 0, 1, 2], name=None, measure=None, geospatial=None)]), True])
    for key, arg, source, token in [('Viewport/Type', 'view', VIEW, '/Viewport'),
                                    ('MeasureRL/Type', 'scale', SCALE, '/Measure'),
                                    ('MeasureRL/Subtype', 'scale', SCALE, '/RL'),
                                    ('NumberFormat/Type', 'unit', UNIT, '/NumberFormat')]:
        check(key, [inspect(**{arg: source.replace(token, 'null')}) == (1, views),
                    invalid(**{arg: source.replace(token, '/Wrong')})], [True, True])
    check('Viewport/BBox', [v['box'], invalid(view=VIEW.replace('90 65', '90'))], [[10, 5, 90, 65], True])
    check('Viewport/Name', [v['name'], invalid(view=VIEW.replace('<FEFF004100F1>', '42'))], ['Añ', True])
    check('Viewport/Measure', [inspect(view='/BBox [0 0 1 2]')[1][0]['measure'],
                               invalid(view=VIEW.replace('9 0 R', '9 1 R')), m['width']], [None, True, 40])
    simple = inspect(scale='/R (1:2) /X [10 0 R] /D [10 0 R] /A [10 0 R]')[1][0]['measure']
    check('MeasureRL/R', [m['ratio'], invalid(scale=SCALE.replace('(1:50)', 'null'))], ['1:50', True])
    check('MeasureRL/O', [m['origin'], simple['origin'], invalid(scale=SCALE.replace('[14 9]', '[14]'))],
          [[14, 9], [10, 5], True])
    check('MeasureRL/CYX', [m['height']*m['yToX'], simple['yToX'], invalid(scale=SCALE.replace('.01 ', 'false '))],
          [15, None, True])
    check('MeasureRL/X', [m['width'], [u['unit'] for u in m['x']], invalid(scale=SCALE.replace('/X ', '/Missing '))],
          [40, ['m', 'cm'], True])
    check('MeasureRL/Y', [m['height'], simple['height'], simple['y'] == simple['x']], [1500, 30, True])
    for key, field, expected in [('D', 'distance', ('m', 1)), ('A', 'area', ('ha', .0001)),
                                 ('T', 'angle', ('deg', 1)), ('S', 'slope', ('%', 100))]:
        f = m[field][0]
        check('MeasureRL/'+key, [(f['unit'], f['factor']), invalid(scale=SCALE.replace('/'+key+' [', '/'+key+' [null '))],
              [expected, True])
    first, last = m['x']
    check('NumberFormat/U', [first['unit'], invalid(unit=UNIT.replace('(m)', 'null'))], ['m', True])
    check('NumberFormat/C', [m['width'], inspect(unit=UNIT.replace('.5', '.25'))[1][0]['measure']['width'],
                             invalid(unit=UNIT.replace('.5', 'null'))], [40, 20, True])
    for key, field, token, default, value in [('F', 'fraction', '/F', 'D', 'F'), ('D', 'denominator', '8', 16, 8),
            ('FD', 'fixed', 'true', False, True), ('RT', 'thousands', '(.)', ',', '.'), ('RD', 'decimal', '(,)', '.', ','),
            ('PS', 'prefix', '(<)', ' ', '<'), ('SS', 'suffix', '(>)', ' ', '>'), ('O', 'unitFirst', '/P', False, True)]:
        check('NumberFormat/'+key, [first[field], last[field], invalid(style=STYLE.replace('/'+key+' '+token, '/'+key+' /Bad'))],
              [default, value, True])
    assert invalid(scale=SCALE.replace('/RL', '/GEO')) and invalid(vp='['+other*257+']')
    assert invalid(scale=SCALE.replace('[10 0 R << /U (cm) /C 100 >>]', '['+'10 0 R '*17+']'))
    assert inspect(vp='[8 0 R 8 1 R 8 0 R]') == (0, [v, v])


GEO = ('/Type /Measure /Subtype /GEO /GCS 10 0 R /DCS 11 0 R /PDU [/KM /HA /DEG] '
       '/Bounds [.25 0 0 1 1 1 1 .25] /LPTS 12 0 R /GPTS [10 20 12 20 12 21 10 21]')
GEOGRAPHIC = '/Type /GEOGCS /EPSG 4326'
PROJECTED = '/Type /PROJCS /EPSG 3857'
LOCAL = '[0 0 0 1 1 1 1 0]'
MATRIX = [100, 5, 0, -2, 200, 0, 0, 0, 1, 300, 400, 0]


def geo_document(document, fields=GEO, source=GEOGRAPHIC, display=PROJECTED, local=LOCAL, matrix=None, vp='8 0 R'):
    if matrix is not None:
        fields += ' /PCSM ['+' '.join(map(str, matrix))+']'
    return document(MARK, attributes='/VP ['+vp+']', catalog='/Version /2.0', extra=[
        b'<< /Type /Viewport /BBox [10 5 110 65] /Name (Map) /Measure 9 0 R >>',
        f'<< {fields} >>'.encode(), f'<< {source} >>'.encode(), f'<< {display} >>'.encode(), local.encode()])


def compare_geo(document, read, check):
    def geo(**opts):
        meta, pixel = read(geo_document(document, **opts), boxes=True)
        assert pixel(20, 20) == '000000' and pixel(90, 20) == 'ffffff'
        if not meta['viewportsComplete']:
            assert not meta['viewports']
            return None
        view, = meta['viewports']
        assert view['measure'] is None and view['name'] == 'Map'
        return view['geospatial']

    g = geo()
    def changed(old, new):
        return geo(fields=GEO.replace(old, new))

    check('MeasureGEO/Type', [changed('/Type /Measure', '') == g, changed('/Measure', '/Wrong')], [True, None])
    check('MeasureGEO/Subtype', [g is not None, changed('/GEO', '/RL'), changed('/GEO', '/Unknown')], [True, None, None])
    check('MeasureGEO/Bounds', [g['bounds'], changed('.25 0', '2 0'), changed('1 .25]', '1]')],
          [[35, 5, 10, 65, 110, 65, 110, 20], None, None])
    check('MeasureGEO/GCS', [g['source']['epsg'], changed('10 0 R', '10 1 R'), changed('10 0 R', 'null')], [4326, None, None])
    check('MeasureGEO/DCS', [g['display']['epsg'], changed('11 0 R', 'null')['display'], changed('11 0 R', '11 1 R')],
          [3857, None, None])
    check('MeasureGEO/PDU', [g['units'], changed('/PDU', '/Other')['units'], changed('/KM ', '')], [['KM', 'HA', 'DEG'], [], None])
    for i, (unit, alt) in enumerate(zip(g['units'], ['FT', 'SQFT', 'GRD'])):
        check('ArrayOf3PDUNames/'+str(i), [changed('/'+unit, '/'+alt)['units'][i], changed('/'+unit, '/Bad')], [alt, None])
    check('MeasureGEO/LPTS', [g['pagePoints'], geo(local='[0 1]'), geo(local=LOCAL.replace('0', '-1', 1))],
          [[10, 5, 10, 65, 110, 65, 110, 5], None, None])
    check('MeasureGEO/GPTS', [g['groundPoints'], changed('10 21]', '10]'), changed('/GPTS', '/Absent')],
          [[10, 20, 12, 20, 12, 21, 10, 21], None, None])
    for model, label, code in [('GeographicCoordinateSystem', 'GEOGCS', 4326), ('ProjectedCoordinateSystem', 'PROJCS', 3857)]:
        base = '/Type /'+label+' '
        check(model+'/Type', [geo(source=base+'/EPSG '+str(code))['source']['type'], geo(source='/EPSG '+str(code)),
                              geo(source='/Type /Invalid /EPSG '+str(code))], [label, None, None])
        check(model+'/EPSG', [geo(source=base+'/EPSG '+v) is not None for v in (str(code), '0', '1.5', 'null')],
              [True, False, False, False])
        text = label+'["Local grid"]'
        check(model+'/WKT', [geo(source=base+'/WKT ('+text+')')['source'], geo(source=base+'/WKT <ff>')],
              [dict(type=label, epsg=None, wkt=text), None])
    projected = geo(source=PROJECTED, matrix=MATRIX)
    check('MeasureGEO/PCSM', [projected['groundPoints'], geo(matrix=MATRIX) == g, geo(source=PROJECTED, matrix=MATRIX[:-1])],
          [[300, 400, 298, 600, 398, 605, 400, 405], True, None])
    for i in range(12):
        values = MATRIX.copy()
        values[i] += 7
        result = geo(source=PROJECTED, matrix=values)
        # Only x, y and translation contribute to a two-dimensional page.
        expected = projected['groundPoints'].copy()
        row, col = divmod(i, 3)
        if col < 2:
            for point, vector in enumerate([(0, 0, 0, 1), (0, 1, 0, 1), (1, 1, 0, 1), (1, 0, 0, 1)]):
                expected[2*point+col] += 7*vector[row]
        values[i] = 'null'
        check('ArrayOf3DTransMatrix/'+str(i), [result['matrix'][i], result['groundPoints'], geo(source=PROJECTED, matrix=values)],
              [MATRIX[i]+7, expected, None])
    mixed = read(geo_document(document, vp='8 0 R 8 1 R << /BBox [0 0 1 1] >>'), boxes=True)[0]
    check('ArrayOfViewports/*', [mixed['viewportsComplete'], [v['name'] for v in mixed['viewports']]], [0, ['Map', None]])
    assert not read(geo_document(document), boxes=True, page=1)[0]['viewports']
    assert geo(local='['+'0 1 '*4097+']') is None
    assert geo(source=GEOGRAPHIC+' /WKT <410042>') is None
    assert geo(source=PROJECTED, matrix=MATRIX, fields=GEO.replace('10 21]', '10 null]')) is None


def gray_profile():
    # ICC v2 gray display profile with a D50 white point and a linear tone curve.
    from struct import pack, pack_into
    white = pack('>III', 63190, 65536, 54061)
    name = b'Linear gray\0'
    tags = [(b'desc', b'desc'+bytes(4)+pack('>I', len(name))+name+bytes(78)),
            (b'cprt', b'text'+bytes(4)+b'Public domain\0'),
            (b'wtpt', b'XYZ '+bytes(4)+white), (b'kTRC', b'curv'+bytes(8))]
    data = bytearray(132+12*len(tags))
    data[8:24] = b'\x02\x10\0\0mntrGRAYXYZ '
    pack_into('>6H', data, 24, 2025, 1, 1, 0, 0, 0)
    data[36:40] = b'acsp'
    data[68:80] = white
    pack_into('>I', data, 128, len(tags))
    for i, (sig, value) in enumerate(tags):
        pack_into('>4sII', data, 132+12*i, sig, len(data), len(value))
        data.extend(value+bytes(-len(value) % 4))
    pack_into('>I', data, 0, len(data))
    return bytes(data)


INTENT = ('/Type /OutputIntent /S /GTS_PDFX /OutputConditionIdentifier (Press) '
          '/OutputCondition (Proof) /RegistryName (https://www.color.org) /Info <FEFF004100F1> /DestOutputProfile 9 0 R')


def output_document(document, fields=INTENT, attrs='/N 1', raw=None, page='[8 0 R]', catalog='[10 0 R]',
                    content=MARK, media='0 0 120 80'):
    profile = stream(attrs, (gray_profile() if raw is None else raw).decode('latin1'))
    return document(content, attributes='/OutputIntents '+page, media=media,
                    catalog='/Version /2.0 /OutputIntents '+catalog, extra=[f'<< {fields} >>'.encode(), profile,
                    b'<< /S /GTS_PDFA1 /OutputConditionIdentifier (Archive) >>', b'<FEFF004F00F1>'])


REFERENCE = ('/ProfileName <FEFF0050007200FC00660065006E> /ProfileCS (CMYK) /ICCVersion <04300000> '
             '/CheckSum <00FF112233445566778899AABBCCDDEE> /ColorantTable [/Cyan /Magenta /Yellow /Black] '
             '/URLs [10 0 R 11 0 R]')
PROFILE_URLS = ['https://www.color.org/profiles/', 'https://www.color.org/registry/']


def referenced_profile(document, fields=REFERENCE, ref='9 0 R', content=MARK, media='0 0 120 80'):
    return document(content, attributes='/OutputIntents [8 0 R]', catalog='/Version /2.0', media=media,
                    extra=[f'<< /Type /OutputIntent /S /GTS_PDFX /OutputConditionIdentifier (Press) /DestOutputProfileRef {ref} >>'.encode(),
                           f'<< {fields} >>'.encode(),
                           *[f'<< /Type /Filespec /FS /URL /F ({url}) >>'.encode() for url in PROFILE_URLS],
                           b'/Spot#20Orange', b'(RGB )'])


def compare_profile_references(document, read, check):
    def inspect(fields=REFERENCE, ref='9 0 R'):
        meta, pixel = read(referenced_profile(document, fields, ref), boxes=True)
        assert pixel(20, 20) == '000000' and pixel(90, 20) == 'ffffff'
        intent, = meta['outputIntents']
        assert intent['identifier'] == 'Press' and intent['profile'] is None
        return meta['outputIntentsComplete'], intent['profileReference']

    def field(key, name, tokens):
        cases = [inspect('/'+key+' '+token) for token in tokens]
        return [(ok, ref[name]) for ok, ref in cases]

    check('OutputIntents/DestOutputProfileRef', [(ok, ref is not None) for ok, ref in
          [inspect(ref=v) for v in ('9 0 R', 'null', '9 1 R', '[]', '<< /ProfileName (Inline) >>')]],
          [(1, True), (1, False), (0, False), (0, False), (1, True)])
    check('DestOutputProfileRef/ProfileName', [inspect()[1]['name'], field('ProfileName', 'name', ['(Sheet)', '/Wrong'])],
          ['Prüfen', [(1, 'Sheet'), (0, None)]])
    check('DestOutputProfileRef/ProfileCS', field('ProfileCS', 'colorSpace', ['13 0 R', '(CMYK)', '<410042>', '13 1 R']),
          [(1, 'RGB '), (1, 'CMYK'), (0, None), (0, None)])
    check('DestOutputProfileRef/ICCVersion', field('ICCVersion', 'versionHex', ['<04300000>', '<02100000>', '4.3']),
          [(1, '04300000'), (1, '02100000'), (0, None)])
    check('DestOutputProfileRef/CheckSum', field('CheckSum', 'checksumHex', ['<00FF112233445566778899AABBCCDDEE>', '<0001>', '/Bad']),
          [(1, '00ff112233445566778899aabbccddee'), (0, None), (0, None)])
    check('DestOutputProfileRef/ColorantTable', field('ColorantTable', 'colorants', ['[/Black /Cyan]', '[/Cyan /Black]', '/Bad']),
          [(1, ['Black', 'Cyan']), (1, ['Cyan', 'Black']), (0, [])])
    check('ArrayOfNamesGeneral/*', field('ColorantTable', 'colorants', ['[/Cyan 12 0 R]', '[/A (B) /C]', '[/A 12 1 R /C]']),
          [(1, ['Cyan', 'Spot Orange']), (0, []), (0, [])])
    check('DestOutputProfileRef/URLs', field('URLs', 'urls', ['[11 0 R 10 0 R]', '[]', 'null']),
          [(1, PROFILE_URLS[::-1]), (0, []), (1, [])])
    bad = ['10 1 R', '(path)', '<< /FS /Unix /F (file) >>', '<< /Type /Wrong /FS /URL /F (bad) >>',
           '<< /FS /URL /F <410042> >>', '<< /FS /URL >>']
    check('ArrayOfURLs/*', field('URLs', 'urls', ['[10 0 R '+v+' 11 0 R]' for v in bad]), [(0, PROFILE_URLS)]*len(bad))
    assert field('URLs', 'urls', ['['+'10 0 R '*257+']']) == [(0, [])]
    assert inspect('/ColorantTable [/Cyan 12 1 R] /URLs [10 0 R]')[1]['urls'] == PROFILE_URLS[:1]


def compare_output(document, read, check):
    import zlib
    def result(index=0, **opts):
        meta, pixel = read(output_document(document, **opts), boxes=True, page=index)
        if not index:
            assert pixel(20, 20) == '000000' and pixel(90, 20) == 'ffffff'
        return meta['outputIntentsComplete'], meta['pageOutputIntents'], meta['outputIntents']

    def ids(**opts):
        ok, local, intents = result(**opts)
        return ok, local, [i['identifier'] for i in intents]

    check('Catalog/OutputIntents', [ids(index=1, catalog=a) for a in ('null', '[10 0 R]', '10 1 R')],
          [(1, 0, []), (1, 0, ['Archive']), (0, 0, [])])
    check('PageObject/OutputIntents', [ids(page=a) for a in ('null', '[8 0 R]', '[]', '8 1 R')],
          [(1, 0, ['Archive']), (1, 1, ['Press']), (1, 1, []), (0, 0, [])])
    check('ArrayOfOutputIntents/*', ids(page='[10 0 R 8 1 R 8 0 R]'), (0, 1, ['Archive', 'Press']))
    check('OutputIntents/Type', [ids(fields=INTENT.replace('/OutputIntent', t)) for t in ('null', '/OutputIntent', '/Bad')],
          [(1, 1, ['Press']), (1, 1, ['Press']), (0, 1, [])])
    choices = ['GTS_PDFA1', 'GTS_PDFX', 'ISO_PDFE1']
    check('OutputIntents/S', [[i['subtype'] for i in result(fields=INTENT.replace('GTS_PDFX', t))[2]]
          for t in choices+['Wrong']], [[t] for t in choices]+[[]])
    check('OutputIntents/OutputConditionIdentifier', [ids(fields=INTENT.replace('(Press)', v)) for v in ('11 0 R', 'null', '42')],
          [(1, 1, ['Oñ']), (0, 1, []), (0, 1, [])])
    for key, field, token, value in [('OutputCondition', 'condition', '(Proof)', 'Proof'),
              ('RegistryName', 'registry', '(https://www.color.org)', 'https://www.color.org'), ('Info', 'info', '<FEFF004100F1>', 'Añ')]:
        cases = [result(fields=INTENT.replace(token, v)) for v in (token, 'null', '11 0 R', '11 1 R')]
        check('OutputIntents/'+key, [(ok, items[0][field]) for ok, _, items in cases], [(1, value), (1, None), (1, 'Oñ'), (0, None)])

    def profile(attrs='/N 1', **opts):
        ok, _, items = result(attrs=attrs, **opts)
        assert items[0]['identifier'] == 'Press'
        p = items[0]['profile']
        assert ok == (p is not None)
        return p

    gray = gray_profile()
    p = profile()
    check('OutputIntents/DestOutputProfile', [p['objectNumber'], p['deviceClass'], p['version'],
          profile(fields=INTENT.replace('9 0 R', '9 1 R')), profile(raw=gray.replace(b'acsp', b'xxxx'))], [9, 'mntr', '2.1.0', None, None])
    check('ICCProfileStream/N', [p['components'], p['colorSpace'], profile('/N 3'), profile('')], [1, 'GRAY', None, None])
    check('ICCProfileStream/Alternate', [p['alternate'], profile('/N 1 /Alternate /DeviceGray') == p,
          profile('/N 1 /Alternate /DeviceRGB')], ['DeviceGray', True, None])
    check('ICCProfileStream/Range', [p['range'], profile('/N 1 /Range [.1 .9]')['range'],
          profile('/N 1 /Range [1 0]'), profile('/N 1 /Range [0]')], [[0, 1], [.1, .9], None, None])
    packed = zlib.compress(gray)
    flate = '/N 1 /Filter /FlateDecode'
    q = profile(flate, raw=packed)
    check('ICCProfileStream/Length', [p['encodedLength'], q['encodedLength'], profile(raw=gray[:-1])], [len(gray), len(packed), None])
    check('ICCProfileStream/Filter', [q['decodedLength'], q['version'], profile(flate, raw=gray)], [len(gray), '2.1.0', None])
    predicted = zlib.compress(b'\0'+gray)
    params = f' /DecodeParms << /Predictor 12 /Columns {len(gray)} >>'
    check('ICCProfileStream/DecodeParms', [profile(flate+params, raw=predicted)['decodedLength'], profile(flate, raw=predicted)],
          [len(gray), None])
    dl = profile(flate+' /DL 123', raw=packed)
    check('ICCProfileStream/DL', [p['declaredLength'], dl['declaredLength'], dl['decodedLength'], profile('/N 1 /DL -1')],
          [None, 123, len(gray), None])
    assert profile('/N 1 /F (outside.icc)') is None
    assert profile('/N 1 /Filter 11 1 R') is None
    for raw, complete in [(gray, True), (gray[:-1], False)]:
        ok, _, items = result(raw=raw, page='[8 0 R 10 0 R 8 0 R]')
        assert ok == complete and items[0]['profile'] == items[2]['profile'] and items[1]['profile'] is None
    assert ids(page='['+'8 0 R '*65+']') == (0, 1, [])


REQUIREMENTS = ('3DMarkup AcroFormInteract Action Attachment AttachmentEditing Collection CollectionEditing '
                'DPartInteract DigSig DigSigMDP DigSigValidation EnableJavaScripts Encryption Geospatial2D '
                'Geospatial3D Markup Multimedia Navigation OCAutoStates OCInteract PRC RichMedia STEP '
                'SeparationSimulation Transitions U3D glTF').split()
HANDLERS = '[<< /Type /ReqHandler /S /NoOp >> 9 0 R]'
EXTENSIONS = ('<< /Type /Extensions /ADBE [<< /BaseVersion /1.7 /ExtensionLevel 3 >> '
              '<< /BaseVersion /2.0 /ExtensionLevel 7 /URL (https://www.adobe.com/) >>] >>')


def requirement_document(document, entries, value='8 0 R', **options):
    return document(options.pop('content', MARK), catalog='/Version /2.0 /Requirements '+value,
                    extra=[('['+entries+']').encode(), b'<< /Type /ReqHandler /S /JS /Script <FEFF004E00F1> >>',
                           b'<< /Type /Sig /Filter /Adobe.PPKLite >>', b'<< /Filter /Standard >>'], **options)


def declarations(kinds=REQUIREMENTS, fields='/Type /Requirement /V /2.0 /RH '+HANDLERS, penalties=True):
    entries = []
    for index, kind in enumerate(kinds):
        target = ' /Encrypt 11 0 R' if kind == 'Encryption' else ' /DigSig 10 0 R' if kind.startswith('DigSig') else ''
        penalty = f' /Penalty {index%101}' if penalties else ''
        entries.append(f'<< /S /{kind} {fields}{penalty}{target} >>')
    return ' '.join(entries)


def timed_requirements(document, count):
    return requirement_document(document, declarations(REQUIREMENTS[:count]), media='0 0 120 120',
                                content='1 0 0 rg 0 0 60 120 re f')


def compare_requirements(document, read, check):
    def inspect(entries='', value='8 0 R', page=0):
        result, pixel = read(requirement_document(document, entries, value), boxes=True, page=page)
        if not page:
            assert pixel(20, 20) == '000000' and pixel(90, 20) == 'ffffff'
        return result['requirementsComplete'], result['requirements']

    def batch(fields):
        complete, items = inspect(declarations(fields=fields, penalties=False))
        assert len(items) == len(REQUIREMENTS)
        return complete, items

    valid, full = inspect(declarations())
    assert valid and inspect(declarations(), page=1) == (valid, full)
    check('Catalog/Requirements', [inspect(value=v) for v in ('null', '[]', '8 1 R', '<< >>')],
          [(1, []), (1, []), (0, []), (0, [])])
    ok, mixed = inspect('<< /S /Markup >> 9 1 R null << /S /Future >> << /S /gl#54F >>')
    check('ArrayOfRequirements/*', (ok, [v['kind'] for v in mixed]), (0, ['Markup', 'glTF']))
    default_ok, defaults = batch('')
    single_ok, single = batch('/RH 9 0 R /V '+EXTENSIONS+' /Penalty 100')
    bad_version, versions = batch('/V 1.7')
    bad_handler, handlers = batch('/RH 9 1 R')
    assert default_ok and single_ok and not bad_version and not bad_handler
    expected_handlers = [dict(kind='NoOp', script=None), dict(kind='JS', script='Nñ')]
    expected_extensions = [dict(prefix='ADBE', base='1.7', level=3), dict(prefix='ADBE', base='2.0', level=7)]
    for i, kind in enumerate(REQUIREMENTS):
        key = 'Requirements'+kind+'/'
        item, base, one = full[i], defaults[i], single[i]
        check(key+'Type', (item['kind'], base['kind'], inspect(f'<< /S /{kind} /Type /Wrong >>')),
              (kind, kind, (0, [])))
        check(key+'S', (item['kind'], inspect(f'<< /Type /Requirement /S ({kind}) >>')), (kind, (0, [])))
        check(key+'V', (base['version'], item['version'], one['extensions'], versions[i]['version']),
              (None, '2.0', expected_extensions, None))
        check(key+'RH', [v['handlers'] for v in (base, item, one, handlers[i])],
              [[], expected_handlers, expected_handlers[1:], []])
        check(key+'Penalty', [base['penalty'], item['penalty'], one['penalty']], [100, i, 100])
        if kind.startswith('DigSig') or kind == 'Encryption':
            encrypt = kind == 'Encryption'
            name = 'Encrypt' if encrypt else 'DigSig'
            stale, partial = inspect(f'<< /S /{kind} /{name} 10 1 R >>')
            check(key+name, (item['targetNumber'], item['targetGeneration'], item['filter'], stale, partial[0]['filter']),
                  (11 if encrypt else 10, 0, 'Standard' if encrypt else 'Adobe.PPKLite', 0, None))
    for value in ('101', '-1', '2.5', '9 1 R'):
        ok, items = batch('/Penalty '+value)
        assert not ok and all(v['penalty'] is None for v in items)
    assert not inspect('<< /S /Encryption >>')[0]
    assert inspect('<< /S /Action /Penalty null >>')[1][0]['penalty'] == 100
    shared = '<< /S /Action /RH ['+'9 0 R '*512+'] >>'
    ok, limited = inspect(shared*3)
    assert not ok and [len(r['handlers']) for r in limited] == [512, 512, 0]
    ok, partial = inspect('<< /S /Action /V '+EXTENSIONS.replace('/ExtensionLevel 3', '/ExtensionLevel (bad)')+' >>')
    assert not ok and partial[0]['extensions'] == expected_extensions[1:]
    assert inspect('<< /S /DigSig >>')[0]
    assert inspect('<< /S /Action >> '*257) == (0, [])
    assert not inspect('<< /S /Action /RH ['+'9 0 R '*1025+'] >>')[0]
    assert not inspect('<< /S /Action /V << /ADBE ['+'<< /BaseVersion /1.7 /ExtensionLevel 1 >> '*257+'] >> >>')[0]

    def handler(value):
        complete, items = inspect('<< /S /Navigation /RH '+value+' >>')
        return complete, items[0]['handlers']

    check('ArrayOfRequirementsHandlers/*', handler('[9 0 R 9 1 R << /S /NoOp >>]'), (0, expected_handlers[::-1]))
    check('RequirementsHandler/Type', [handler('<< /S /NoOp /Type /'+t+' >>') for t in ('ReqHandler', 'Requirement')],
          [(1, expected_handlers[:1]), (0, [])])
    check('RequirementsHandler/S', [handler('<< /S /'+t+' >>') for t in ('JS', 'NoOp', 'Launch')],
          [(1, [dict(kind='JS', script=None)]), (1, expected_handlers[:1]), (0, [])])
    check('RequirementsHandler/Script', [handler(v) for v in ('9 0 R', '<< /S /JS /Script /Wrong >>')],
          [(1, expected_handlers[1:]), (0, [dict(kind='JS', script=None)])])


def compare_pages(document, read, check):
    compare_presentation(document, read, check)
    compare_print(document, read, check)
    compare_transitions(document, read, check)
    compare_metadata(document, read, check)
    compare_viewports(document, read, check)
    compare_geo(document, read, check)
    compare_output(document, read, check)
    compare_profile_references(document, read, check)
    compare_requirements(document, read, check)

    def size(**opts):
        page = read(nested(document, **opts))
        return page[1] if page else None

    for key, opts in [('Catalog/Pages', dict(pages='2 1 R')), ('PageTreeNodeRoot/Type', dict(root_type='Page')),
                      ('PageTreeNode/Type', dict(node_type='NotPages')), ('PageTreeNode/Parent', dict(node_parent='8 0 R')),
                      ('PageObject/Type', dict(page_type='Leaf')), ('PageObject/Parent', dict(parent='2 0 R')),
                      ('PageTreeNode/Count', dict(count=0))]:
        check(key, [size(), size(**opts)], [(120, 80), None])
    check('PageTreeNode/Kids', [size(children=k) for k in ('4 0 R 9 0 R', '9 0 R 4 0 R')],
          [(120, 80), (50, 70)])
    check('ArrayOfPageTreeNodeKids/*', [read(nested(document, children=k), 1) is not None
                                       for k in ('4 0 R 9 0 R', '4 0 R 9 1 R')], [True, False])
    assert read(nested(document), 2)[1] == (40, 60)
    assert size(children='8 0 R') is None and size(parent='8 1 R') is None
    for key, fields, override, expected in [('MediaBox', '[0 0 110 60]', '[0 0 30 50]', [(110, 60), (30, 50)]),
                                            ('CropBox', '[10 10 110 70]', '[0 0 40 20]', [(100, 60), (40, 20)]),
                                            ('Rotate', '-90', '180', [(80, 120), (120, 80)])]:
        prefix = '/'+key+' '
        check('PageTreeNode/'+key, [size(fields=prefix+fields, leaf=prefix+value)
                                    for value in ('null', override)], expected)
    def color(**opts):
        return read(nested(document, **opts))[4](20, 20)
    check('PageTreeNodeRoot/Resources', [color(root_color=i) for i in (10, 11)], ['ff0000', '0000ff'])
    resources = '/Resources << /XObject << /Mark 11 0 R >> >>'
    check('PageTreeNode/Resources', [color(fields=v) for v in ('', resources)], ['ff0000', '0000ff'])
    assert color(fields=resources, leaf=resources.replace('11 0 R', '10 0 R')) == 'ff0000'
    def boxes(fields):
        return read(nested(document, fields=CROP, leaf=fields), boxes=True)[0]
    default, production = boxes(''), boxes(BOXES)
    for key, rect in [('BleedBox', [11, 11, 109, 69]), ('TrimBox', [12, 12, 108, 68]), ('ArtBox', [15, 15, 105, 65])]:
        check('PageObject/'+key, [default[key], production[key]], [[10, 10, 110, 70], rect])
    assert boxes('/ArtBox [105 65 15 15]')['ArtBox'] == production['ArtBox']
    assert size(fields='/CropBox [150 65 -10 10]') == (120, 55)
    assert size(fields='/CropBox [125 0 135 10]') is None
    assert size(fields='/UserUnit 2 /Rotate 45') is None
    assert size(fields='/UserUnit 2') == (120, 80)  # Not inheritable.
    for bad in ('0', '-1', '/Wrong'):
        assert size(leaf='/UserUnit '+bad) is None
    # A fixed edge preserves the raster. Physical zoom changes layer visibility.
    observed = []
    for unit in ('1', '1.5'):
        pdf = document('/OC /Layer BDC 0 0 60 80 re f EMC', attributes='/UserUnit '+unit,
                       resources='/Properties << /Layer 8 0 R >>',
                       extra=[b'<< /Type /OCG /Name (Zoom) /Usage << /Zoom << /min 1 >> >> >>'],
                       catalog='/OCProperties << /OCGs [8 0 R] /D << /AS [<< /Event /View /Category [/Zoom] /OCGs [8 0 R] >>] >> >>')
        _, physical, raster, _, pixel = read(pdf)
        observed.append((physical, raster, pixel(20, 20)))
    check('PageObject/UserUnit', observed, [((120, 80), (120, 80), '000000'), ((180, 120), (120, 80), 'ffffff')])
    assert boxes('/UserUnit 1.125 /Rotate -90')['size'] == [67.5, 112.5]
    # The second branch begins after 16 leaves. Equal local indices must
    # remain distinct, including on a cache hit after visiting the other branch.
    branches = []
    for parent, start in ((8, 10), (9, 26)):
        kids = ' '.join(f'{i} 0 R' for i in range(start, start+16))
        branches.append(f'<< /Type /Pages /Count 16 /Parent 2 0 R /Kids [{kids}] >>'.encode())
    leaves = [f'<< /Type /Page /Parent {p} 0 R >>'.encode() for p in (8, 9) for _ in range(16)]
    targets = [25, 41, 12, 28, 25, 41]
    notes = [f'<< /Subtype /Link /Rect [0 0 10 10] /Dest [{n} 0 R /Fit] >>'.encode() for n in targets]
    refs = ' '.join(f'{i} 0 R' for i in range(42, 48))
    data = document('', attributes=f'/Annots [{refs}]', kids='4 0 R 8 0 R 9 0 R 3 0 R',
                    page_count=34, extra=branches+leaves+notes)
    result = read(data, links=True)[0]
    assert result['complete'] and [link['page'] for link in result['links']] == [16, 32, 3, 19, 16, 32]
    # Both orders exceed the old repeated sibling-scan budget on a wide tree.
    for ascending in (False, True):
        data = linked_index(document, 480, 6200, ascending)
        result, pixel = read(data, links=True)
        assert result['complete'] and pixel(20, 20) == 'ff0000' and pixel(100, 20) == 'ffffff'
        assert [link['page'] for link in result['links']] == list(range(5720, 6200))[::1 if ascending else -1]


def compare_references(geo_only=False, output_only=False, requirements_only=False):
    from io import BytesIO
    import json
    from pathlib import Path
    import subprocess
    import tempfile
    import pymupdf
    from pypdf import PdfReader
    from run import HERE, MODULE, document
    from test_files import reference_portfolio

    with tempfile.TemporaryDirectory() as tmp:
        probe = Path(tmp)/'probe'
        flags = subprocess.check_output(['pkg-config', '--cflags', '--libs', 'cairo', 'zlib'], text=True)
        subprocess.run(['cc', '-std=c99', '-O3', '-Wall', '-Wextra', '-Werror', '-I', MODULE,
                        HERE/'probe.c', MODULE/'reader.c', '-o', probe, *flags.split(), '-lm'], check=True)
        if geo_only or output_only or requirements_only:
            def read(data, boxes, page=0):
                header, body = subprocess.check_output([probe, '--boxes', str(page)], input=data).split(b'\n', 1)
                note, pixels = body[int(header.split()[-1]):].split(b'\n', 1)
                def rgb(x, y):
                    start = 3*((79-y)*120+x)
                    return pixels[start:start+3].hex()
                return json.loads(note), rgb
            seen = set()
            def check(key, actual, expected):
                assert actual == expected and key not in seen, (key, actual, expected)
                seen.add(key)
            if requirements_only:
                compare_requirements(document, read, check)
            elif output_only:
                compare_output(document, read, check)
                compare_profile_references(document, read, check)
            else:
                compare_viewports(document, read, check)
                compare_geo(document, read, check)
            assert seen <= {f['id'] for f in json.loads((HERE/'inventory.json').read_text())['features']}
            print(len(seen), 'focused page checks passed')
        if requirements_only or not (geo_only or output_only):
            extended = declarations(fields='/V '+EXTENSIONS+' /RH 9 0 R', penalties=False)
            for data in (timed_requirements(document, 1), timed_requirements(document, 27),
                         requirement_document(document, extended)):
                _, note, pixels = subprocess.check_output([probe, '--boxes', '0'], input=data).split(b'\n', 2)
                actual = json.loads(note)
                source = PdfReader(BytesIO(data)).trailer['/Root']['/Requirements']
                assert actual['requirementsComplete'] and len(actual['requirements']) == len(source)
                for item, declared in zip(actual['requirements'], source):
                    assert item['kind'] == declared['/S'][1:] and item['penalty'] == declared.get('/Penalty', 100)
                    version = declared['/V']
                    if isinstance(version, dict):
                        assert item['extensions'] == [dict(prefix='ADBE', base=e['/BaseVersion'][1:], level=e['/ExtensionLevel'])
                                                      for e in version['/ADBE']]
                    else:
                        assert item['version'] == version[1:]
                    handlers = declared['/RH']
                    if isinstance(handlers, dict):
                        handlers = [handlers]
                    assert item['handlers'] == [dict(kind=h.get_object()['/S'][1:], script=h.get_object().get('/Script'))
                                                for h in handlers]
                    for key in ('/DigSig', '/Encrypt'):
                        if key in declared:
                            target = declared.raw_get(key)
                            assert (item['targetNumber'], item['targetGeneration'], item['filter']) == (
                                target.idnum, target.generation, target.get_object()['/Filter'][1:])
                with pymupdf.open(stream=bytes(data), filetype='pdf') as pdf:
                    assert pixels == pdf[0].get_pixmap().samples
            print('pypdf matched 1, 27 and 27 requirements and MuPDF matched all three full rasters.')
            if requirements_only:
                return
        if not geo_only:
            import zlib
            from PIL import ImageCms
            data = referenced_profile(document)
            _, note, pixels = subprocess.check_output([probe, '--boxes', '0'], input=data).split(b'\n', 2)
            meta = json.loads(note)
            assert meta['outputIntentsComplete']
            actual = meta['outputIntents'][0]['profileReference']
            declared = PdfReader(BytesIO(data)).pages[0]['/OutputIntents'][0].get_object()['/DestOutputProfileRef']
            assert actual['name'] == declared['/ProfileName'] and actual['colorSpace'] == declared['/ProfileCS']
            assert actual['versionHex'] == declared['/ICCVersion'].original_bytes.hex()
            assert actual['checksumHex'] == declared['/CheckSum'].original_bytes.hex()
            assert actual['colorants'] == [v[1:] for v in declared['/ColorantTable']]
            assert actual['urls'] == [v.get_object()['/F'] for v in declared['/URLs']]
            with pymupdf.open(stream=bytes(data), filetype='pdf') as pdf:
                assert pixels == pdf[0].get_pixmap().samples
            print('pypdf matched external profile fields, binary values and ordered URLs. MuPDF matched all pixels.')
            srgb = ImageCms.ImageCmsProfile(ImageCms.createProfile('sRGB')).tobytes()
            for raw, channels in [(gray_profile(), 1), (srgb, 3)]:
                for compressed in (False, True):
                    attrs = f'/N {channels} /DL {len(raw)}'
                    encoded = raw
                    if compressed:
                        encoded = zlib.compress(raw)
                        attrs += ' /Filter /FlateDecode'
                    data = output_document(document, attrs=attrs, raw=encoded)
                    ref = PdfReader(BytesIO(data))
                    for index, page in enumerate(ref.pages):
                        header, body = subprocess.check_output([probe, '--boxes', str(index)], input=data).split(b'\n', 1)
                        note, pixels = body[int(header.split()[-1]):].split(b'\n', 1)
                        result = json.loads(note)
                        assert result['outputIntentsComplete'] and result['pageOutputIntents'] == ('/OutputIntents' in page)
                        owner = page if '/OutputIntents' in page else ref.trailer['/Root']
                        declared = owner['/OutputIntents'][0].get_object()
                        intent, = result['outputIntents']
                        assert intent['identifier'] == declared['/OutputConditionIdentifier'] and intent['subtype'] == declared['/S'][1:]
                        if index:
                            assert intent['profile'] is None
                            continue
                        for key, field in [('OutputCondition', 'condition'), ('Info', 'info'), ('RegistryName', 'registry')]:
                            assert intent[field] == declared['/'+key]
                        icc = declared['/DestOutputProfile']
                        assert icc.get_data() == raw
                        cms = ImageCms.ImageCmsProfile(BytesIO(icc.get_data())).profile
                        profile = intent['profile']
                        assert profile['objectNumber'] == icc.indirect_reference.idnum and profile['components'] == icc['/N']
                        assert profile['colorSpace'] == cms.xcolor_space.strip() and profile['deviceClass'] == cms.device_class
                        assert profile['version'] == f'{cms.version:.1f}.0' and profile['range'] == [0, 1]*channels
                        assert profile['decodedLength'] == len(raw) and profile['encodedLength'] == len(encoded)
                        with pymupdf.open(stream=bytes(data), filetype='pdf') as pdf:
                            assert pdf.xref_stream(profile['objectNumber']) == raw
                            assert pixels == pdf[0].get_pixmap().samples
            print('pypdf, Little CMS and MuPDF matched raw and compressed gray and RGB output profiles and page pixels.')
            if output_only:
                return
        for source, matrix in [(GEOGRAPHIC, MATRIX), (PROJECTED, None), (PROJECTED, MATRIX)]:
            data = geo_document(document, source=source, matrix=matrix, local='[.25 .5 0 1 1 1 1 0]')
            _, note, pixels = subprocess.check_output([probe, '--boxes', '0'], input=data).split(b'\n', 2)
            geo = json.loads(note)['viewports'][0]['geospatial']
            vp = PdfReader(BytesIO(data)).pages[0]['/VP'][0].get_object()
            m = vp['/Measure']
            x0, y0, x1, y1 = vp['/BBox']
            for key, name in [('LPTS', 'pagePoints'), ('Bounds', 'bounds')]:
                coords = m['/'+key]
                assert geo[name] == [(1-f)*lo+f*hi for f, lo, hi in zip(coords, [x0, y0]*4, [x1, y1]*4)]
            assert geo['source']['epsg'] == m['/GCS']['/EPSG'] and geo['display']['epsg'] == m['/DCS']['/EPSG']
            assert geo['units'] == [unit[1:] for unit in m['/PDU']]
            if '/PCSM' in m and m['/GCS']['/Type'] == '/PROJCS':
                columns = [m['/PCSM'][i::3] for i in range(2)]
                points = zip(m['/LPTS'][::2], m['/LPTS'][1::2])
                assert geo['groundPoints'] == [sum(a*b for a, b in zip([x, y, 0, 1], col)) for x, y in points for col in columns]
            else:
                assert geo['groundPoints'] == m['/GPTS'] and geo['matrix'] == []
            with pymupdf.open(stream=bytes(data), filetype='pdf') as pdf:
                assert pixels == pdf[0].get_pixmap().samples
        print('pypdf and analytical transforms matched three map registrations. MuPDF matched every pixel.')
        if geo_only:
            return
        data = print_document(document)
        ref = PdfReader(BytesIO(data))
        prefs = ref.trailer['/Root']['/ViewerPreferences']
        bounds = prefs['/PrintPageRange']
        selected = {n-1 for lo, hi in zip(bounds[::2], bounds[1::2]) for n in range(lo, hi+1)}
        for index, page in enumerate(ref.pages):
            header, body = subprocess.check_output([probe, '--boxes', str(index)], input=data).split(b'\n', 1)
            note, pixels = body[int(header.split()[-1]):].split(b"\n", 1)
            actual = json.loads(note)['presentation']
            assert actual['complete'] and actual['printSelected'] == (index in selected)
            assert actual['printPageRange'] == bounds and actual['numCopies'] == prefs['/NumCopies']
            assert actual['duplex'] == prefs['/Duplex'][1:] and actual['printScaling'] == prefs['/PrintScaling'][1:]
            assert actual['enforcePrintScaling'] == (prefs['/Enforce'][0].get_object() == '/PrintScaling')
            assert actual['pickTrayByPDFSize'] == bool(prefs['/PickTrayByPDFSize'])
            declared = page.get('/BoxColorInfo')
            assert len(actual['boxGuides']) == (len(declared.get_object()) if declared else 0)
            for g in actual['boxGuides']:
                style = declared.get_object()['/'+g['box']]
                assert g['rect'] == list(getattr(page, g['box'].lower()))
                assert g['color'] == '#'+''.join(f'{int(c*255+.5):02x}' for c in style.get('/C', [0]*3))
                assert g['width'] == style.get('/W', 1)
                assert g['dashes'] == (style['/D'] if '/D' in style else [3] if style.get('/S') == '/D' else [])
            if index == 0:
                with pymupdf.open(stream=bytes(data), filetype='pdf') as pdf:
                    assert pixels == pdf[0].get_pixmap().samples
        print('pypdf matched print selection on both pages and four guide styles. MuPDF matched the full guide page.')
        data = measured(document)
        _, note, pixels = subprocess.check_output([probe, '--boxes', '0'], input=data).split(b'\n', 2)
        view = json.loads(note)['viewports'][0]
        ref = PdfReader(BytesIO(data)).pages[0]['/VP'][0].get_object()
        x, y, x2, y2 = ref['/BBox']
        scale = ref['/Measure']
        fact = lambda k: scale['/'+k][0].get_object()['/C']
        m = view['measure']
        assert view['name'] == ref['/Name'] and m['origin'] == scale['/O']
        assert m['width'] == abs(x2-x)*fact('X') and m['height'] == abs(y2-y)*fact('Y')
        assert m['width']*m['height']*m['yToX'] == 600 == abs((x2-x)*(y2-y))*fact('X')*fact('Y')*scale['/CYX']
        with pymupdf.open(stream=bytes(data), filetype='pdf') as pdf:
            assert pixels == pdf[0].get_pixmap().samples
        print('pypdf verified calibrated viewport dimensions and area. MuPDF matched all pixels.')
        reference_portfolio(document, probe)
        fields = ('/Title (Notes) /Author <FEFF004100F1> /Creator (Writer) /Producer (Printer) '
                  '/Subject (Proof) /Keywords (red, blue) /Trapped /False /GTS_PDFXVersion (PDF/X-3:2002) '
                  "/CreationDate (D:20240229123456+05'45') /ModDate (D:20250102030405Z) /AAPL:Keywords [(red) (blue)]")
        data = metadata_document(document, fields, '/LastModified (D:20241231235959Z)', '/Lang (es-PY)')
        _, note, pixels = subprocess.check_output([probe, '--boxes', '0'], input=data).split(b'\n', 2)
        actual = json.loads(note)['metadata']
        reader = PdfReader(BytesIO(data))
        info = reader.metadata
        assert actual['complete'] and actual['language'] == reader.trailer['/Root']['/Lang']
        assert actual['created'] == info.creation_date.isoformat()
        assert actual['modified'] == info.modification_date.isoformat().replace('+00:00', 'Z')
        assert actual['appleKeywords'] == info['/AAPL:Keywords'] and actual['pdfxVersion'] == info['/GTS_PDFXVersion']
        assert actual['trapped'] == info['/Trapped'][1:]
        from datetime import datetime
        assert actual['pageModified'] == datetime.strptime(reader.pages[0]['/LastModified'], 'D:%Y%m%d%H%M%SZ').isoformat()+'Z'
        with pymupdf.open(stream=bytes(data), filetype='pdf') as pdf:
            for key in ('title', 'author', 'subject', 'keywords', 'creator', 'producer'):
                assert actual[key] == pdf.metadata[key] == info['/'+key.capitalize()]
            assert pixels == pdf[0].get_pixmap().samples
        print('pypdf and MuPDF verified document properties, dates and page raster.')
        m = pymupdf.mupdf
        params = dict(Split='/Dm /V /M /O', Blinds='/Dm /V', Box='/M /O', Wipe='/Di 180',
                      Glitter='/Di 315', Fly='/SS .5 /B true /Di 270 /M /O', Push='/Di 270')
        for style in STYLES:
            fields = f'/Type /Trans /S /{style} /D .25 {params.get(style, "")}'
            data = document(MARK, attributes='/Dur 3.5 /Trans 8 0 R', extra=[f'<< {fields} >>'.encode()])
            _, note, pixels = subprocess.check_output([probe, '--boxes', '0'], input=data).split(b'\n', 2)
            p = json.loads(note)['presentation']
            t = p['transition']
            with pymupdf.open(stream=bytes(data), filetype='pdf') as pdf:
                page = pdf[0]
                ref = m.FzTransition()
                _, dwell = m.fz_page_presentation(page.this, ref)
                key = 'NONE' if t['style'] == 'R' else t['style'].upper()
                assert p['complete'] and dwell == p['advanceAfter'] and ref.type == getattr(m, 'FZ_TRANSITION_'+key), style
                assert t['duration'] == ref.duration
                # MuPDF sets flags even for styles where they have no meaning.
                if style in ('Split', 'Blinds'):
                    assert t['vertical'] == ref.vertical
                if style in ('Split', 'Box', 'Fly'):
                    assert t['outward'] == ref.outwards
                if style in ('Wipe', 'Glitter', 'Fly', 'Push', 'Cover', 'Uncover'):
                    assert t['direction'] == ref.direction
                assert pixels == page.get_pixmap().samples
            if style == 'Fly':
                declared = PdfReader(BytesIO(data)).pages[0]['/Trans']
                assert t['scale'] == declared['/SS'] and t['opaque'] == declared['/B'].value
        print('MuPDF matched all 12 transition styles, timing and rasters. pypdf matched Fly scale and opacity.')
        prefs = ('/Direction /R2L /NonFullScreenPageMode /UseThumbs /ViewArea /ArtBox /ViewClip /TrimBox '
                 '/PrintArea /BleedBox /PrintClip /MediaBox /HideToolbar true /HideMenubar true '
                 '/HideWindowUI true /FitWindow true /CenterWindow true /DisplayDocTitle true')
        data = presentation_document(document, prefs, '/PageLayout /TwoPageRight /PageMode /FullScreen /OpenAction [3 0 R /Fit]')
        header, note, pixels = subprocess.check_output([probe, '--boxes', '0'], input=data).split(b'\n', 2)
        meta = json.loads(note)
        p = meta['presentation']
        ref = PdfReader(BytesIO(data))
        root = ref.trailer['/Root']
        declared = root['/ViewerPreferences']
        assert p['complete'] and p['layout'] == root['/PageLayout'][1:] and p['mode'] == root['/PageMode'][1:]
        assert p['windowMode'] == declared['/NonFullScreenPageMode'][1:] and p['windowTitle'] == ref.metadata.title
        assert p['rightToLeft'] == (declared['/Direction'] == '/R2L')
        for field in ('HideToolbar', 'HideMenubar', 'HideWindowUI', 'FitWindow', 'CenterWindow', 'DisplayDocTitle'):
            assert p[field] == declared['/'+field].value
        for field in ('ViewArea', 'ViewClip', 'PrintArea', 'PrintClip'):
            assert p[field] == ref.pages[0][declared['/'+field]]
        assert meta['openActions'][0]['page'] == ref.get_destination_page_number(ref.open_destination) == 1
        with pymupdf.open(stream=bytes(data), filetype='pdf') as pdf:
            assert pixels == pdf[0].get_pixmap(matrix=pymupdf.Matrix(1.2, 1.2)).samples
        print('pypdf matched viewer preferences and opening destination. MuPDF matched the requested raster.')
        total = 0
        for rotation in (0, 90, 180, 270):
            for unit in (1, 1.5):
                data = nested(document, fields=f'{CROP} /Rotate {rotation}', leaf=f'{BOXES} /UserUnit {unit}')
                header, note, pixels = subprocess.check_output([probe, '--boxes', '0'], input=data).split(b'\n', 2)
                meta = json.loads(note)
                ref = PdfReader(BytesIO(data)).pages[0]
                for key in ('MediaBox', 'CropBox', 'ArtBox', 'TrimBox', 'BleedBox', 'Rotate', 'UserUnit'):
                    assert meta[key] == ref['/'+key], (key, meta, ref)
                with pymupdf.open(stream=bytes(data), filetype='pdf') as pdf:
                    page = pdf[0]
                    assert meta['size'] == [page.rect.width, page.rect.height]
                    scale = 120 / max(page.rect.width, page.rect.height)
                    pix = page.get_pixmap(matrix=pymupdf.Matrix(scale, scale), alpha=False)
                    assert [pix.width, pix.height] == list(map(int, header.split()[3:5]))
                    assert pixels == pix.samples, (rotation, unit, sum(a != b for a, b in zip(pixels, pix.samples)))
                    total += pix.width*pix.height
        for count, width, size in [(480, 240, 2048), (480, 120, 1280), (48, 24, 4200), (480, 30, 720), (480, 30, 1024)]:
            data = linked_index(document, count, leaf_size=size, leaf_links=width)
            links = json.loads(subprocess.check_output([probe, '--links', '120'], input=data).split(b'\n', 2)[1])
            ref = PdfReader(BytesIO(data))
            names = ref.named_destinations
            assert len(names) == count//width*size and links['complete']
            expected = [ref.get_destination_page_number(names[n.get_object()['/Dest']]) for n in ref.pages[0]['/Annots']]
            assert [link['page'] for link in links['links']] == expected
            print(f'pypdf matched {count} targets across {count//width} leaves of {size} entries.')
        for ascending, legacy in ((False, False), (True, False), (False, True), (True, True)):
            data = linked_index(document, 480, ascending=ascending, legacy=legacy)
            links = json.loads(subprocess.check_output([probe, '--links', '120'], input=data).split(b'\n', 2)[1])
            ref = PdfReader(BytesIO(data))
            order = {page.indirect_reference.idnum: i for i, page in enumerate(ref.pages)}
            destinations = [n.get_object()['/Dest'] for n in ref.pages[0]['/Annots']]
            if legacy:
                names = ref.trailer['/Root']['/Dests']
                destinations = [names[key] for key in destinations]
            expected = [order[dest[0].idnum] for dest in destinations]
            assert links['complete'] and len(expected) == 480
            assert [link['page'] for link in links['links']] == expected
        print(f'MuPDF matched {total} pixels and physical sizes. pypdf matched eight page layouts and 1,920 direct and named link targets.')


if __name__ == '__main__':
    import argparse
    parser = argparse.ArgumentParser()
    focus = parser.add_mutually_exclusive_group()
    focus.add_argument('--requirements-only', action='store_true')
    focus.add_argument('--geo-only', action='store_true')
    focus.add_argument('--output-only', action='store_true')
    compare_references(**vars(parser.parse_args()))
