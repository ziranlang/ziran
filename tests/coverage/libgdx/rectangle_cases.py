"""Rectangle overloads, mutable fields and reusable scratch instances."""


def parsing():
    for text in ('[1,2,3,4]', '[ 1.25f ,-2.5D,+3E1,.5]', '[0x1.2p2,-0x1p-1,-0,7.]',
                 '[NaN,Infinity,-Infinity,1.25e-2]', '[1e-50,-1e-50,1e50,-1e50]'):
        yield f'return r.fromString("{text}") == r;', 'boolean'
        yield f'return r.fromString("{text}").toString();', 'String'
    for text in ('', '[]', '(5,6,7,8)', '[5,6,7,8] ', '[5,6,7]', '[5,6,7,8,9]',
                 '[,6,7,8]', '[5,foo,7,8]', '[5,6,0x10,8]', '[5,6,7,]', '[5,6,7,1 2]',
                 '[5,6,7,NaNf]', '[5,6,7,infinity]', '[5,6,7,1e]'):
        yield (f'try {{ r.fromString("{text}"); return "accepted"; }} '
               'catch (Exception e) { return r.toString(); }'), 'String'


def cases():
    for i, _ in enumerate(parsing()):
        yield 'Rectangle', 'fromString(java.lang.String)', f'rectParse{i}()'
    r = 'new Rectangle(1,2,8,6)'
    for field in ('x', 'y', 'width', 'height'):
        yield 'Rectangle', field, f'rectWrite{field}()'
        for i in range(3):
            yield 'Rectangle', 'merge(Vector2[])', f'rectMerge{i}().{field}'
    yield 'Rectangle', 'merge(Vector2[])', 'rectMergeNull()'
    yield 'Rectangle', 'merge(Vector2[])', 'rectMergeIdentity()'
    for scratch in ('tmp', 'tmp2'):
        yield 'Rectangle', scratch, f'Rectangle.{scratch} == Rectangle.{scratch}'
        yield 'Rectangle', scratch, f'rectScratch{scratch}()'
    for data in ['1,2,8,6', '0,0,0,0', '-0.0f,0,0,0', '1,-2,8,6', '0,2,8,6',
                 '1,2,0,6', '1,2,8,-6', '-3.25f,0.5f,0.125f,48']:
        other = f'new Rectangle({data})'
        yield 'Rectangle', 'toString()', f'{other}.toString()'
        yield 'Rectangle', 'hashCode()', f'{other}.hashCode()'
        yield 'Rectangle', 'equals(java.lang.Object)', f'{r}.equals({other})'
        yield 'Rectangle', 'equals(java.lang.Object)', f'{other}.equals(new Rectangle({other}))'
    for other in ('null', 'new Vector2()', 'new Circle()', 'new Rectangle(-0.0f,0,0,0)'):
        yield 'Rectangle', 'equals(java.lang.Object)', f'new Rectangle().equals({other})'
    for circle in ['1,2,0', '9,8,0', '5,5,3', '4,5,3', '6,5,3', '5,5,3.01f',
                   '5,4,3', '5,6,3', '3,5,3', '7,5,3', '-2,0,1', '2,3,-1']:
        yield 'Rectangle', 'contains(Circle)', f'{r}.contains(new Circle({circle}))'


def helpers(language):
    java = language == 'java'
    decl = 'Rectangle' if java else 'const'

    def method(name, body, result='float'):
        if java:
            return f'static {result} {name}() {{ {body} }}\n'
        ts = {'float': 'number', 'String': 'string'}.get(result, result)
        return f'function {name}(): {ts} {{ {body} }}\n'

    for field in ('x', 'y', 'width', 'height'):
        yield method('rectWrite' + field, f'{decl} r = new Rectangle(); r.{field} = 16777217; '
                     f'return r.{field} - 16777216;')
    for scratch, other in [('tmp', 'tmp2'), ('tmp2', 'tmp')]:
        yield method('rectScratch' + scratch, f'Rectangle.{other}.set(1,2,3,4); '
                     f'Rectangle.{scratch}.set(4,6,8,10); return Rectangle.{scratch}.area() + Rectangle.{other}.area();')
    create = f'{decl} r = new Rectangle(1,2,8,6); '
    for i, points in enumerate(['', 'new Vector2(4,5)', 'new Vector2(-2,11),new Vector2(12,-3),new Vector2(4,5)']):
        array = 'new Vector2[]{' + points + '}' if java else '[' + points + ']'
        if not points:
            array = 'new Vector2[0]' if java else 'new Array<Vector2>()'
        declare = f'Vector2[] points = {array}; ' if java else f'const points: Vector2[] = {array}; '
        yield method(f'rectMerge{i}', create + declare + 'return r.merge(points);', 'Rectangle')
    yield method('rectMergeIdentity', create + f'return r.merge({array}) == r;', 'boolean')
    bad = ('Vector2[] empty = new Vector2[1]; Vector2[] points = new Vector2[]{new Vector2(-2,11),empty[0]}; ' if java else
           'const points: any = [new Vector2(-2,11),null]; ')
    catch = 'Exception e' if java else 'e'
    yield method('rectMergeNull', create + bad + f'try {{ r.merge(points); return -1; }} '
                 f'catch ({catch}) {{ return r.x + r.y + r.width + r.height; }}')
    for i, (body, result) in enumerate(parsing()):
        if not java:
            body = body.replace('catch (Exception e)', 'catch (e)')
        yield method(f'rectParse{i}', create + body, result)
