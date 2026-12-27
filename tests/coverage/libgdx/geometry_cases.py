"""Circle, ellipse and integral-grid state observed against upstream libGDX."""
import re


def fixtures():
    for name, fields, ctor in [('Circle', ['x','y','radius'], 'new Circle(2,3,5)'),
                                ('Ellipse', ['x','y','width','height'], 'new Ellipse(2,3,8,4)')]:
        base=f'{name} a = {ctor}; '
        for field in fields:
            yield name, field, base+f'a.{field} = 7; return a.{field};'
        for method in ['area','circumference','hashCode']:
            for shape in [ctor, f'new {name}()']:
                yield name, method+'()', f'return {shape}.{method}();'
        for other in [ctor, f'new {name}()', 'new Vector2()', 'new Rectangle()', 'null']:
            yield name,'equals(java.lang.Object)',f'return {ctor}.equals({other}) ? 1 : 0;'
        for args,signature in [('2,3','float,float'),('new Vector2(2,3)','Vector2'),('30,3','float,float'),('new Vector2(30,3)','Vector2')]:
            yield name,f'contains({signature})',base+f'return a.contains({args}) ? 1 : 0;'
        for args,signature in [('8,9','float,float'),('new Vector2(8,9)','Vector2')]:
            for field in ['x','y']:
                yield name,f'setPosition({signature})',base+f'a.setPosition({args}); return a.{field};'
        constructors=[('', ''),(ctor,name),('new Vector2(2,3),new Vector2(5,7)','Vector2,Vector2')]
        if name=='Circle':
            constructors += [('2,3,5','float,float,float'),('new Vector2(2,3),5','Vector2,float')]
            sets=[('8,9,4','float,float,float'),('new Vector2(8,9),4','Vector2,float'),('new Circle(8,9,4)','Circle'),('new Vector2(8,9),new Vector2(11,13)','Vector2,Vector2')]
            for setter,field in [('setX','x'),('setY','y'),('setRadius','radius')]:
                yield name,setter+'(float)',base+f'a.{setter}(9); return a.{field};'
            for other in ['new Circle(2,3,1)','new Circle(2,3,5)','new Circle(10,3,3)','new Circle(30,3,1)','new Circle(2,3,6)']:
                for method in ['contains','overlaps']:
                    yield name,method+'(Circle)',base+f'return a.{method}({other}) ? 1 : 0;'
        else:
            constructors += [('2,3,8,4','float,float,float,float'),('new Vector2(2,3),8,4','Vector2,float,float'),('new Circle(2,3,5)','Circle')]
            sets=[('8,9,4,6','float,float,float,float'),('new Ellipse(8,9,4,6)','Ellipse'),('new Circle(8,9,4)','Circle'),('new Vector2(8,9),new Vector2(4,6)','Vector2,Vector2')]
            for field in ['width','height']:
                yield name,'setSize(float,float)',base+f'a.setSize(10,12); return a.{field};'
        for args,signature in constructors:
            for field in fields:
                yield name,f'<init>({signature})',f'{name} a = new {name}({args}); return a.{field};'
        for args,signature in sets:
            for field in fields:
                yield name,f'set({signature})',base+f'a.set({args}); return a.{field};'
    for name,n in [('GridPoint2',2),('GridPoint3',3)]:
        coords=','.join(['3','4','12'][:n]); shifted=','.join(['-2','6','8'][:n])
        fields=['x','y','z'][:n]; prim=','.join(['int']*n); base=f'{name} a = new {name}({coords}); '
        limits = ','.join(['16777217', '2147483647', '-16777217'][:n])
        for field in fields:
            yield name, f'<init>({prim})', f'return new {name}({limits}).{field};'
            yield name, 'cpy()', f'return new {name}({limits}).cpy().{field};'
            yield name,field,base+f'a.{field} = -7; return a.{field};'
        for args,sig in [('', ''),(coords,prim),(f'new {name}({coords})',name)]:
            for field in fields:
                yield name,f'<init>({sig})',f'return new {name}({args}).{field};'
        for method in ['set','add','sub']:
            for args,sig in [(shifted,prim),(f'new {name}({shifted})',name)]:
                for field in fields:
                    yield name,f'{method}({sig})',base+f'a.{method}({args}); return a.{field};'
        yield name,'cpy()',base+f'{name} b = a.cpy(); a.x = 19; return b.x;'
        for method in ['dst','dst2']:
            for args,sig in [(shifted,prim),(f'new {name}({shifted})',name)]:
                yield name,f'{method}({sig})',base+f'return a.{method}({args});'
        yield name,'hashCode()',base+'return a.hashCode();'
        for other in [f'new {name}({coords})',f'new {name}()', 'null']:
            yield name,'equals(java.lang.Object)',base+f'return a.equals({other}) ? 1 : 0;'
        yield name,f'add({prim})',base+f'a.x=2147483647; a.add({",".join(["1"]*n)}); return a.x;'


    owner = 'com.badlogic.gdx.utils.Scaling'
    modes = ['fit', 'contain', 'fill', 'fillX', 'fillY', 'stretch', 'stretchX', 'stretchY', 'none']
    for index, mode in enumerate(modes):
        other = modes[(index + 1) % len(modes)]
        field = f'Scaling.{mode}'
        yield owner, mode, f'return {field} == Scaling.{other} ? 0 : 1;'
        yield owner, mode, f'return {field}.apply(4,3,10,8).x;'
        saved = f'var a = {field}.apply(3,2,17,11); var b = Scaling.{other}.apply(5,3,15,12); '
        yield owner, mode, saved+'return a == b ? a.y : -1;'
        yield owner, mode, saved+'var saved = b.cpy(); a.setZero(); return saved.x;'
        for args in ('8,6,32,24', '16,9,6,8', '9,16,8,6', '7,3,19,13', '5,9,0,3', '5,9,3,0',
                     '0,4,9,3', '4,0,9,3', '0,0,0,0', '-7,3,8,5', '16777217,9,160,90'):
            for axis in 'xy':
                yield owner, 'apply(float,float,float,float)', f'return {field}.apply({args}).{axis};'


def cases():
    for coords in ('1,2,3', '-0.0f,-3.25f,0.125f', '1.0e7f,0.001f,0.0001f'):
        yield 'Circle', 'toString()', f'new Circle({coords}).toString()'
        yield 'Ellipse', 'toString()', f'new Ellipse({coords},-8).toString()'
    for coords in ('0,0', '-5,42', '-2147483648,2147483647'):
        yield 'GridPoint2', 'toString()', f'new GridPoint2({coords}).toString()'
        yield 'GridPoint3', 'toString()', f'new GridPoint3({coords},-7).toString()'
    for index,(name,signature,_) in enumerate(fixtures()):
        yield name,signature,f'shapeCase{index}()'


def helpers(language):
    out=[]
    for index,(name,signature,body) in enumerate(fixtures()):
        # Keep integer coordinates exact even outside the binary32 mantissa.
        if language=='java':
            integer = name.startswith('GridPoint') and not signature.startswith('dst')
            result = 'int' if integer else 'double'
            out.append(f'static {result} shapeCase{index}() {{ {body} }}')
        else:
            body=re.sub(r'(?:Circle|Ellipse|GridPoint2|GridPoint3) (\w+) =',r'const \1 =',body)
            out.append(f'function shapeCase{index}() {{ {body} }}')
    return '\n'.join(out)+'\n'
