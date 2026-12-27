"""Compare vertex ownership, transform caches, polygon geometry and path lengths."""

import re

PACKAGE = 'com.badlogic.gdx.math.'
V = PACKAGE + 'Vector2'
POINTS = 'new float[] {0,0, 4,0, 4,3, 2,1, 0,3}'
TRANSFORM = 'p.setPosition(5,-3); p.setOrigin(1,2); p.setScale(-1.25f,2); p.setRotation(37); '


def rejected(body):
    return 'try { ' + body + ' return false; } catch (Exception e) { return true; }'


def common(name):
    init = f'var v = {POINTS}; var p = new {name}(v); '
    default = f'var p = new {name}(); '
    short = 'new float[] {1,2,3,4}' if name == 'Polygon' else 'new float[] {1,2}'
    yield '<init>()', default + 'return p.getVertices().length;'
    yield '<init>()', default + 'return p.getTransformedVertices().length;'
    yield '<init>(float[])', init + 'return p.getVertices() == v;'
    yield '<init>(float[])', rejected(f'new {name}({short});')
    odd = f'var p = new {name}(new float[] {{0,0,4,0,0,3,99}}); '
    yield '<init>(float[])', odd + 'return p.getVertices().length;'
    yield 'getTransformedVertices()', odd + rejected('p.getTransformedVertices();')
    yield 'getVertices()', init + 'v[1] = -9; return p.getVertices()[1];'
    yield 'getVertices()', init + TRANSFORM + 'return p.getVertices()[4];'
    yield 'setVertices(float[])', default + f'var v = {POINTS}; p.setVertices(v); return p.getVertices() == v;'
    yield 'setVertices(float[])', init + rejected(f'p.setVertices({short});')
    cached = init + 'var world = p.getTransformedVertices(); '
    yield 'getTransformedVertices()', cached + 'return world != v && world == p.getTransformedVertices();'
    yield 'getTransformedVertices()', cached + 'v[0] = 12; return p.getTransformedVertices()[0];'
    yield 'dirty()', cached + 'v[0] = 12; p.dirty(); return p.getTransformedVertices()[0];'
    yield 'dirty()', cached + 'p.dirty(); return world == p.getTransformedVertices();'
    yield 'getTransformedVertices()', cached + 'world[2] = -20; return p.getBoundingRectangle().x;'
    yield 'dirty()', cached + 'world[2] = -20; p.dirty(); return p.getBoundingRectangle().x;'
    yield 'getBoundingRectangle()', init + 'var r = p.getBoundingRectangle(); r.x = 99; return p.getBoundingRectangle().x;'
    for points in ('0,0,1,0,0,1', '0,0,4,1,2,2,4,4,2,1', '0,0,4,1,2,2,4,4,2,1,1,2'):
        changed = cached + f'p.setVertices(new float[] {{{points}}}); '
        for result in ('world == p.getTransformedVertices()', 'p.getTransformedVertices().length',
                       'p.getBoundingRectangle().height', 'p.getTransformedVertices()[2]'):
            yield 'setVertices(float[])', changed + f'return {result};'
    for prop in ('X', 'Y', 'ScaleX', 'ScaleY', 'OriginX', 'OriginY', 'Rotation'):
        yield f'get{prop}()', default + f'return p.get{prop}();'
        yield f'get{prop}()', init + TRANSFORM + f'return p.get{prop}();'
    for signature, call in [('setOrigin(float,float)', 'setOrigin(-4,9)'),
                            ('setPosition(float,float)', 'setPosition(8,-2)'),
                            ('translate(float,float)', 'translate(-8,3)'),
                            ('setRotation(float)', 'setRotation(90)'), ('rotate(float)', 'rotate(-52)'),
                            ('setScale(float,float)', 'setScale(0,-3)'), ('scale(float)', 'scale(0.5f)')]:
        changed = init + TRANSFORM + 'p.getTransformedVertices(); p.' + call + '; '
        for index in (0, 1, 6, 7):
            yield signature, changed + f'return p.getTransformedVertices()[{index}];'
    for change in ('', TRANSFORM, 'p.setScale(1,0);', 'p.setOrigin(2,1); p.rotate(90);'):
        for index in range(10):
            yield 'getTransformedVertices()', init + change + f'return p.getTransformedVertices()[{index}];'
        for key in ('x', 'y', 'width', 'height', 'area()'):
            yield 'getBoundingRectangle()', init + change + f'return p.getBoundingRectangle().{key};'
    yield 'getBoundingRectangle()', init + 'var r = p.getBoundingRectangle(); p.translate(1,2); return r == p.getBoundingRectangle();'
    yield 'getBoundingRectangle()', default + rejected('p.getBoundingRectangle();')
    for change in ('', 'p.translate(1,2);'):
        for x, y in ((0, 0), (2, 0), (2, 1), (1, 1), (1, 2), (2, 2), (3, 1), (4, 0), (0, 3), (2, 4), (-1, 1)):
            yield 'contains(float,float)', init + change + f'return p.contains({x},{y});'
            yield f'contains({V})', init + change + f'return p.contains(new Vector2({x},{y}));'


