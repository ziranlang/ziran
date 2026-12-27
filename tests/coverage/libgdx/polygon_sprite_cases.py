"""Atlas UV interpolation and packed polygon sprites against JVM libGDX."""
import re
import texture_cases as textures

REGION = textures.G+'g2d.TextureRegion'
POLYGON = textures.G+'g2d.PolygonRegion'
SPRITE = textures.G+'g2d.PolygonSprite'
COLOR = textures.G+'Color'
IMPORTS = textures.IMPORTS + [(name, 'contracts.c') for name in (POLYGON, SPRITE)] + [(COLOR,'color.c')]
imports = textures.imports
BASE = (textures.START + 'var r=new TextureRegion(t,2,3,16,8); '
        'var points=new float[]{0,0,12,1,16,5,8,8,2,6}; var triangles=new short[]{0,1,4,1,2,4,2,3,4}; ')
SHAPE = 'var shape=new PolygonRegion(r,points,triangles); '
START = BASE+SHAPE+'var s=new PolygonSprite(shape); '
MOVE = 's.setBounds(3,-2,24,16); s.setOrigin(1.5f,3); s.setScale(-0.75f,2); s.setRotation(24); '


def region():
    for flip in ('false,false','true,true'):
        setup=BASE+f'r.flip({flip}); '+SHAPE
        for i in range(10):
            yield POLYGON, f'<init>({REGION},float[],short[])', setup+f'return shape.getTextureCoords()[{i}];'
    setup=BASE+SHAPE
    yield POLYGON,'getRegion()',setup+'return shape.getRegion()==r;'
    yield POLYGON,'getVertices()',setup+'points[3]=87; return shape.getVertices()[3];'
    yield POLYGON,'getTriangles()',setup+'triangles[0]=3; return shape.getTriangles()[0];'
    yield POLYGON,'getTextureCoords()',setup+'var uv=shape.getTextureCoords(); points[0]=33; r.flip(true,false); return uv[0];'
    yield POLYGON,'getTextureCoords()',setup+'var uv=shape.getTextureCoords(); uv[4]=7; return shape.getTextureCoords()[4];'


def transform():
    for getter in ('X','Y','Width','Height','OriginX','OriginY','ScaleX','ScaleY','Rotation'):
        yield f'<init>({POLYGON})',START+f'return s.get{getter}();'
        yield f'get{getter}()',START+MOVE+f'return s.get{getter}();'
    edits = [('setX','8'), ('setY','-4'), ('setPosition','2,-1'), ('translateX','-3'),
             ('translateY','12'), ('translate','4,5'), ('setBounds','1,5,20,9'), ('setSize','9,11'),
             ('setOrigin','-5,2'), ('setRotation','-31'), ('rotate','14'),
             ('scale','0.25f'), ('setScale','3'), ('setScale','-0.4f,2')]
    for key,args in edits:
        sig = key+'('+','.join(['float']*(1+args.count(',')))+')'
        for cached in ('', 's.getVertices(); '):
            setup = START+MOVE+cached+f's.{key}({args}); '
            for i in (0,1,10,11,20,21):
                yield sig,setup+f'return s.getVertices()[{i}];'
    for i in range(25):
        yield 'getVertices()',START+MOVE+f'return s.getVertices()[{i}];'
    for key in ('x','y','width','height'):
        yield 'getBoundingRectangle()',START+MOVE+f'var b=s.getBoundingRectangle(); s.translate(2,4); return b==s.getBoundingRectangle()?b.{key}:-99;'
    yield 'getVertices()', START+'var v=s.getVertices(); v[0]=14; s.translateX(4); return s.getVertices()[0];'
    yield 'getRegion()',START+'return s.getRegion()==shape;'


def copying():
    for method,edit in [('setColor(float,float,float,float)','s.setColor(0.55f,0.75f,1,0.8f);'),
                        (f'setColor({COLOR})','var tint=new Color(1,0.5f,0.25f,1); s.setColor(tint); tint.set(0,0,0,0);')]:
        for expr in ('getVertices()[2]','getVertices()[22]','getColor().toString()',
                     'getVertices()[2]==s.getColor().toFloatBits()', 'getVertices()[22]==s.getColor().toFloatBits()'):
            yield method,START+edit+f'return s.{expr};'
    yield 'getColor()', START+'var c=s.getColor(); s.setColor(1,0.5f,0,1); return c.g;'
    yield 'getPackedColor()', START+'var c=s.getColor(); s.getVertices()[2]=new Color(1,0.5f,0.25f,1).toFloatBits(); return c==s.getPackedColor()?c.toString():"alias";'
    for sig,edit in [(f'<init>({SPRITE})','var b=new PolygonSprite(s); '), (f'set({SPRITE})','var b=new PolygonSprite(shape); b.set(s); ')]:
        for expr in ('getVertices()[2]', 'getVertices()[10]', 'getColor().toString()', 'getRegion()==shape', 'getOriginX()', 'getScaleX()'):
            yield sig, START+MOVE+'s.setColor(0.5f,1,0,1); '+edit+'s.setX(40); s.setColor(0,0,0,1); return b.'+expr+';'
    for data in ('points','new float[]{0,0,8,0,0,4}'):
        setup=START+MOVE+f'var prev=s.getVertices(); r.flip(true,true); var next=new PolygonRegion(r,{data},triangles); s.setRegion(next); '
        for expr in ('prev==s.getVertices()', 's.getVertices().length', 's.getVertices()[3]', 's.getRegion()==next', 's.getWidth()'):
            yield f'setRegion({POLYGON})', setup+'return '+expr+';'


def fixtures():
    yield from region()
    for group in (transform,copying):
        for method,body in group():
            yield SPRITE,method,body


def type_checks():
    yield POLYGON,'@type','polygonRegionIdentity()'
    yield SPRITE,'@type','polygonSpriteIdentity()'


def cases():
    yield from type_checks()
    for i,(owner,method,_) in enumerate(fixtures()):
        yield owner,method,f'polygonSpriteCase{i}()'


def helpers(language):
    for owner,_,expr in type_checks():
        name=owner.split('.')[-1]
        item,other,action=(('s','shape','alias.translate(4,2); return s.getX();') if owner==SPRITE else
                           ('shape','s','alias.getVertices()[0]=8; return points[0];'))
        if language=='java':
            yield (f'static Object {expr} {{var trace=new TextureTrace(); trace.prepare(); {START}'
                   f'Object item={item}; Object other={other}; if(!(item instanceof {name}) || other instanceof {name}) return -1; '
                   f'{name} alias=({name})item; {action}}}\n')
        else:
            setup=re.sub(r'new (?:float|short)\[\]\{([^}]+)\}',r'[\1]',START.replace('var ','const '))
            yield (f'function {expr} {{const trace=new TextureTrace(); trace.prepare(); {setup}'
                   f'const item:unknown={item}; if(!ClassReflection.isInstance({name},item) || ClassReflection.isInstance({name},{other})) return -1; '
                   f'const alias=item as {name}; {action}}}\n')
    for i,(_,_,body) in enumerate(fixtures()):
        if language=='java':
            yield f'static Object polygonSpriteCase{i}() {{ var trace=new TextureTrace(); trace.prepare(); {body} }}\n'
        else:
            body=re.sub(r'(?<=\d)f\b','',body).replace('var ','const ')
            body=re.sub(r'new (?:float|short)\[\]\{([^}]+)\}',r'[\1]',body)
            yield f'function polygonSpriteCase{i}() {{ const trace=new TextureTrace(); trace.prepare(); {body} }}\n'
