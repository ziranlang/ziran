"""Differential content-stream checks. Coordinates use PDF's bottom-left origin."""
import zlib


def stream(dictionary, content):
    data = content.encode('latin1')
    return (f'<< {dictionary} /Length {len(data)} >>\nstream\n'.encode()
            + data + b'\nendstream')


def lzw_codes(codes, early=1):
    # Fixed bit boundaries for a literal run after a clear. The first
    # code after the clear emits one byte without growing the dictionary.
    chunks = []
    position = 0
    for code in codes:
        width = 9 + sum(position >= boundary - early for boundary in (255, 767, 1791))
        chunks.append(format(code, f'0{width}b'))
        position = 0 if code == 256 else position + 1
    digits = ''.join(chunks)
    digits += '0' * (-len(digits) % 8)
    return int(digits, 2).to_bytes(len(digits)//8, 'big')


def stitching(functions, bounds, encode, domain='0 1', limits='', kind=3):
    return (f'<< /FunctionType {kind} /Domain [{domain}] /Functions [{functions}] '
            f'/Bounds [{bounds}] /Encode [{encode}] {limits} >>')


def solid(rgb):
    return f'<< /FunctionType 2 /Domain [0 1] /N 1 /C0 [{rgb}] /C1 [{rgb}] >>'


def mesh_stream(kind, coord=8, component=8, flag=8, columns=2, space='DeviceRGB', function='',
                decode=None, options='', compress=False, predictor=False, reuse=1, truncate=0, size=120):
    # Field boundaries may cross bytes. The next vertex starts on a new byte.
    corners = [(0, 0), (1, 0), (0, 1), (1, 1)]
    if kind == 4 and reuse == 2:
        corners[0], corners[1] = corners[1], corners[0]
    records = []
    scalar = function or space == 'DeviceGray'
    for i, (x, y) in enumerate(corners):
        fields = [(reuse if i == 3 else 0, flag)] if kind == 4 else []
        fields += [(x, coord), (y, coord)]
        fields += [(v, component) for v in ([x] if scalar else [x, y, x*y])]
        bits = ''.join(format(v if kind == 4 and j == 0 else v*((1 << n)-1), f'0{n}b')
                       for j, (v, n) in enumerate(fields))
        bits += '0'*(-len(bits) % 8)
        records.append(int(bits, 2).to_bytes(len(bits)//8, 'big'))
    raw = b''.join(records)
    if truncate:
        raw = raw[:-truncate]
    if predictor:
        options += f' /DecodeParms << /Predictor 12 /Columns {len(raw)} >>'
        raw = b'\x02'+raw
    if compress or predictor:
        raw = zlib.compress(raw)
        options += ' /Filter /FlateDecode'
    layout = f'/BitsPerFlag {flag}' if kind == 4 else f'/VerticesPerRow {columns}'
    if decode is None:
        decode = f'0 {size} 0 {size} '+('0 1' if scalar else '0 1 0 1 0 1')
    return stream(f'/ShadingType {kind} /ColorSpace /{space} {layout} /BitsPerCoordinate {coord} '
                  f'/BitsPerComponent {component} /Decode [{decode}] {function} {options}', raw.decode('latin1'))


def mesh_page(document, mesh, content='/S sh', size=120, resources=''):
    return document(content, media=f'0 0 {size} {size}', resources='/Shading << /S 8 0 R >> '+resources, extra=[mesh])


# Unit-square controls in PDF perimeter order, followed by the tensor interior.
PATCH_GRID = [(0, 0), (0, 1), (0, 2), (0, 3), (1, 3), (2, 3), (3, 3), (3, 2),
              (3, 1), (3, 0), (2, 0), (1, 0), (1, 1), (1, 2), (2, 2), (2, 1)]


def patch_records(kind, shape, reuse):
    points = [(x/3, y/3) for x, y in PATCH_GRID]
    colors = [(0, 0, 0), (0, 1, 0), (1, 1, 0), (1, 0, 0)]
    if shape in ('shared', 'join'):
        # Rotate the first net so its right boundary is edge 1, 2 or 3.
        def left(x, y):
            return (40*x+(30 if x == 3 and y in (1, 2) else 0))/255, y/3
        def right(x, y):
            return (120+45*x+(30 if x == 0 and y in (1, 2) else 0))/255, 1-y/3
        def rotate(x, y):
            for _ in range((2-reuse) % 4):
                x, y = y, 3-x
            return x, y
        first = [left(*rotate(x, y)) for x, y in PATCH_GRID]
        second = [right(x, y) for x, y in PATCH_GRID]
        def ramp(net):
            return [(int(shape == 'join' and net[i][0] == 1), net[i][1], 0) for i in (0, 3, 6, 9)]
        return [(0, first, ramp(first)), (reuse, second, ramp(second))]
    if shape == 'curve':
        points = [(x+(0.2 if 0 < x < 1 and (kind == 6 or 0 < y < 1) else 0), y) for x, y in points]
    elif shape == 'interior':
        x, y = points[12]
        points[12] = (x+.2, y)
    elif shape == 'bilinear':
        colors[2] = (1, 1, 1)
    elif shape == 'collapsed':
        # Use a span divisible by nine to represent every x*y pole exactly.
        points = [(x, x*y*252/255) for x, y in points]
        colors = [(x, 0, 0) for x, _, _ in colors]
    elif shape == 'point':
        points = [(0, 0)]*16
    elif shape == 'line':
        points = [(x, 0) for x, y in points]
    elif shape == 'fold':
        points = [(x, int(0 < y < 1)) for x, y in points]
    elif shape == 'overlap':
        return [(0, points, colors), (0, points, [(0, 0, 1)]*4)]
    return [(0, points, colors)]


def patch_stream(kind, shape='square', reuse=2, coord=8, component=8, flag=8, space='DeviceRGB',
                 function='', decode=None, size=120, compress=False, predictor=False, options='',
                 truncate=0, repeat=1):
    scalar = function or space == 'DeviceGray'
    records = []
    if shape == 'collapsed' and decode is None:
        decode = f'0 {size} 0 {size*255/252:.10f} 0 1 0 1 0 1'
    for edge, net, colors in patch_records(kind, shape, reuse):
        bits = format(edge, f'0{flag}b')
        for point in net[4 if edge else 0:12 if kind == 6 else 16]:
            bits += ''.join(format(round(v*((1 << coord)-1)), f'0{coord}b') for v in point)
        for color in colors[2 if edge else 0:]:
            bits += ''.join(format(round(v*((1 << component)-1)), f'0{component}b')
                            for v in (color[:1] if scalar else color))
        bits += '0'*(-len(bits) % 8)
        records.append(int(bits, 2).to_bytes(len(bits)//8, 'big'))
    raw = b''.join(records)*repeat
    if truncate:
        raw = raw[:-truncate]
    if predictor:
        options += f' /DecodeParms << /Predictor 12 /Columns {len(raw)} >>'
        raw = b'\x02'+raw
    if compress or predictor:
        options += ' /Filter /FlateDecode'
        raw = zlib.compress(raw)
    if decode is None:
        decode = f'0 {size} 0 {size} '+('0 1' if scalar else '0 1 0 1 0 1')
    return stream(f'/ShadingType {kind} /ColorSpace /{space} /BitsPerFlag {flag} /BitsPerCoordinate {coord} '
                  f'/BitsPerComponent {component} /Decode [{decode}] {function} {options}', raw.decode('latin1'))


def compare_patches(document, read, check):
    points = [(29, 29), (90, 90), (29, 90), (90, 29)]
    rgb = ['3f3f00', 'c0c000', '3fc000', 'c03f00']
    ramp = ['003f00', '00c000', '00c000', '003f00']
    white = ['ffffff']*4
    for kind in (6, 7):
        def sample(content='/S sh', change=None, **opts):
            mesh = patch_stream(kind, **opts)
            if change:
                assert change[0] in mesh
                mesh = mesh.replace(*change, 1)
            pixel = read(mesh_page(document, mesh, content))[4]
            return [pixel(x, y) for x, y in points]

        def verify(key, actual, expected):
            check(f'ShadingType{kind}/'+key, actual, expected)

        verify('ShadingType', [sample(), sample(change=(f'/ShadingType {kind}'.encode(), b'/ShadingType 9'))], [rgb, white])
        verify('BitsPerCoordinate', [sample(coord=b) for b in (2, 4, 8, 12, 16, 24, 32, 7)], [rgb]*7+[white])
        verify('BitsPerComponent', [sample(component=b) for b in (1, 2, 4, 8, 12, 16, 3)], [rgb]*6+[white])
        verify('BitsPerFlag', [sample(shape='shared', flag=b, reuse=r) for b, r in ((2, 1), (4, 2), (8, 3), (3, 2))],
               [ramp]*3+[white])
        verify('Decode', [sample(decode=d) for d in ('120 0 0 120 0 1 0 1 0 1', '0 120 0 120 0 1')],
               [[rgb[3], rgb[2], rgb[1], rgb[0]], white])
        verify('ColorSpace', [sample(space=s) for s in ('DeviceGray', 'Bad')],
               [['3f3f3f', 'c0c0c0', '3f3f3f', 'c0c0c0'], white])
        curve = '/Function << /FunctionType 2 /Domain [0 1] /N 2 /C0 [0 0 0] /C1 [1 0 0] >>'
        verify('Function', [sample(function=f) for f in (curve, '/Function 8 1 R')], [['0f0000', '910000']*2, white])
        verify('BBox', sample(content='20 20 20 20 re /S sh 0 g f', options='/BBox [0 0 60 120]'),
               ['000000', 'ffffff', rgb[2], 'ffffff'])
        length = b'/Length 37' if kind == 6 else b'/Length 45'
        verify('Length', [sample(change=(length, b'/Length 10')), sample(shape='shared', truncate=1), sample()],
               [white, white, rgb])
        verify('Filter', [sample(compress=True), sample(compress=True, change=(b'FlateDecode', b'WrongFilter'))], [rgb, white])
        verify('DecodeParms', [sample(predictor=True), sample(predictor=True, change=(b'Predictor 12', b'Predictor 3'))],
               [rgb, white])
        assert sample(shape='line') == sample(shape='point') == white
        assert sample(content='q 0 0 60 120 re W n /S sh Q 1 0 0 1 60 0 cm /S sh') == [rgb[0], '41c000', rgb[2], '413f00']
        assert sample(shape='overlap') == ['0000ff']*4
        assert sample(change=(b'stream\n\0', b'stream\n\1')) == white
        assert sample(shape='fold')[1] == 'ffffff' and int(sample(shape='fold')[0][2:4], 16) > 220
        assert sample(shape='collapsed') == ['3f0000', 'c00000', 'ffffff', 'c00000']
        assert sample(shape='bilinear', repeat=2049, compress=True) == white
        assert sample(repeat=16385, compress=True) == white


def compare_meshes(document, read, check):
    points = [(29, 29), (90, 90), (29, 90), (90, 29)]
    rgb = ['3f3f00', 'c0c082', '3fc000', 'c03f00']
    white = ['ffffff']*4
    for kind in (4, 5):
        def sample(content='/S sh', resources='', change=None, **opts):
            mesh = mesh_stream(kind, **opts)
            if change:
                assert change[0] in mesh
                mesh = mesh.replace(*change, 1)
            pixel = read(mesh_page(document, mesh, content, resources=resources))[4]
            return [pixel(x, y) for x, y in points]

        def verify(key, actual, expected):
            check(f'ShadingType{kind}/'+key, actual, expected)

        verify('ShadingType', [sample(), sample(change=(f'/ShadingType {kind}'.encode(), b'/ShadingType 9'))], [rgb, white])
        verify('BitsPerCoordinate', [sample(coord=n) for n in (1, 2, 4, 8, 12, 16, 24, 32, 7)], [rgb]*8+[white])
        verify('BitsPerComponent', [sample(component=n) for n in (1, 2, 4, 8, 12, 16, 3)], [rgb]*6+[white])
        if kind == 4:
            verify('BitsPerFlag', [sample(flag=n, reuse=k) for n, k in ((2, 1), (4, 2), (8, 2), (3, 1), (8, 3))],
                   [rgb, rgb, rgb, white, white])
            assert sample(truncate=6) == [rgb[0], 'ffffff', *rgb[2:]]
        else:
            verify('VerticesPerRow', [sample(columns=n) for n in (1, 2, 3, 4)], [white, rgb, white, white])
        verify('Decode', [sample(decode=d) for d in ('120 0 0 120 0 1 0 1 0 1', '0 120 0 120 0 1')],
               [[rgb[3], rgb[2], rgb[1], rgb[0]], white])
        verify('ColorSpace', [sample(space=s) for s in ('DeviceGray', 'Bad')],
               [['3f3f3f', 'c0c0c0', '3f3f3f', 'c0c0c0'], white])
        square = '<< /FunctionType 2 /Domain [0 1] /N 2 >>'
        curve = '/Function << /FunctionType 2 /Domain [0 1] /N 2 /C0 [0 0 0] /C1 [1 0 0] >>'
        verify('Function', [sample(function=f) for f in (curve, '/Function ['+(' '+square)*3+']', '/Function 8 1 R')],
               [['0f0000', '910000']*2, ['0f0f0f', '919191']*2, white])
        verify('BBox', sample(content='20 20 20 20 re /S sh 0 g f', options='/BBox [0 0 60 120]'),
               ['000000', 'ffffff', rgb[2], 'ffffff'])
        length = b'/Length 24' if kind == 4 else b'/Length 20'
        verify('Length', [sample(change=(length, b'/Length 10')), sample(truncate=1), sample()], [white, white, rgb])
        verify('Filter', [sample(compress=True), sample(compress=True, change=(b'FlateDecode', b'WrongFilter'))], [rgb, white])
        verify('DecodeParms', [sample(predictor=True), sample(predictor=True, change=(b'Predictor 12', b'Predictor 3'))],
               [rgb, white])
        assert sample('q 0 0 60 120 re W n /S sh Q q 1 0 0 1 60 0 cm /S sh Q') == [rgb[0], '41c002', rgb[2], '413f00']
        assert sample('/G gs /S sh', resources='/ExtGState << /G << /ca .5 >> >>')[2] == '9fdf7f'


def tile_page(document, change=None, content='/Pattern cs /P scn 0 0 120 80 re f',
              paint=1, space='DeviceRGB', pattern='/P 8 0 R', body=None):
    if body is None:
        body = ('/C cs 1 0 0 sc ' if paint == 1 else '') + '0 0 20 20 re f'
    raw = body.encode()
    fields = (f'/Type /Pattern /PatternType 1 /PaintType {paint} /TilingType 1 '
              '/BBox [0 0 8 6] /XStep 20 /YStep 16 /Matrix [1 0 0 1 4 3] '
              '/Resources << /ColorSpace << /C /DeviceRGB >> >> '
              f'/Filter /FlateDecode /DecodeParms << /Predictor 12 /Columns {len(raw)} >>')
    tile = stream(fields, zlib.compress(bytes([2])+raw).decode('latin1'))
    if change:
        old, new = change
        assert old in tile
        tile = tile.replace(old, new, 1)
    return document(content, resources=f'/Pattern << {pattern} >> /ColorSpace << /U [/Pattern /{space}] >>', extra=[tile])


def compare_patterns(document, read, check):
    red, white, blue = 'ff0000', 'ffffff', '0000ff'
    def sample(change=None, point=(5, 4), **options):
        return read(tile_page(document, change, **options))[4](*point)

    check('Resource/Pattern', [sample(), sample(pattern='')], [red, white])
    check('PatternMap/*', [sample(pattern='/P 8 1 R'), sample(pattern='/Q 8 0 R', content='/Pattern cs /Q scn 0 0 10 10 re f')], [white, red])
    tint = '/U cs 0 0 1 /P scn 0 0 120 80 re f'
    check('PatternColorSpace/0', [sample(content=tint, paint=2), sample(content=tint)], [blue, white])
    check('PatternColorSpace/1', [sample(content='/U cs 1 0 0 0 /P scn 0 0 120 80 re f', paint=2, space='DeviceCMYK'),
                                  sample(content=tint, paint=2, space='DeviceGray')], ['00ffff', white])
    for key, old, new in [('Type', b'/Type /Pattern', b'/Type /Invalid'), ('PatternType', b'PatternType 1', b'PatternType 9'),
                          ('PaintType', b'PaintType 1', b'PaintType 2'), ('TilingType', b'TilingType 1', b'TilingType 0'),
                          ('BBox', b'8 6]', b'1 1]'), ('Resources', b'/Resources', b'/Other'),
                          ('Filter', b'FlateDecode', b'Unknown'), ('DecodeParms', b'Predictor 12', b'Predictor 3'),
                          ('Length', b'/Length ', b'/Length 1 /Other ')]:
        check('PatternType1/'+key, [sample(), sample((old, new))], [red, white])
    check('PatternType1/XStep', [sample((b'XStep 20', b'XStep '+n), (25, 4)) for n in (b'-20', b'30', b'0')], [red, white, white])
    check('PatternType1/YStep', [sample((b'YStep 16', b'YStep '+n), (5, 20)) for n in (b'16', b'24', b'0')], [red, white, white])
    check('PatternType1/Matrix', [sample(point=(2, 1)), sample((b'4 3]', b'0 0]'), (2, 1))], [white, red])

    def gradient(old='', new=''):
        spec = ('<< /Type /Pattern /PatternType 2 /Matrix [2 0 0 1 20 0] /ExtGState << /ca 1 >> '
                '/Shading << /ShadingType 2 /ColorSpace /DeviceRGB /Coords [0 0 40 0] '
                '/Function << /FunctionType 2 /Domain [0 1] /C0 [1 0 0] /C1 [0 0 1] /N 1 >> >> >>')
        data = document('/Pattern CS /P SCN 10 w 0 40 m 120 40 l S', resources='/Pattern << /P 8 0 R >>',
                        extra=[spec.replace(old, new).encode()])
        pixel = read(data)[4]
        return [pixel(39, 40), pixel(79, 40), pixel(39, 30)]

    colors = ['c1003e', '4100be', white]
    for key, old, new in [('Type', '/Type /Pattern', '/Type /Invalid'), ('PatternType', 'PatternType 2', 'PatternType 1'),
                          ('Shading', '/Shading ', '/Other ')]:
        check('PatternType2/'+key, [gradient(), gradient(old, new)], [colors, [white]*3])
    check('PatternType2/Matrix', gradient('20 0]', '60 0]'), [white, colors[0], white])
    check('PatternType2/ExtGState', gradient('/ca 1', '/ca 0'), [white]*3)


def compare(document, read, check):
    compare_patterns(document, read, check)
    compare_meshes(document, read, check)
    compare_patches(document, read, check)
    black, white, red, blue = '000000', 'ffffff', 'ff0000', '0000ff'

    def render(content, **options):
        return read(document(content, **options))[4]

    def sample(content, points, **options):
        paint = render(content, **options)
        return [paint(x, y) for x, y in points]

    def pair(key, content, control, points, positive, negative, **options):
        check(key, (sample(content, points, **options), sample(control, points, **options)),
              (positive, negative))

    rect = '0 0 40 40 re f'
    pair('operator/q', 'q 1 g Q ' + rect, '1 g ' + rect, [(20, 20)], [black], [white])
    pair('operator/m', '4 w 10 10 m 60 10 l S', '4 w 40 10 m 60 10 l S', [(20, 10)], [black], [white])
    pair('operator/l', '4 w 10 10 m 60 10 l S', '4 w 10 10 m 30 10 l S', [(50, 10)], [black], [white])
    for op, path, y in [('c', '10 70 90 70 90 10 c', 55), ('v', '90 70 90 10 v', 32),
                        ('y', '10 70 90 10 y', 32)]:
        pair('operator/' + op, f'6 w 10 10 m {path} S', '6 w 10 10 m 90 10 l S',
             [(50, y), (50, 10)], [black, white], [white, black])
    corner = ' 20 w 10 20 m 60 20 l 60 70 l S'
    for op, setting in [('j', '2 j'), ('M', '1 M')]:
        pair('operator/' + op, setting + corner, '0 j 10 M' + corner, [(68, 12), (63, 18)],
             [white, black], [black, black])
    for op, color, path, point in [('cs', '0 0 1 sc', rect, (10, 10)),
                                   ('CS', '0 0 1 SC', '6 w 0 10 m 50 10 l S', (10, 10))]:
        pair('operator/' + op, f'/DeviceRGB {op} {color} {path}', path, [point], [blue], [black])
    for op, path in [('k', rect), ('K', '6 w 0 10 m 50 10 l S')]:
        # CMYK conversion is color-managed. Test the channels, not a specific ICC profile.
        def cyan(inks):
            r, g, b = bytes.fromhex(render(f'{inks} {op} {path}')(10, 10))
            return r < 80 and g > 100 and b > 150
        check('operator/' + op, [cyan('1 0 0 0'), cyan('0 0 0 0')], [True, False])

    # Compare the bounds of actual painted glyphs. No dependency on specific glyph bearings.
    def bounds(commands, **options):
        paint = render(commands, **options)
        ink = [(x, y) for x in range(120) for y in range(80) if paint(x, y) != white]
        if not ink:
            return ()
        xs, ys = zip(*ink)
        return min(xs), min(ys), max(xs), max(ys)

    def text(body, word='H'):
        return f'BT /F1 16 Tf 5 40 Td {body} ({word}) Tj ET'

    base = bounds(text(''))
    for op, args, dx, dy in [('Td', '20 -10 Td', 20, -10), ('TD', '10 -10 TD T*', 10, -20),
                             ('Tm', '1 0 0 1 35 20 Tm', 30, -20), ('Ts', '10 Ts', 0, 10),
                             ('TL', '17 TL T*', 0, -17), ('T*', '12 TL T*', 0, -12)]:
        observed = bounds(text(args))
        check('operator/' + op, tuple(a-b for a, b in zip(observed, base)), (dx, dy, dx, dy))
    for op, args, word in [('Tw', '10 Tw', 'H H'), ('Tc', '10 Tc', 'HH')]:
        check('operator/' + op, bounds(text(args, word))[2] - bounds(text('', word))[2], 10)
    for op, args, axis in [('Tf', '/F1 32 Tf', 1), ('Tz', '200 Tz', 0)]:
        box = bounds(text(args))
        check('operator/' + op, box[axis+2] - box[axis] > 1.6 * (base[axis+2] - base[axis]), True)
    check('operator/Tr', [bool(base), bool(bounds(text('3 Tr')))], [True, False])
    check('operator/BT', [bounds('BT /F1 16 Tf 70 0 Td ET ' + text('')) == base,
                          bounds(text('70 0 Td')) == base], [True, False])
    # Text clipping takes effect at ET. Only pixels inside the letter can be painted.
    check('operator/ET', [bounds(text('7 Tr') + ' 0 0 120 80 re f'), bounds('0 0 120 80 re f')],
          [base, (0, 0, 119, 79)])

    for op in ['d0', 'd1']:
        font = ('/Resources << /Font << /F2 << /Type /Font /Subtype /Type3 /FontBBox [0 0 1000 1000] '
                '/FontMatrix [0.001 0 0 0.001 0 0] /CharProcs << /A 8 0 R >> '
                '/Encoding << /Type /Encoding /Differences [65 /A] >> /FirstChar 65 /LastChar 65 '
                '/Widths [1000] /Resources << >> >> >> >>')
        glyph = ('1000 0 d0 0 0 1 rg' if op == 'd0' else '1000 0 0 0 1000 1000 d1') + ' 0 0 800 800 re f'
        word = '1 0 0 rg BT /F2 20 Tf 10 10 Td (AA) Tj ET'
        color = blue if op == 'd0' else red
        pair('operator/' + op, word, word.replace('(AA)', '(A)'), [(15, 15), (28, 15), (35, 15)],
             [color, white, color], [color, white, white], attributes=font, extra=[stream('', glyph)])

    gs = '/ExtGState << /Thin << /LW 2 >> /Wide << /LW 12 >> >>'
    line = ' 0 10 m 60 10 l S'
    pair('operator/gs', '/Wide gs' + line, '/Thin gs' + line, [(30, 14)], [black], [white], resources=gs)
    form = '/Type /XObject /Subtype /Form /BBox [0 0 20 20] /Resources << >>'
    resources = '/XObject << /Box 8 0 R >>'
    pair('operator/Do', '/Box Do', 'q Q', [(5, 5), (30, 30)], [black, white], [white, white],
         resources=resources, extra=[stream(form, rect)])
    shading = ('/Shading << /S << /ShadingType 2 /ColorSpace /DeviceRGB /Coords [20 0 100 0] '
               '/Function << /FunctionType 2 /Domain [0 1] /C0 [1 0 0] /C1 [0 0 1] /N 1 >> '
               '/Extend [true true] >> >>')
    pair('operator/sh', '/S sh', 'q Q', [(5, 5), (110, 5)], [red, blue], [white, white], resources=shading)
    image = 'q 30 0 0 30 0 0 cm BI /W 1 /H 1 /BPC 8 /CS /RGB ID \xff\x00\x00 EI Q '
    pair('operator/BI', image, 'q Q', [(10, 10), (40, 10)], [red, white], [white, white])
    pair('operator/ID', image, image.replace('\xff\x00\x00', '\x00\x00\xff'), [(10, 10)], [red], [blue])
    pair('operator/EI', image + '40 0 10 10 re f', image, [(5, 5), (45, 5)], [red, black], [red, white])

    # Non-painting commands must leave adjacent marks and graphics state intact.
    # This checks visible behavior only, not tag retrieval or device halftoning.
    for op, command in [('ri', '/RelativeColorimetric ri'), ('i', '5 i'), ('MP', '/Point MP'),
                        ('DP', '/Point << /MCID 0 >> DP'), ('BMC', '/Span BMC'),
                        ('BDC', '/Span << /MCID 0 >> BDC'), ('BX', 'BX 42 UnknownOp')]:
        close = {'BMC': 'EMC', 'BDC': 'EMC', 'BX': 'EX'}.get(op, '')
        pair('operator/' + op, f'1 0 0 rg {command} {rect} {close}', f'{command} {rect} {close}',
             [(10, 10), (60, 10)], [red, white], [black, white])
    for op, start in [('EMC', '/Span BMC'), ('EX', 'BX 42 UnknownOp')]:
        pair('operator/' + op, f'{start} {rect} {op} 1 0 0 rg 50 0 20 20 re f', f'{start} {rect} {op}',
             [(10, 10), (55, 10)], [black, red], [black, white])

    # Change the referenced object or dictionary value while keeping the drawing fixed.
    def variants(key, options, observe, expected):
        check(key, [observe(option) for option in options], expected)

    variants('PageTreeNodeRoot/Kids', ['4 0 R 3 0 R', '3 0 R 4 0 R'],
             lambda kids: read(document('', kids=kids))[1], [(120, 80), (40, 60)])
    variants('PageTreeNodeRoot/Rotate', [0, 90], lambda n: read(document('', tree=f'/Rotate {n}'))[1],
             [(120, 80), (80, 120)])
    variants('PageTreeNodeRoot/CropBox', ['', '/CropBox [0 0 30 50]'],
             lambda crop: read(document('', tree=crop))[1], [(120, 80), (30, 50)])
    variants('PageTreeNodeRoot/MediaBox', ['0 0 120 80', '10 10 60 40'],
             lambda box: read(document('', media=box))[1], [(120, 80), (50, 30)])
    variants('PageObject/Contents', ['5 0 R', '[5 0 R 8 0 R]'],
             lambda refs: render(rect, contents=refs, extra=[stream('', '1 g ' + rect)])(10, 10), [black, white])
    variants('PageObject/Resources', ['', '/Resources << /XObject << /Box 9 0 R >> >>'],
             lambda local: render('/Box Do', resources=resources, attributes=local,
                                  extra=[stream(form, rect), stream(form, '1 0 0 rg ' + rect)])(10, 10),
             [black, red])
    variants('XObjectFormType1/BBox', [20, 40],
             lambda w: render('/Box Do', resources=resources,
                              extra=[stream(form.replace('20 20', f'{w} 20'), rect)])(30, 10), [white, black])
    variants('XObjectFormType1/Matrix', [0, 50],
             lambda dx: render('/Box Do', resources=resources,
                               extra=[stream(form + f' /Matrix [1 0 0 1 {dx} 0]', rect)])(55, 10), [white, black])
    variants('Resource/XObject', [8, 9],
             lambda obj: render('/Box Do', resources=f'/XObject << /Box {obj} 0 R >>',
                                extra=[stream(form, rect), stream(form, '0 0 1 rg ' + rect)])(10, 10), [black, blue])
    variants('Resource/ColorSpace', ['DeviceRGB', 'DeviceGray'],
             lambda name: render('/C cs ' + ('1 0 0 sc ' if name == 'DeviceRGB' else '0 sc ') + rect,
                                 resources=f'/ColorSpace << /C /{name} >>')(10, 10), [red, black])
    variants('Resource/ExtGState', [0, 1],
             lambda n: render('/Paint gs ' + rect, resources=f'/ExtGState << /Paint << /ca {n} >> >>')(10, 10),
             [white, black])
    for key, commands, point, values, expected in [
        ('LW', line, (30, 14), ['2', '12'], [white, black]),
        ('LC', ' 10 w 10 10 m 60 10 l S', (7, 10), ['0', '1'], [white, black]),
        ('LJ', corner, (68, 12), ['0', '2'], [black, white]),
        ('ML', corner, (68, 12), ['1', '10'], [white, black]),
        ('D', ' 4 w' + line, (15, 10), ['[[10 10] 0]', '[[] 0]'], [white, black]),
        ('CA', ' 4 w' + line, (15, 10), ['0', '1'], [white, black]),
        ('ca', ' ' + rect, (10, 10), ['0', '1'], [white, black]),
        ('BM', ' 0 0 1 rg ' + rect, (10, 10), ['/Normal', '/Multiply'], [blue, black]),
    ]:
        start = '1 0 0 rg ' + rect + ' ' if key == 'BM' else ''
        variants('GraphicsStateParameter/' + key, values,
                 lambda v: render(start + '/G gs' + commands,
                                  resources=f'/ExtGState << /G << /{key} {v} >> >>')(*point), expected)
    for key, old, new, point, expected in [
        ('ShadingType2/Coords', '20 0 100 0', '100 0 20 0', (5, 5), [red, blue]),
        ('FunctionType2/C0', '1 0 0]', '0 0 0]', (5, 5), [red, black]),
        ('FunctionType2/C1', '0 0 1]', '1 1 1]', (110, 5), [blue, white]),
    ]:
        variants(key, [shading, shading.replace(old, new)], lambda spec: render('/S sh', resources=spec)(*point), expected)
    variants('FunctionType2/N', [1, 3],
             lambda n: bytes.fromhex(render('/S sh', resources=shading.replace('/N 1', f'/N {n}'))(60, 10))[2] > 90,
             [True, False])

    # Pixel centers at 40.5 and 80.5 are outside the start/end circles
    # and the axial strip. The inner two probes sit at 1/4 and 3/4.
    def gradient(kind, domain='0 1', extend='true true', box='', coords=None,
                 space='/DeviceRGB', fn=None, content='/S sh', extra=()):
        coords = coords or ('48.5 40.5 64.5 40.5' if kind == 2 else '40.5 40.5 8 40.5 40.5 24')
        fn = fn or '<< /FunctionType 2 /Domain [0 1] /N 1 /C0 [1 0 0] /C1 [0 0 1] >>'
        spec = (f'/Shading << /S << /ShadingType {kind} /ColorSpace {space} /Coords [{coords}] '
                f'/Domain [{domain}] /Function {fn} /Extend [{extend}] {box} >> >>')
        return sample(content, [(x, 40) for x in (40, 52, 60, 80)], resources=spec, extra=extra)

    ramp_rgb = [red, 'bf0040', '4000bf', blue]
    for kind in (2, 3):
        prefix = f'ShadingType{kind}/'
        variants(prefix + 'Domain', ['0 1', '1 0', '.2 .8'], lambda d: gradient(kind, domain=d),
                 [ramp_rgb, ramp_rgb[::-1], ['cc0033', 'a60059', '5900a6', '3300cc']])
        variants(prefix + 'BBox', ['', '/BBox [48 0 70 70]'],
                 lambda box: gradient(kind, box=box, content='38 39 5 4 re /S sh 0 g f'),
                 [[black, *ramp_rgb[1:]], [black, *ramp_rgb[1:3], white]])
        variants(prefix + 'Function', [None, '<< /FunctionType 2 /Domain [0 1] /N 2 '
                                      '/C0 [1 0 0] /C1 [0 0 1] >>'],
                 lambda fn: gradient(kind, fn=fn), [ramp_rgb, [red, 'ef0010', '70008f', blue]])
        # Both resource dictionaries point to the same indirect shading.
        # Only the form binds its color space name to CalGray.
        coords = '48.5 40.5 64.5 40.5' if kind == 2 else '40.5 40.5 8 40.5 40.5 24'
        shared = (f'<< /ShadingType {kind} /Coords [{coords}] /ColorSpace /Ink '
                  '/Function << /FunctionType 2 /Domain [0 1] /N 1 >> /Extend [true true] >>')
        bindings = '/Shading << /S 8 0 R >> /ColorSpace << /Ink '
        local = stream('/Type /XObject /Subtype /Form /BBox [50 0 70 80] /Resources << ' +
                       bindings + '[/CalGray << /WhitePoint [1 1 1] >>] >> >>', '/S sh')
        variants(prefix + 'ColorSpace', ['/S sh', '/S sh /Form Do'],
                 lambda command: sample(command, [(x, 40) for x in (40, 52, 60, 80)],
                                        resources=bindings + '/DeviceGray >> /XObject << /Form 9 0 R >>',
                                        extra=[shared.encode(), local]),
                 [[black, '404040', 'bfbfbf', white], [black, '898989', 'e1e1e1', white]])
        variants(prefix + 'Extend', ['true true', 'true false', 'false true', 'false false'],
                 lambda extend: gradient(kind, extend=extend),
                 [ramp_rgb, [*ramp_rgb[:3], white], [white, *ramp_rgb[1:]], [white, *ramp_rgb[1:3], white]])

    variants('ShadingType3/Coords', [None, '40.5 40.5 24 40.5 40.5 8'],
             lambda coords: gradient(3, coords=coords), [ramp_rgb, ramp_rgb[::-1]])

    # The three outputs have independent intervals, knots and exponents.
    up = '<< /FunctionType 2 /Domain [0 1] /N 1 >>'
    down = '<< /FunctionType 2 /Domain [0 1] /N 1 /C0 [1] /C1 [0] >>'
    off, on = solid('0'), solid('1')
    step = stitching(f'{off} {on}', '.25', '0 1 0 1')
    later = step.replace('.25', '.75')
    table = stream('/FunctionType 0 /Domain [0 1] /Range [0 1] /Size [5] /BitsPerSample 8',
                   '\0\x80\xff\x20\0')
    scalar = [gradient(2, fn=f'[{down} {off} {up}]'),
              gradient(3, fn='8 0 R', extra=[f'[{step} 9 0 R {later}]'.encode(), table]),
              gradient(2, fn=f'[{step} {later} {off}]', domain='1 0'),
              gradient(3, fn=f'[{up}]', space='/DeviceGray'),
              gradient(2, fn=f'[{off} {on} {on} {up}]', space='/DeviceCMYK'),
              gradient(2, fn=f'[{up} {up.replace("/N 1", "/N 2")} {down}]')]
    invalid = ['[]', f'[{up} {off}]', f'[{off} {off} {off} {off}]',
               f'[{on} null {up}]', f'[{on} {off} {solid("0 0 1")}]', f'[{up} 99 0 R {down}]']
    check('ArrayOfFunctions/*', scalar + [gradient(2, fn=f) for f in invalid],
          [ramp_rgb, [black, 'ff8000', 'ff20ff', 'ff00ff'],
           ['ffff00', 'ffff00', red, black], [black, '404040', 'bfbfbf', white],
           [red, 'bf0000', '400000', black], [blue, '4010bf', 'bf8f40', 'ffff00']]
          + [[white]*4]*len(invalid))

    # Transfer applies to the output device, including gray marks on RGB.
    def transfer(spec, commands='', extra=()):
        states = f'/ExtGState << /T << {spec} >> /Invert << /TR {down} >> >>'
        return sample(commands or '.2 .4 .6 rg /T gs 0 0 40 40 re f .2 g 40 0 40 40 re f',
                      [(20, 20), (60, 20)], resources=states, extra=extra)

    plain = ['336699', '333333']
    inverse = ['cc9966', 'cccccc']
    for j, expected in enumerate([['cc6699', 'cc3333'], ['339999', '33cc33'],
                                  ['336666', '3333cc'], plain]):
        entries = [up]*4
        entries[j] = '9 0 R'
        array = ('[' + ' '.join(entries) + ']').encode()
        malformed = array.replace(b'9 0 R', solid('0 1 0').encode())
        check(f'ArrayOf4Functions/{j}',
              [transfer('/TR 8 0 R', extra=[array, down.encode()]),
               transfer('/TR2 8 0 R', '/Invert gs /T gs .2 .4 .6 rg 0 0 40 40 re f '
                        '.2 g 40 0 40 40 re f', [malformed])], [expected, inverse])
    marks = '.2 .4 .6 rg 0 0 40 40 re f .2 g 40 0 40 40 re f'
    saved = '.2 .4 .6 rg q /T gs 0 0 40 40 re f Q 40 0 40 40 re f'
    check('GraphicsStateParameter/TR',
          [transfer(f'/TR {down}'), transfer(f'/TR {down}', saved),
           transfer('/TR /Identity', '/Invert gs /T gs ' + marks),
           transfer(f'/TR [{up} {up} {up}]', '/Invert gs /T gs ' + marks),
           transfer(f'/TR {down}', '/T gs .2 .4 .6 RG 8 w 0 20 m 80 20 l S')],
          [inverse, ['cc9966', '336699'], plain, inverse, ['cc9966']*2])
    check('GraphicsStateParameter/TR2',
          [transfer(f'/TR {down} /TR2 /Default'), transfer(f'/TR2 {down} /TR /Identity'),
           transfer('/TR2 /Identity', '/Invert gs /T gs ' + marks),
           transfer('/TR2 8 0 R', extra=[stream('/FunctionType 0 /Domain [0 1] /Range [0 1] '
                                              '/Size [2] /BitsPerSample 8', '\xff\0')]),
           transfer('/TR2 /Default', '/Invert gs /T gs ' + marks)],
          [plain, inverse, plain, inverse, plain])

    def transparency(attrs, outer='1', blend='Normal', content=None):
        group = f'/Group << {attrs} >>' if attrs else ''
        marks = ('/Fade gs 1 0 0 rg 0 0 80 80 re f 0 0 1 rg 40 0 80 80 re f' if content is None else content)
        obj = stream('/Type /XObject /Subtype /Form /BBox [0 0 120 80] ' + group +
                     f' /Resources << /ExtGState << /Fade << /ca .6 /BM /{blend} >> >> >>', marks)
        return sample('0 1 0 rg 0 0 120 80 re f /A gs /F Do', [(20, 20), (60, 20), (100, 20)],
                      resources=f'/ExtGState << /A << /ca {outer} >> >> /XObject << /F 8 0 R >>', extra=[obj])

    isolated = '/S /Transparency /I true '
    mixed = ['996600', '3d2999', '006699']
    knocked = ['996600', '006699', '006699']
    missing = ['00ff00']*3
    variants('GroupAttributes/Type', ['/Type /Group', '/Type /Mask'],
             lambda attr: transparency(isolated + attr), [mixed, missing])
    variants('GroupAttributes/S', ['Transparency', 'Unknown'],
             lambda name: transparency('/S /' + name), [mixed, missing])
    variants('GroupAttributes/I', ['true', 'false'],
             lambda flag: transparency('/S /Transparency /I ' + flag, blend='Multiply'),
             [['996600', '3d293d', '006699'], ['006600', '002900', '006600']])
    variants('GroupAttributes/K', ['false', 'true', '1'],
             lambda flag: transparency(isolated + '/K ' + flag), [mixed, knocked, missing])
    variants('GroupAttributes/CS', ['DeviceGray', 'DeviceRGB', 'Indexed'],
             lambda cs: transparency(isolated + '/CS /' + cs, content='1 0 0 rg 0 0 120 80 re f'),
             [['4d4d4d']*3, [red]*3, missing])
    variants('XObjectFormType1/Group', ['', isolated, '/S /Transparency /I false'],
             lambda group: transparency(group, outer='.6', content='1 0 0 rg 0 0 80 80 re f 0 0 1 rg 40 0 80 80 re f'),
             [mixed, knocked, knocked])

    def masked_marks(kind, options='', group='8 0 R', content='/M gs 0 0 120 80 re f',
                     cs='/CS /DeviceRGB', extra=()):
        # Opaque black, 60% opaque white, then transparent.
        layer = stream('/Type /XObject /Subtype /Form /BBox [0 0 120 80] '
                       f'/Group << /S /Transparency {cs} >> '
                       '/Resources << /ExtGState << /Fade << /ca .6 >> >> >>',
                       '0 g 0 0 40 80 re f /Fade gs 1 g 40 0 40 80 re f')
        masks = f'/ExtGState << /M << /SMask << /S /{kind} /G {group} {options} >> >> /Off << /SMask /None >> >>'
        return sample(content, [(20, 20), (60, 20), (100, 20)], resources=masks, extra=[layer, *extra])

    opaque = [black]*3
    alpha = [black, '666666', white]
    light = [white, '666666', white]
    for kind, expected in [('Alpha', alpha), ('Luminosity', light)]:
        prefix = 'SoftMask' + kind + '/'
        variants(prefix + 'Type', ['/Type /Mask', '/Type /Other'],
                 lambda opt: masked_marks(kind, opt), [expected, opaque])
        variants(prefix + 'S', [kind, 'Unknown'], masked_marks, [expected, opaque])
        variants(prefix + 'G', ['8 0 R', '7 0 R', '99 0 R'],
                 lambda ref: masked_marks(kind, group=ref), [expected, opaque, opaque])
        variants(prefix + 'BC', ['', '/BC [1 1 1]'], lambda opt: masked_marks(kind, opt),
                 [expected, alpha if kind == 'Alpha' else [white, black, black]])
        reverse = [white if kind == 'Alpha' else black, '999999', black]
        table = stream('/FunctionType 0 /Domain [0 1] /Range [0 1] /Size [2] /BitsPerSample 8', '\xff\0')
        variants(prefix + 'TR', ['/Identity', down, '9 0 R', solid('1 0 0')],
                 lambda fn: masked_marks(kind, '/TR ' + fn, extra=[table]),
                 [expected, reverse, reverse, opaque])
    check('GraphicsStateParameter/SMask',
          [masked_marks('Alpha', content='/M gs q /Off gs 80 0 40 80 re f Q 0 0 80 80 re f'),
           masked_marks('Alpha', content='/M gs 1 0 0 1 40 0 cm 0 0 80 80 re f'),
           masked_marks('Luminosity', cs=''), masked_marks('Alpha', cs='')],
          [[black, '666666', black], light, opaque, alpha])

    # Type 0 samples form one continuous, big-endian bit stream. The
    # gradient probes interpolate at 0, 1/4, 3/4 and 1 of the table.
    def sampled(data=b'\0\xff', size=2, bits=8, domain='0 1', limits='0 1', options='',
                kind=0, filter_name='', radial=False):
        spec = (f'/FunctionType {kind} /Domain [{domain}] /Range [{limits}] '
                f'/Size [{size}] /BitsPerSample {bits} {options}')
        if filter_name:
            spec += f' /Filter /{filter_name}'
            data = zlib.compress(data)
        return gradient(3 if radial else 2, space='/DeviceGray', fn='8 0 R',
                        extra=[stream(spec, data.decode('latin1'))])

    gray = [black, '404040', 'bfbfbf', white]
    absent = [white] * 4
    variants('FunctionType0/FunctionType', [0, 1], lambda k: sampled(kind=k), [gray, absent])
    variants('FunctionType0/Domain', ['0 1', '.25 .75', '0 0'], lambda d: sampled(domain=d),
             [gray, [black, black, white, white], absent])
    variants('FunctionType0/Range', ['0 1', '.2 .8', '1 0'], lambda r: sampled(limits=r),
             [gray, ['333333', '595959', 'a6a6a6', 'cccccc'], absent])
    # A narrow peak at 1/3 falls between regular gradient stops.
    peak = stream('/FunctionType 0 /Domain [0 1] /Range [0 1] /Size [4] /BitsPerSample 8',
                  bytes([0, 255, 0, 0]).decode('latin1'))
    check('FunctionType0/Size', [sampled(bytes([0, 200, 0]), size=n) for n in (1, 2, 3, 4)] +
          [gradient(2, coords='44.5 40.5 68.5 40.5', space='/DeviceGray', fn='8 0 R', extra=[peak])],
          [[black]*4, [black, '323232', '969696', 'c8c8c8'],
           [black, '646464', '646464', black], absent, [black, white, black, black]])
    packed = [(1, '40'), (2, '30'), (4, '0f'), (8, '00ff'), (12, '000fff'),
              (16, '0000ffff'), (24, '000000ffffff'), (32, '00000000ffffffff'), (3, '1c')]
    rgb_table = stream('/FunctionType 0 /Domain [0 1] /Range [0 1 0 1 0 1] /Size [2] /BitsPerSample 12',
                       bytes.fromhex('fff000000000000fff').decode('latin1'))
    check('FunctionType0/BitsPerSample',
          [sampled(bytes.fromhex(data), bits=bits, radial=True) for bits, data in packed] +
          [gradient(2, fn='8 0 R', extra=[rgb_table])], [gray]*8 + [absent, ramp_rgb])
    variants('FunctionType0/Order', [1, 2], lambda n: sampled(options=f'/Order {n}'), [gray, absent])
    variants('FunctionType0/Encode', ['0 1', '1 0', '-1 2'],
             lambda e: sampled(options=f'/Encode [{e}]'), [gray, gray[::-1], [black, black, white, white]])
    variants('FunctionType0/Decode', ['0 1', '1 0', '-1 2'],
             lambda d: sampled(options=f'/Decode [{d}]'), [gray, gray[::-1], [black, black, white, white]])
    variants('FunctionType0/Filter', ['FlateDecode', 'Unknown'],
             lambda f: sampled(filter_name=f), [gray, absent])
    variants('FunctionType0/DecodeParms', [1, 2],
             lambda k: sampled(bytes([40, 160]), filter_name='FlateDecode',
                               options=f'/DecodeParms << /Predictor {k} /Columns 2 >>'),
             [['282828', '464646', '828282', 'a0a0a0'], ['282828', '505050', 'a0a0a0', 'c8c8c8']])

    image_dict = '/Type /XObject /Subtype /Image /Width 1 /Height 1 /BitsPerComponent 8 /ColorSpace /DeviceGray'
    draw = 'q 40 0 0 40 0 0 cm /Box Do Q'
    for key, spec, data, point, expected in [
        ('Decode', image_dict + ' /Decode [1 0]', '\x00', (10, 10), white),
        ('Width', image_dict.replace('/Width 1', '/Width 2'), '\x00\xff', (35, 10), white),
        ('Height', image_dict.replace('/Height 1', '/Height 2'), '\x00\xff', (10, 5), white),
        ('ColorSpace', image_dict.replace('DeviceGray', 'DeviceRGB'), '\x00\x00\xff', (10, 10), blue),
    ]:
        variants('XObjectImage/' + key, [(image_dict, '\x00'), (spec, data)],
                 lambda args: render(draw, resources=resources, extra=[stream(*args)])(*point), [black, expected])
    # Four source samples in one byte, most significant pair first. The
    # palette deliberately contains zero bytes and non-monotone colors.
    swatches = 'ff000000ff000000ffffff00'
    indexed = f'[/Indexed /DeviceRGB 3 <{swatches}>]'
    points = [(5, 20), (15, 20), (25, 20), (35, 20)]
    colors = [red, '00ff00', blue, 'ffff00']

    def strip(space, data='\x1b', bits=2, options='', extra=(), names=''):
        spec = (f'/Type /XObject /Subtype /Image /Width 4 /Height 1 /BitsPerComponent {bits} '
                f'/ColorSpace {space} {options}')
        return sample(draw, points, resources=resources + names, extra=[stream(spec, data), *extra])

    def predictor_cases(codec, compress):
        prefix = f'Filter{codec}Decode/'

        def predicted(params, raw=b'\x10\x20\x30\x40', bits=8):
            options = f'/Filter /{codec}Decode /DecodeParms << {params} >>'
            return strip('/DeviceGray', compress(raw).decode('latin1'), bits, options)

        def grays(*values):
            return [f'{v:02x}' * 3 for v in values]

        # The same deltas are accumulated across a row, never across rows.
        variants(prefix + 'Predictor', [1, 2, 3],
                 lambda n: predicted(f'/Predictor {n} /Columns 4'),
                 [grays(16, 32, 48, 64), grays(16, 48, 96, 160), [white]*4])
        variants(prefix + 'Columns', [2, 4, 3],
                 lambda n: predicted(f'/Predictor 2 /Columns {n}'),
                 [grays(16, 48, 48, 112), grays(16, 48, 96, 160), [white]*4])
        variants(prefix + 'Colors', [1, 2],
                 lambda n: predicted(f'/Predictor 2 /Columns 2 /Colors {n}'),
                 [grays(16, 48, 48, 112), grays(16, 32, 64, 96)])
        # For 16-bit differencing 0x10ff + 0x3002 carries into the high byte.
        variants(prefix + 'BitsPerComponent', [8, 16, 3],
                 lambda n: predicted(f'/Predictor 2 /Columns 2 /BitsPerComponent {n}',
                                     bytes.fromhex('10ff3002')),
                 [grays(16, 15, 48, 50), grays(16, 255, 65, 1), [white]*4])
        return predicted

    flate = predictor_cases('Flate', zlib.compress)
    variants('XObjectImage/DecodeParms', [(1, '50'), (2, '55'), (4, '1111')],
             lambda pair: flate(f'/Predictor 2 /Columns 4 /BitsPerComponent {pair[0]}',
                                bytes.fromhex(pair[1]), pair[0]),
             [[black, white, white, black], ['555555', 'aaaaaa', white, black],
              ['111111', '222222', '333333', '444444']])

    predictor_cases('LZW', lambda raw: lzw_codes([256, *raw, 257]))

    def lzw_scan(early):
        # Traverse all code widths and clear at 12 bits before emitting a
        # short dictionary reference. Check every byte, including the tail.
        levels = bytes(range(256))*8
        data = lzw_codes([256, *levels, 256, 17, 38, 258, 257], early)
        spec = ('/Type /XObject /Subtype /Image /Width 2052 /Height 1 /BitsPerComponent 8 '
                f'/ColorSpace /DeviceGray /Filter /LZWDecode /DecodeParms << /EarlyChange {early} >>')
        result = read(document('2052 0 0 1 0 0 cm /Box Do', media='0 0 2052 1', resources=resources,
                               extra=[stream(spec, data.decode('latin1'))]), edge=2052)
        return all(result[4](x, 0) == f'{v:02x}'*3
                   for x, v in enumerate(levels + bytes([17, 38, 17, 38])))

    variants('FilterLZWDecode/EarlyChange', [0, 1], lzw_scan, [True, True])
    def encoded_strip(codec, data):
        return strip('/DeviceGray', data.decode('latin1'), 8, '/Filter /' + codec + 'Decode')

    coded = lzw_codes([256, 16, 32, 258, 257])
    image_cases = [('LZW', coded), ('Flate', coded),
                   ('LZW', lzw_codes([256, 16, 258, 32, 257])),
                   ('LZW', lzw_codes([256, 16, 32, 258])), ('LZW', lzw_codes([256, 16, 259, 257])),
                   ('ASCIIHex', b'10 20 30 4>'), ('ASCIIHex', b'1020304g>'),
                   ('ASCII85', b'z~>'), ('ASCII85', b'!z~>'), ('ASCII85', b'uuuuu~>'),
                   ('RunLength', bytes([254, 16, 0, 32, 128])), ('RunLength', bytes([253, 16]))]
    repeated = ['101010']*3 + ['202020']
    missing = [white]*4
    variants('XObjectImage/Filter', image_cases, lambda pair: encoded_strip(*pair),
             [['101010', '202020']*2, missing, repeated, missing, missing,
              ['101010', '202020', '303030', '404040'], missing, [black]*4,
              missing, missing, repeated, missing])

    for key, dictionary, content, expected in [
            ('XObjectImage/Length', image_dict + ' /Filter /ASCIIHexDecode', '3a>', '3a3a3a'),
            ('XObjectFormType1/Length', form + ' /Filter /ASCIIHexDecode', b'0 g 0 0 20 20 re f'.hex() + '>', black)]:
        full = stream(dictionary, content)
        short = full.replace(f'/Length {len(content)}'.encode(), b'/Length 1')
        variants(key, [full, short],
                 lambda obj: sample('/Box Do' if key.startswith('XObjectForm') else draw,
                                    [(10, 10)], resources=resources, extra=[obj]), [[expected], [white]])

    # The inner filter uses TIFF prediction on a single row of drawing
    # commands. Swapping either array must change the result.
    command = b'1 0 0 rg 0 0 20 20 re f'
    delta = bytes((a-b) % 256 for a, b in zip(command, b'\0' + command))
    encoded = zlib.compress(lzw_codes([256, *delta, 257])).decode('latin1')
    predict = f'<< /Predictor 2 /Columns {len(command)} >>'

    def filtered_form(filters='/FlateDecode /LZWDecode', params=f'null {predict}'):
        spec = f'{form} /Filter [{filters}] /DecodeParms [{params}]'
        return sample('/Box Do', [(10, 10)], resources=resources, extra=[stream(spec, encoded)])

    variants('XObjectFormType1/Filter', ['/FlateDecode /LZWDecode', '/LZWDecode /FlateDecode'],
             lambda names: filtered_form(filters=names), [[red], [white]])
    variants('XObjectFormType1/DecodeParms', [f'null {predict}', f'{predict} null', 'null'],
             lambda params: filtered_form(params=params), [[red], [white], [white]])

    # An odd-width native scan exercises both complete bytes and the tail.
    # Force all unused bits high to make row padding mistakes observable.
    def scan(bits):
        rows = []
        for y in range(3):
            values = [((x + 3*y) % (1 << bits)) for x in range(13)]
            packed = ''.join(format(v, f'0{bits}b') for v in values)
            packed += '1' * (-len(packed) % 8)
            rows.append(int(packed, 2).to_bytes(len(packed)//8, 'big'))
        spec = (f'/Type /XObject /Subtype /Image /Width 13 /Height 3 /BitsPerComponent {bits} '
                '/ColorSpace /DeviceGray')
        result = read(document('13 0 0 3 0 0 cm /Box Do', media='0 0 13 3', resources=resources,
                               extra=[stream(spec, b''.join(rows).decode('latin1'))]), edge=13)
        return [result[4](x, 2-y) for y in range(3) for x in range(13)]

    variants('XObjectImage/BitsPerComponent', [1, 2, 4, 8], scan,
             [[f'{((x+3*y) % (1 << bits)) * (255 // ((1 << bits)-1)):02x}' * 3
               for y in range(3) for x in range(13)] for bits in (1, 2, 4, 8)])

    # Fixed swatches from cal_reference.py using Little CMS adaptation.
    d65 = '[.950455927052 1 1.089057750760]'
    d50 = '[.96422 1 .82521]'
    matrix = ('[.412390799266 .212639005872 .019330818716 '
              '.357584339384 .715168678768 .119194779795 '
              '.180480788402 .072192315361 .950532152250]')
    gray_data = '\x00\x40\x80\xff'
    rgb_data = bytes.fromhex('4080c0808080c06040204080').decode('latin1')
    neutral = [black, '898989', 'bcbcbc', white]
    squared = [black, '474747', '898989', white]
    linear = ['89bce1', 'bcbcbc', 'e1a589', '6389bc']
    blank = [white] * 4

    def calgray(whitepoint=d65, options=''):
        return f'[/CalGray << /WhitePoint {whitepoint} {options} >>]'

    def calrgb(whitepoint=d65, options='', transform=matrix):
        transform = '/Matrix ' + transform if transform else ''
        return f'[/CalRGB << /WhitePoint {whitepoint} {transform} {options} >>]'

    # A two-bit tint strip has exact input fractions 0, 1/3, 2/3, 1.
    pink = [white, 'ffaaaa', 'ff5555', red]
    quadratic = [white, 'ffe3e3', 'ff8e8e', red]
    clipped = ['ffcccc', 'ffaaaa', 'ff5555', 'ff3333']

    def ramp(kind=2, domain='0 1', limits='', power=1):
        return (f'<< /FunctionType {kind} /Domain [{domain}] /N {power} '
                f'/C0 [1 1 1] /C1 [1 0 0] {limits} >>')

    def spot(fn=ramp(), name='/Rose', base='/DeviceRGB'):
        return f'[/Separation {name} {base} {fn}]'

    # A boundary belongs to the interval on its right. The final interval
    # also owns the upper domain endpoint. Check both sides with exact tints.
    primaries = ' '.join(map(solid, ['1 0 0', '0 1 0', '0 0 1']))
    inputs = '0 .249 .25 .251 .749 .75 .751 1'.split()
    bands = [red]*2 + ['00ff00']*3 + [blue]*3
    clear = [white]*8

    def tint_marks(function, extra=()):
        content = '/S cs ' + ' '.join(f'{x} scn {i*10} 0 10 20 re f' for i, x in enumerate(inputs))
        return sample(content, [(5+10*i, 10) for i in range(8)], extra=extra,
                      resources=f'/ColorSpace << /S {spot(function)} >>')

    def band_fn(bounds='.25 .75', **kw):
        return stitching(primaries, bounds, '0 1 0 1 0 1', **kw)

    variants('FunctionType3/FunctionType', [3, 6], lambda k: tint_marks(band_fn(kind=k)), [bands, clear])
    invalid_bounds = ['.75 .25', '.25 .25', '0 .75', '.25 1', '.25', '.25 .75 .8', '/Bad .75']
    # 52.5 and 60.5 are exactly on the joins. Check decreasing input too.
    check('FunctionType3/Bounds',
          [tint_marks(band_fn(b)) for b in ['.25 .75', '.25 .5', *invalid_bounds]] +
          [gradient(k, domain=d, fn=band_fn()) for k in (2, 3) for d in ('0 1', '1 0')] +
          [gradient(2, fn=stitching(band_fn(), '', '1 0'))],
          [bands, [red]*2 + ['00ff00']*2 + [blue]*4] + [clear]*len(invalid_bounds) +
          [[red, '00ff00', blue, blue], [blue, blue, '00ff00', red]]*2 + [[blue, blue, '00ff00', red]])
    variants('FunctionType3/Range', ['', '/Range [0 .4 0 .8 0 .2]', '/Range [0 1]',
                                     '/Range [1 0 0 1 0 1]'],
             lambda r: tint_marks(band_fn(limits=r)),
             [bands, ['660000']*2 + ['00cc00']*3 + ['000033']*3, clear, clear])
    cycle = stitching('8 0 R', '', '0 1').encode()
    check('FunctionType3/Functions',
          [tint_marks(stitching('8 0 R 9 0 R 8 0 R', '.25 .75', '0 1 0 1 0 1'),
                    [solid('0 0 1').encode(), solid('1 0 0').encode()]),
           tint_marks('8 0 R', [cycle]), tint_marks(stitching('', '', '')),
           tint_marks(stitching('<< /FunctionType 2 /Domain [0 1] /N 1 >>', '', '0 1'))],
          [[blue]*2 + [red]*3 + [blue]*3, clear, clear, clear])
    # The four packed values address 0, 1/3, 2/3 and 1. The two equal
    # intervals each have their own mapping into the same child ramp.
    pair_fn = f'{ramp()} {ramp()}'
    variants('FunctionType3/Encode', ['0 1 1 0', '1 0 0 1', '.2 .2 .8 .8', '0 1', '0 1 0 /Bad'],
             lambda e: strip(spot(stitching(pair_fn, '.5', e))),
             [[white, 'ff5555', 'ff5555', white], [red, 'ffaaaa', 'ffaaaa', red],
              ['ffcccc']*2 + ['ff3333']*2, blank, blank])
    single = stitching(ramp(), '', '0 1', domain='.25 .75')
    check('FunctionType3/Domain',
          [strip(spot(stitching(ramp(), '', '0 1', domain=d)))
           for d in ('0 1', '.2 .8', '1 0', '.5 .5', '0 1 2 3')] +
          [gradient(2, fn=single), gradient(3, fn=single, domain='1 0')],
          [pink, [white, 'ffc6c6', 'ff3939', red], blank, blank, blank,
           [white, white, red, red], [red, red, white, white]])

    variants('SeparationColorSpace/0', ['Separation', 'Unknown'],
             lambda family: strip(spot().replace('Separation', family)), [pink, blank])

    def marks(name):
        return sample('0 0 1 rg 0 0 40 40 re f /S cs 0 0 10 40 re f '
                      '/S CS 1 SCN 4 w 15 0 m 15 40 l S q 0 g 20 0 10 40 re f Q '
                      '1 scn 30 0 10 40 re f', points,
                      resources=f'/ColorSpace << /S {spot(name=name)} >>')
    variants('SeparationColorSpace/1', ['/Rose', '/None'], marks,
             [[red, red, black, red], [blue, blue, black, blue]])
    gray_fn = '<< /FunctionType 2 /Domain [0 1] /N 1 >>'
    variants('SeparationColorSpace/2', ['/DeviceGray', calgray(), '/DeviceRGB'],
             lambda base: strip(spot(gray_fn, base=base), gray_data, 8),
             [[black, '404040', '808080', white], neutral, blank])
    check('SeparationColorSpace/3',
          [strip(spot('9 0 R'), extra=[ramp(power=n).encode()]) for n in (1, 2)] +
          [strip(spot(), options='/Decode [1 0] /Mask [1 1]')],
          [pink, quadratic, [red, white, 'ffaaaa', white]])
    variants('FunctionType2/FunctionType', [2, 7], lambda k: strip(spot(ramp(k))), [pink, blank])
    variants('FunctionType2/Domain', ['0 1', '.2 .8', '.8 .2'],
             lambda d: strip(spot(ramp(domain=d, power=2))),
             [quadratic, ['fff5f5', 'ffe3e3', 'ff8e8e', 'ff5c5c'], blank])
    variants('FunctionType2/Range', ['', '/Range [0 1 .2 .8 .2 .8]', '/Range [0 1]'],
             lambda r: strip(spot(ramp(limits=r))), [pink, clipped, blank])

    def calc(kind=4, domain='0 1', limits='0 1 0 1 0 1', filters='',
             program='{1 exch 1 exch sub dup}'):
        spec = f'/FunctionType {kind} /Domain [{domain}] /Range [{limits}] {filters}'
        if filters:
            program = zlib.compress(program.encode()).decode('latin1')
        return strip(spot('9 0 R'), extra=[stream(spec, program)])

    check('FunctionType4/FunctionType',
          [calc(), calc(kind=2), calc(program='{dup dup mul dup}'), calc(program='{4 1 roll}'),
           calc(program='{dup dup -1 mul 1 add 3 1 roll -1 mul 1 add 3 1 roll pop 1 3 1 roll}')],
          [pink, blank, blank, blank, pink])
    variants('FunctionType4/Domain', ['0 1', '.2 .8'], lambda d: calc(domain=d), [pink, clipped])
    variants('FunctionType4/Range', ['0 1 0 1 0 1', '0 1 .2 .8 .2 .8', '0 1'],
             lambda r: calc(limits=r), [pink, clipped, blank])
    variants('FunctionType4/Filter', ['/Filter /FlateDecode', '/Filter /Unknown'],
             lambda f: calc(filters=f), [pink, blank])

    def gray_strip(space):
        return strip(space, gray_data, 8)

    def rgb_strip(space):
        return strip(space, rgb_data, 8)

    check('CalGrayColorSpace/0', [gray_strip(calgray()), gray_strip('/DeviceGray')],
          [neutral, [black, '404040', '808080', white]])
    check('CalGrayColorSpace/1',
          [strip('[/CalGray 9 0 R]', gray_data, 8, extra=[f'<< /WhitePoint {d50} /Gamma 2 >>'.encode()]),
           gray_strip('[/CalGray << >>]'), gray_strip(calgray(options='/BlackPoint [0 .1 0]')),
           strip(f'[/Indexed {calgray()} 3 <004080ff>]')], [squared, blank, blank, neutral])
    variants('CalGrayDict/WhitePoint', [d50, d65, '[1 .9 1]', '[0 1 1]'],
             lambda wp: gray_strip(calgray(wp)), [neutral, neutral, blank, blank])
    variants('CalGrayDict/Gamma', ['1', '2', '0'],
             lambda g: gray_strip(calgray(options='/Gamma ' + g)), [neutral, squared, blank])
    check('CalRGBColorSpace/0', [rgb_strip(calrgb()), rgb_strip('/DeviceRGB'),
                                  strip(f'[/Indexed {calrgb()} 3 <4080c0808080c06040204080>]')],
          [linear, ['4080c0', '808080', 'c06040', '204080'], linear])
    check('CalRGBColorSpace/1',
          [strip('/Photo', rgb_data, 8, names=f' /ColorSpace << /Photo {calrgb()} >>'),
           rgb_strip('[/CalRGB << /Gamma [1 1 1] >>]'), rgb_strip(calrgb(options='/BlackPoint [.1 0 0]')),
           sample('/G cs .5 sc 0 0 20 40 re f /R CS 1 0 0 SCN 8 w 30 0 m 30 40 l S',
                  [(10, 20), (30, 20)], resources=f'/ColorSpace << /G {calgray()} /R {calrgb()} >>')],
          [linear, blank, blank, ['bcbcbc', red]])
    # Exercise both the independent-channel path and a coupled D50 matrix
    # on the same large image. The mask must compare the raw RGB bytes.
    def chart(wp):
        space = calrgb(wp)
        spec = (f'/Type /XObject /Subtype /Image /Width 64 /Height 32 /BitsPerComponent 8 '
                f'/ColorSpace {space} /Mask [128 128 128 128 128 128]')
        row = ''.join(rgb_data[i:i+3] * 16 for i in range(0, 12, 3))
        return sample(draw, points, resources=resources, extra=[stream(spec, row * 32)])

    adapted = ['74bdff', 'adbed8', 'd5a7a0', '528ad7']
    check('CalRGBDict/WhitePoint',
          [rgb_strip(calrgb(d65)), rgb_strip(calrgb(d50)), rgb_strip(calrgb('[1 1 -1]')),
           chart(d65), chart(d50)],
          [linear, adapted, blank, [linear[0], white, *linear[2:]], [adapted[0], white, *adapted[2:]]])
    variants('CalRGBDict/Gamma', ['[1 1 1]', '[2 1 3]', '[1 0 1]'],
             lambda g: rgb_strip(calrgb(options='/Gamma ' + g)),
             [linear, ['47bcaf', '89bc64', 'c6a522', '228964'], blank])
    variants('CalRGBDict/Matrix', [matrix, '', '[1 2 3]'], lambda m: rgb_strip(calrgb(transform=m)),
             [linear, ['00dedb', 'ccb7b4', 'ff0084', '00a4b9'], blank])

    # Little CMS Lab -> XYZ reference values from cal_reference.py.
    lab_bytes = bytes.fromhex('80008080ff808080008080ff')
    chroma = [-30, 30, -30, 30]
    full = ['009874', 'ff007c', '007fff', '8d7600']
    narrow = ['2e8576', 'a66379', '5d79aa', '847643']

    def lab(wp=d50, limits=None):
        bounds = '' if limits is None else '/Range [' + ' '.join(map(str, limits)) + ']'
        return f'[/Lab << /WhitePoint {wp} {bounds} >>]'

    def patches(space, options=''):
        return strip(space, lab_bytes.decode('latin1'), 8, options=options)

    check('LabColorSpace/0', [patches(lab()), strip(f'[/Indexed {lab()} 3 <{lab_bytes.hex()}>]'),
                              patches(lab().replace('/Lab', '/Unknown'))], [full, full, blank])
    lab_ops = ('/L cs 5 0 0 sc 0 0 10 40 re f 50 0 0 sc 10 0 10 40 re f '
               '50 20 -30 scn 20 0 10 40 re f /L CS 50 -60 60 SC 6 w 35 0 m 35 40 l S')
    check('LabColorSpace/1',
          [strip('[/Lab 9 0 R]', lab_bytes.decode('latin1'), 8, extra=[f'<< /WhitePoint {d50} >>'.encode()]),
           sample(lab_ops, points, resources=f' /ColorSpace << /L {lab(limits=chroma)} >>'),
           patches('[/Lab << >>]')], [full, ['101010', '777777', '856cab', '4b8440'], blank])
    variants('LabDict/WhitePoint', [d50, d65, '[1 0 1]'], lambda wp: patches(lab(wp)),
             [full, ['009775', 'ff007b', '0084ff', '937500'], blank])
    check('LabDict/Range', [patches(lab()), patches(lab(limits=chroma)),
                            patches(lab(), '/Decode [0 100 -30 30 -30 30] /Mask [128 128 0 0 128 128]'),
                            patches(lab(limits=[20, -20, 0, 10]))],
          [full, narrow, [white, *narrow[1:]], blank])
    for slot, expected in enumerate([['657d77', 'a66379', '7373ab', '937044'],
                                     ['2e8576', '887278', '417eaa', '747c43'],
                                     ['3c8565', 'aa6268', '717888', '847643'],
                                     ['108687', 'a26389', '5d79aa', '7d7766']]):
        changed = chroma.copy()
        changed[slot] = -10 if slot % 2 == 0 else 10
        variants(f'LabRangeArray/{slot}', [chroma, changed], lambda v: patches(lab(limits=v)),
                 [narrow, expected])

    for device, data, expected in [
        ('DeviceGray', '\x40', '404040'),
        ('DeviceRGB', '\x10\x80\xf0', '1080f0'),
        ('DeviceCMYK', '\x00\xff\xff\x00', red),
    ]:
        variants(device + 'ColorSpace/0', [f'[/{device}]', f'/{device}', '[/Unknown]'],
                 lambda space: strip(space, data * 4, 8), [[expected] * 4] * 2 + [[white] * 4])

    inline = 'q 40 0 0 40 0 0 cm BI /W 4 /H 1 /BPC 2 /CS [/I /RGB 3 <' + swatches + '>] ID \x1b EI Q'
    vector = ('/P cs 0 0 10 40 re f q 1 scn 10 0 10 40 re f Q '
              '/P CS 2 SC 6 w 25 0 m 25 40 l S 3 sc 30 0 10 40 re f')
    names = f' /ColorSpace << /P {indexed} >>'
    check('IndexedColorSpace/0',
          [strip(indexed), strip('/P', names=names), sample(inline, points),
           sample(vector, points, resources=names), strip(indexed.replace('/Indexed', '/Unknown'))],
          [colors, colors, colors, colors, [white] * 4])
    check('IndexedColorSpace/1',
          [strip('[/Indexed /DeviceGray 3 <004080ff>]'),
           strip('[/Indexed [/DeviceCMYK] 3 <00ffff00ff00ffff00000000ffff0000>]'),
           strip(indexed, '\x00\x01\x02\x03', 8)],
          [[black, '404040', '808080', white], [red, black, white, blue], colors])
    check('IndexedColorSpace/2',
          [strip('[/Indexed /DeviceRGB 1 <ff000000ff00>]'),
           strip(indexed, options='/Decode [3 0] /Mask [1 1]'),
           strip(indexed, '\x01\x23', 4), strip(indexed.replace(' 3 ', ' 256 '))],
          [[red, '00ff00', '00ff00', '00ff00'], ['ffff00', white, '00ff00', red], colors, [white] * 4])
    compressed_lut = stream('/Filter /FlateDecode', zlib.compress(bytes.fromhex(swatches)).decode('latin1'))
    check('IndexedColorSpace/3',
          [strip('[/Indexed /DeviceRGB 3 9 0 R]', extra=[compressed_lut]),
           strip(r'[/Indexed /DeviceGray 1 (\000\377)]', '\x50', 1),
           strip(indexed.replace(swatches, 'ff0000'))],
          [colors, [black, white, black, white], [white] * 4])

    # Each row starts on a byte boundary. Zero bits paint with the current
    # nonstroking color, while holes reveal the blue rectangle underneath.
    stencil = '/Type /XObject /Subtype /Image /Width 2 /Height 2 /ImageMask true'
    background = '0 0 1 rg 0 0 40 40 re f 1 0 0 rg '
    corners = [(5, 35), (35, 35), (5, 5), (35, 5)]
    diagonal = [red, blue, blue, red]
    inverse = [blue, red, red, blue]

    def tiles(spec, data='\x40\x80'):
        return sample(background + draw, corners, resources=resources, extra=[stream(spec, data)])

    # The mask is twice the height of its parent. Its zero bits reveal the
    # parent pixels (red and green), never the current yellow fill color.
    rgb_pair = image_dict.replace('DeviceGray', 'DeviceRGB').replace('Width 1', 'Width 2')
    green = '00ff00'
    visible = [red, blue, blue, green]
    holes = [blue] * 4

    def explicit(spec=stencil, data='\x40\x80', points=corners):
        parent = stream(rgb_pair + ' /Mask 9 0 R', '\xff\x00\x00\x00\xff\x00')
        return sample(background + '1 1 0 rg ' + draw, points, resources=resources,
                      extra=[parent, stream(spec, data)])

    # Exercise packed expansion and the final partial byte together. Set the
    # unused low bits to one to catch leakage across scanline boundaries.
    padded = stencil.replace('Width 2 /Height 2', 'Width 17 /Height 128') + ' /Decode [1 0]'
    edge_bits = ('\x80\x00\x7f' * 64 + '\x00\x00\xff' * 64)

    def keyed(decode=''):
        spec = rgb_pair + ' /Mask [10 20 30 40 50 60] ' + decode
        return tiles(spec, '\x0a\x28\x32\x14\x1e\x3d')[:2]

    check('XObjectImage/Mask',
          [tiles(image_dict + ' /Mask [0 0]', '\x00'), keyed(), keyed('/Decode [1 0 1 0 1 0]'),
           explicit(padded, edge_bits, [(0, 39), (39, 39), (0, 0), (39, 0)]),
           explicit(), explicit(stencil + ' /Decode [1 0]'), explicit(data='\x40'),
           explicit(stencil.replace('true', 'false')),
           explicit(stencil.replace('Width 2', 'Width 1'), '\x00\x80'),
           explicit(points=[(0, 39), (39, 39), (39, 0), (40, 0)])],
          [holes, [blue, '141e3d'], [blue, 'ebe1c2'], visible, visible, [blue, green, red, blue],
           holes, holes, [red, green, blue, blue], [red, blue, green, white]])
    variants('XObjectImageMask/Subtype', ['Image', 'Form'],
             lambda kind: explicit(stencil.replace('/Subtype /Image', '/Subtype /' + kind)),
             [visible, holes])
    variants('XObjectImageMask/BitsPerComponent', [1, 8],
             lambda bits: explicit(stencil + f' /BitsPerComponent {bits}', '\x40\x80\x00\x00'),
             [visible, holes])
    compressed = zlib.compress(b'\x40\x80').decode('latin1')
    variants('XObjectImageMask/Filter', ['', ' /Filter /FlateDecode'],
             lambda opt: explicit(stencil + opt, compressed if opt else '\x40\x80'), [visible, visible])
    # PNG Up stores the second row as a difference from the first.
    predicted = zlib.compress(b'\x02\x40\x02\x40').decode('latin1')
    variants('XObjectImageMask/DecodeParms', [1, 12],
             lambda pred: explicit(stencil + ' /Filter /FlateDecode /DecodeParms '
                                   f'<< /Predictor {pred} /Columns 2 /BitsPerComponent 1 >>', predicted),
             [[red, green, red, blue], visible])

    gray = stencil.replace('/ImageMask true', '/ImageMask false /ColorSpace /DeviceGray /BitsPerComponent 1')
    check('XObjectImage/ImageMask', [tiles(gray), tiles(stencil + ' /BitsPerComponent 1')],
          [[black, white, white, black], diagonal])
    inline = 'q 40 0 0 40 0 0 cm BI /W 2 /H 2 /IM true /D [1 0] ID \x40\x80 EI Q'
    page = read(document(background + inline))
    check('XObjectImageMask/ImageMask', [tiles(stencil), page and [page[4](*xy) for xy in corners]],
          [diagonal, inverse])
    variants('XObjectImageMask/Decode', ['0 1', '1 0'],
             lambda d: tiles(stencil + f' /Decode [{d}]'), [diagonal, inverse])
    variants('XObjectImageMask/Width', [1, 2], lambda w: tiles(stencil.replace('Width 2', f'Width {w}')),
             [[red, red, blue, blue], diagonal])
    variants('XObjectImageMask/Height', [1, 2], lambda h: tiles(stencil.replace('Height 2', f'Height {h}'),
                                                             '\x40\x80'[:h]),
             [[red, blue, red, blue], diagonal])

    def transition(spec, interpolate):
        paint = render(background + draw, resources=resources,
                       extra=[stream(spec + ' /Interpolate ' + interpolate, '\x40\x80')])
        middle = bytes.fromhex(paint(19, 35))
        return paint(0, 39), 100 < middle[0] < 160, 100 < middle[1] < 160, paint(40, 35)

    variants('XObjectImage/Interpolate', ['false', 'true'], lambda flag: transition(gray, flag),
             [(black, False, False, white), (black, True, True, white)])
    variants('XObjectImageMask/Interpolate', ['false', 'true'], lambda flag: transition(stencil, flag),
             [(red, False, False, white), (red, True, False, white)])

    # A solid red texel over blue makes R = opacity and B = 255 - opacity.
    # Mask resolution is independent of the color plane unless Matte is present.
    def soft(data, w=2, h=1, bits=8, options='', source='\xff\x00\x00', enabled=True,
             points=((0, 39), (39, 0), (40, 20)), state='', space='DeviceGray', subtype='Image', gray=False):
        color = image_dict if gray else image_dict.replace('DeviceGray', 'DeviceRGB')
        if enabled:
            color += ' /SMask 9 0 R'
        mask = (f'/Type /XObject /Subtype /{subtype} /Width {w} /Height {h} /BitsPerComponent {bits} '
                f'/ColorSpace /{space} {options}')
        return sample(background + state + draw, points,
                      resources=resources + ' /ExtGState << /Half << /ca 0.5 >> >>',
                      extra=[stream(color, source), stream(mask, data)])

    key = 'XObjectImageSoftMask/'
    ends = [blue, red, white]
    half = ['80007f', '80007f', white]
    check('XObjectImage/SMask',
          [soft('\x00\xff', enabled=False), soft('\x00\xff'), soft('\x80\x80', state='/Half gs '),
           soft('\x00\xff', source='\x00', gray=True), soft('\x80')],
          [[red, red, white], ends, ['4000bf', '4000bf', white], [blue, black, white], [blue, blue, white]])
    variants(key + 'Subtype', ['Image', 'Form'], lambda kind: soft('\x00\xff', subtype=kind),
             [ends, [blue, blue, white]])
    variants(key + 'Width', [1, 2], lambda w: soft('\x00\xff'[:w], w=w), [[blue, blue, white], ends])
    variants(key + 'Height', [1, 2], lambda h: soft('\xff\x00'[:h], w=1, h=h),
             [[red, red, white], [red, blue, white]])
    variants(key + 'Decode', ['0 1', '1 0'], lambda d: soft('\x00\xff', options=f'/Decode [{d}]'),
             [ends, [red, blue, white]])
    variants(key + 'BitsPerComponent', [(1, '\x40'), (2, '\x60'), (4, '\x1e'), (8, '\x80\x80')],
             lambda pair: soft(pair[1], bits=pair[0]),
             [ends, ['5500aa', 'aa0055', white], ['1100ee', 'ee0011', white], half])
    variants(key + 'Matte', ['', '/Matte [1 1 1]'],
             lambda opt: soft('\x80', w=1, source='\xff\x7f\x7f', options=opt),
             [['8040bf', '8040bf', white], half])
    variants(key + 'Filter', ['', '/Filter /FlateDecode'],
             lambda opt: soft(zlib.compress(b'\x00\xff').decode('latin1') if opt else '\x00\xff', options=opt),
             [ends, ends])
    variants(key + 'DecodeParms', [1, 2],
             lambda pred: soft(zlib.compress(b'\x40\x40').decode('latin1'),
                               options=f'/Filter /FlateDecode /DecodeParms << /Predictor {pred} /Columns 2 >>'),
             [['4000bf', '4000bf', white], ['4000bf', '80007f', white]])

    def ramp(flag):
        left, mid, right, outside = soft('\x00\xff', options='/Interpolate ' + flag,
                                         points=[(0, 20), (19, 20), (39, 20), (40, 20)])
        r, g, b = bytes.fromhex(mid)
        return left, 118 <= r <= 123, g, r + b, right, outside

    variants(key + 'Interpolate', ['false', 'true'], ramp,
             [(blue, False, 0, 255, red, white), (blue, True, 0, 255, red, white)])
    variants(key + 'ColorSpace', ['DeviceGray', 'DeviceRGB'],
             lambda space: soft('\x80\x80', space=space), [half, [blue, blue, white]])
    variants(key + 'ImageMask', ['false', 'true'],
             lambda flag: soft('\x40', bits=1, options='/ImageMask ' + flag), [ends, [blue, blue, white]])

    # Annotation appearance streams avoid host-dependent default annotation art.
    appearance = stream(form, '1 0 0 rg ' + rect)
    note = '<< /Type /Annot /Subtype /Square /Rect [0 0 20 20] /AP << /N 9 0 R >> >>'
    def annotated(annot, refs='/Annots [8 0 R]'):
        return render('', attributes=refs, extra=[annot.encode(), appearance])(10, 10)
    variants('PageObject/Annots', ['', '/Annots [8 0 R]'], lambda refs: annotated(note, refs), [white, red])
    variants('AnnotSquare/Rect', [note, note.replace('[0 0 20 20]', '[30 30 50 50]')], annotated, [red, white])
    variants('AnnotSquare/F', [note, note.replace('/Rect', '/F 2 /Rect')], annotated, [red, white])
    variants('AnnotSquare/AP', [red, blue],
             lambda color: render('', attributes='/Annots [8 0 R]', extra=[note.encode(), stream(form,
                 ('1 0 0 rg ' if color == red else '0 0 1 rg ') + rect)])(10, 10), [red, blue])
    variants('FontType1/BaseFont', ['Helvetica', 'Courier'],
             lambda name: bounds(text('', 'iiii'), base_font=name)[2] > 30, [False, True])