def polygon():
    init = f'var p = new Polygon({POINTS}); '
    yield 'getVertexCount()', init + 'return p.getVertexCount();'
    yield 'setVertex(int,float,float)', init + 'var v = p.getVertices(); p.setVertex(1,9,7); return v[2];'
    yield 'contains(float,float)', 'return new Polygon().contains(0,0);'
    yield 'getVertexCount()', 'return new Polygon().getVertexCount();'
    for seq in (POINTS, 'new float[] {0,0,0,3,4,0}', 'new float[] {1,1,2,2,3,3}'):
        for change in ('', TRANSFORM, 'p.setScale(-1,1);'):
            start = f'var p = new Polygon({seq}); ' + change
            yield 'area()', start + 'return p.area();'
            for key in 'xy':
                yield f'getCentroid({V})', start + f'return p.getCentroid(new Vector2(8,9)).{key};'
    yield 'area()', rejected('new Polygon().area();')
    yield f'getCentroid({V})', rejected('new Polygon().getCentroid(new Vector2());')
    yield f'getCentroid({V})', init + 'var out = new Vector2(); return p.getCentroid(out) == out;'
    for i in (-1, 5, 7):
        yield 'setVertex(int,float,float)', init + rejected(f'p.setVertex({i},1,2);')
        yield f'getVertex(int,{V})', init + rejected(f'p.getVertex({i},new Vector2());')
    for i in (0, 2, 4):
        for key in 'xy':
            yield f'getVertex(int,{V})', init + TRANSFORM + f'return p.getVertex({i},new Vector2()).{key};'
            yield 'setVertex(int,float,float)', init + f'p.getTransformedVertices(); p.setVertex({i},5,-4); return p.getVertex({i},new Vector2()).{key};'
    yield f'getVertex(int,{V})', init + 'var out = new Vector2(); return p.getVertex(1,out) == out;'
    for expr in ['getX()', 'getY()', 'getOriginX()', 'getOriginY()', 'getScaleX()', 'getScaleY()', 'getRotation()', 'area()']:
        yield 'resetTransformations()', init + TRANSFORM + f'p.area(); p.resetTransformations(); return p.{expr};'


def polyline():
    init = f'var v = {POINTS}; var p = new Polyline(v); '
    for prop in ('Length', 'ScaledLength'):
        method = f'get{prop}()'
        yield method, f'return new Polyline().{method};'
        for change in ('', TRANSFORM, 'p.setScale(2,-3);', 'p.setScale(0,0);'):
            yield method, init + change + f'return p.{method};'
        saved = init + TRANSFORM + f'p.{method}; '
        for change in ('v[2] = -10; p.dirty();', 'p.setVertices(new float[] {0,0,3,4});',
                       'p.setScale(3,4);', 'p.scale(2);'):
            yield method, saved + change + f' return p.{method};'
            yield f'calculate{prop}()', saved + change + f' p.calculate{prop}(); return p.{method};'


def utilities():
    for coords in ('0,0,4,0,0,3', '0,0,0,3,4,0', '1,1,2,2,3,3', '0,0,4,0,4,3,2,1,0,3'):
        size = len(coords.split(','))
        for offset in (0, 2):
            values = f'99,98,{coords},97,96' if offset else coords
            start = 'var v = new float[] {' + values + '}; '
            args = f'v,{offset},{size}'
            yield 'polygonArea(float[],int,int)', start + f'return GeometryUtils.polygonArea({args});'
            for key in 'xy':
                yield f'polygonCentroid(float[],int,int,{V})', start + f'return GeometryUtils.polygonCentroid({args},new Vector2(3,4)).{key};'
            for method in ('isClockwise', 'isCCW'):
                yield f'{method}(float[],int,int)', start + f'return GeometryUtils.{method}({args});'
            for method in ('reverseVertices', 'ensureClockwise', 'ensureCCW'):
                for i in range(len(values.split(','))):
                    result = f'return v[{i}];'
                    yield f'{method}(float[],int,int)', start + f'GeometryUtils.{method}({args}); ' + result
                    if not offset and method != 'reverseVertices':
                        yield f'{method}(float[])', start + f'GeometryUtils.{method}(v); ' + result
    small = 'var v = new float[] {1,2,3,4}; '
    yield f'polygonCentroid(float[],int,int,{V})', small + rejected('GeometryUtils.polygonCentroid(v,0,4,new Vector2());')
    for method in ('polygonArea', 'isClockwise', 'isCCW'):
        for args in ('-1,6', '0,8', '1,6'):
            yield f'{method}(float[],int,int)', small + rejected(f'GeometryUtils.{method}(v,{args});')
    for method in ('isClockwise', 'isCCW'):
        yield f'{method}(float[],int,int)', small + f'return GeometryUtils.{method}(v,0,4);'


def triangles():
    tri = ','.join(['float'] * 6)
    for args in ('0,0,4,0,0,3', '1,-2,3,6,8,6', '-4,3,5,-2,7,3', '0,0,0,3,4,0',
                 '1,1,2,2,3,3', '0,0,1,0,2,0.0000001f', '0,0,1,0,2,0.000002f'):
        for method in ('colinear', 'triangleArea', 'triangleCircumradius', 'triangleQuality'):
            yield f'{method}({tri})', f'return GeometryUtils.{method}({args});'
        for key in 'xy':
            yield f'triangleCentroid({tri},{V})', f'return GeometryUtils.triangleCentroid({args},new Vector2()).{key};'
            yield f'triangleCircumcenter({tri},{V})', ('try { return GeometryUtils.triangleCircumcenter(' + args +
                                                     ',new Vector2()).' + key + '; } catch (Exception e) { return "colinear"; }')
            for end in ('0,0', '1,-4', '3,3'):
                yield f'quadrilateralCentroid({tri},float,float,{V})', f'return GeometryUtils.quadrilateralCentroid({args},{end},new Vector2()).{key};'
    for args in ('1,-5,6', '1,5,6', '-1,5,-6', '2,1,-3', '1,0,1', '1,-2,1', '1,-3,0',
                 '0,2,-3', '0,2,3', '0,0,3', '0,0,0', '1,-1,0.01f'):
        yield 'lowestPositiveRoot(float,float,float)', f'return GeometryUtils.lowestPositiveRoot({args});'
    vecs = ','.join([V] * 5)
    init = 'var a = new Vector2(1,2); var b = new Vector2(5,3); var c = new Vector2(-3,8); var out = new Vector2(); '
    for point in ('0,0', '1,0', '0,1', '0.25f,0.75f', '0.75f,0.26f', '0,-2', '1,2', '-3,8', '4,7'):
        start = init + f'var p = new Vector2({point}); '
        yield f'barycoordInsideTriangle({V})', start + 'return GeometryUtils.barycoordInsideTriangle(p);'
        yield f'fromBarycoord({V},float,float,float)', start + 'return GeometryUtils.fromBarycoord(p,-2,5,3);'
        for method in ('toBarycoord', 'fromBarycoord'):
            for key in 'xy':
                yield f'{method}({vecs})', start + f'return GeometryUtils.{method}(p,a,b,c,out).{key};'
            yield f'{method}({vecs})', start + f'return GeometryUtils.{method}(p,a,b,c,out) == out;'
    for key in 'xy':
        yield f'toBarycoord({vecs})', init + f'return GeometryUtils.toBarycoord(a,a,a,c,out).{key};'


def fixtures():
    for signature, body in (*utilities(), *triangles()):
        yield PACKAGE + 'GeometryUtils', signature, body
    for name, specific in [('Polygon', polygon), ('Polyline', polyline)]:
        for group in (common(name), specific()):
            for signature, body in group:
                yield PACKAGE + name, signature, body


def helpers(language):
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object polygonCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'new float\[\] \{([^}]*)\}', r'[\1]', body)
            body = re.sub(r'(?<=\d)f\b', '', body.replace('var ', 'const ').replace('Exception e', 'e'))
            yield f'function polygonCase{i}(): any {{ {body} }}\n'


def cases():
    for i, (owner, signature, _) in enumerate(fixtures()):
        yield owner, signature, f'polygonCase{i}()'
