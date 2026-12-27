"""Live Decal geometry, vertex invalidation, material identity and packing."""
import re

GRAPHICS = 'com.badlogic.gdx.graphics.'
OWNER = GRAPHICS + 'g3d.decals.Decal'
MAT = OWNER + 'Material'
REGION = GRAPHICS + 'g2d.TextureRegion'
COLOR = GRAPHICS + 'Color'
QUAT = 'com.badlogic.gdx.math.Quaternion'
IMPORTS = [(owner, 'contracts.c') for owner in (OWNER, MAT, REGION)] + [
    (COLOR, 'color.c'), (QUAT, 'math.c'), ('com.badlogic.gdx.math.Vector2', 'gdx.c'),
    ('com.badlogic.gdx.math.Vector3', 'vector3.c')]
NEW = 'var d=new Decal(); '
START = NEW + 'd.setDimensions(8,5); d.setPosition(3,-4,7); d.setScale(0.5f,2); '
TRANSFORM = START + 'd.transformationOffset=new Vector2(1,-2); d.setRotation(22,-13,47); '
CORNERS = [i * 6 + j for i in range(4) for j in range(3)]
REG = 'var r=new TextureRegion(); '
UV = REG + ''.join(f'try {{ r.set{axis}({value}f); }} catch (Exception e) {{}} '
                   for axis, value in zip(('U','V','U2','V2'), (0.75,0.125,0.25,0.875)))


def geometry():
    for key in ('Width', 'Height', 'X', 'Y', 'Z', 'ScaleX', 'ScaleY'):
        yield '<init>()', NEW + f'return d.get{key}();'
        yield f'get{key}()', START + f'return d.get{key}();'
        yield f'set{key}(float)', START + f'd.set{key}(-9.5f); return d.get{key}();'
        axis = 1 if key in ('Y','ScaleY','Height') else 2 if key=='Z' else 0
        yield f'set{key}(float)', START + f'd.getVertices(); d.set{key}(-9.5f); return d.getVertices()[{axis}];'
    for axis in 'XYZ':
        yield f'translate{axis}(float)', START + f'var p=d.getPosition(); d.translate{axis}(-1.5f); return p.{axis.lower()};'
    for key, args, types in [('setScale','-1.5f','float'), ('setScale','-2,3','float,float'),
                             ('setDimensions','11,-4','float,float'), ('setPosition','7,8,-3','float,float,float'),
                             ('translate','5,4,3','float,float,float'), ('translate','new Vector3(2,4,6)','Vector3'),
                             ('setPosition','new Vector3(2,4,6)','Vector3')]:
        for i in (0,1,2,18,19,20):
            yield f'{key}({types})', TRANSFORM + f'var v=d.getVertices(); d.{key}({args}); return v==d.getVertices() ? v[{i}] : -999;'
    yield 'getPosition()', START + 'var p=d.getPosition(); p.y=32; return d.getY();'
    yield 'value', NEW + 'return d.value;'
    yield 'value', NEW + 'd.value=-52; d.setScale(9); return d.value;'
    yield 'transformationOffset', NEW + 'return d.transformationOffset==null;'
    for i in CORNERS:
        yield 'transformationOffset', TRANSFORM + f'return d.getVertices()[{i}];'
    yield 'getVertices()', NEW + 'return d.getVertices().length;'
    for edit in ('d.getPosition().x=89;', 'd.getRotation().idt();', 'd.setBlending(3,4);',
                 'd.setColor(0,1,0,1);', 'd.translateX(0);', 'd.setDimensions(8,5);'):
        yield 'getVertices()', TRANSFORM + f'var v=d.getVertices(); v[0]=123; {edit} return d.getVertices()[0];'


def rotations():
    rotations = [('setRotation','17,-23,41','float,float,float'),
                 ('setRotation','new Quaternion(0.25f,-0.5f,1,2)',QUAT),
                 ('setRotation','new Vector3(1,0,0),new Vector3(0,1,0)','Vector3,Vector3'),
                 ('lookAt','new Vector3(-2,3,9),new Vector3(0,1,0)','Vector3,Vector3')]
    rotations += [(op+axis, '-67.5f', 'float') for op in ('setRotation','rotate') for axis in 'XYZ']
    for key, args, types in rotations:
        edit = TRANSFORM + f'var q=d.getRotation(); d.getVertices(); d.{key}({args}); '
        for component in 'xyzw':
            yield f'{key}({types})', edit + f'return q.{component};'
        for i in (0,1,2,18,19,20):
            yield 'getVertices()', edit + f'return d.getVertices()[{i}];'
    yield 'getRotation()', TRANSFORM + 'var q=d.getRotation(); d.rotateZ(37); return q==d.getRotation();'
    yield f'setRotation({QUAT})', NEW + 'var q=new Quaternion(1,2,3,4); d.setRotation(q); q.idt(); return d.getRotation().w;'


def colors():
    for sig, op in [('setColor(float,float,float,float)', 'd.setColor(0.5f,1.25f,0.25f,1);'),
                    (f'setColor({COLOR})', 'd.setColor(c); c.set(0,0,0,0);'),
                    ('setPackedColor(float)', 'd.setPackedColor(c.toFloatBits());')]:
        start = START + 'var c=new Color(0.2f,0.7f,0.6f,1); var tint=d.getColor(); ' + op
        yield sig, start + 'return tint.toString();'
        yield 'getColor()', start + 'return tint==d.getColor() && tint!=c;'
        for i in (3,9,15,21):
            yield sig, start + f'd.rotateZ(18); return d.getVertices()[{i}];'


def regions():
    yield f'<init>({MAT})', 'var m=new DecalMaterial(); var d=new Decal(m); return d.getMaterial()==m;'
    yield 'getMaterial()', NEW + 'return d.getMaterial()!=new Decal().getMaterial();'
    yield 'getTextureRegion()', NEW + 'return d.getTextureRegion()==null;'
    yield f'setMaterial({MAT})', NEW + 'var m=new DecalMaterial(); d.setMaterial(m); d.setBlending(7,8); return m.getSrcBlendFactor();'
    yield 'setBlending(int,int)', NEW + 'var m=d.getMaterial(); d.setBlending(-1,12); return m.isOpaque() && m.getDstBlendFactor()==12;'
    for i in (4,5,10,11,16,17,22,23):
        start = UV + START + 'd.setTextureRegion(r); r.flip(true,true); '
        yield f'setTextureRegion({REGION})', start + f'return d.getVertices()[{i}];'
        yield f'setMaterial({MAT})', start + f'd.setMaterial(new DecalMaterial()); return d.getVertices()[{i}];'
    for types,args in [(REGION,'r'),(REGION+',boolean','r,true'),(REGION+',boolean','r,false'),
                       (f'float,float,{REGION}','11,7,r'),(f'float,float,{REGION},boolean','11,7,r,true'),
                       (f'float,float,{REGION},int,int','6,9,r,14,15'),
                       (f'float,float,{REGION},int,int,{MAT}','-4,8,r,13,5,m')]:
        start = UV + f'var m=new DecalMaterial(); var d=Decal.newDecal({args}); '
        for expr in ('getWidth()', 'getHeight()', 'getTextureRegion()==r', 'getMaterial()==m',
                     'getMaterial().getSrcBlendFactor()', 'getMaterial().getDstBlendFactor()',
                     'getColor().toString()', 'getVertices()[3]', 'getVertices()[23]'):
            yield f'newDecal({types})', start + f'return d.{expr};'


def materials():
    for getter in ('getSrcBlendFactor()', 'getDstBlendFactor()', 'isOpaque()'):
        yield '<init>()', f'return new DecalMaterial().{getter};'
        for src,dst in [(-1,0), (1,-1), (770,771)]:
            yield getter, NEW + f'var m=d.getMaterial(); d.setBlending({src},{dst}); return m.{getter};'
    for src,dst in [(-1,-1), (770,771), (28,771), (770,28), (-42000,-8000)]:
        start = REG + f'var m=Decal.newDecal(4,3,r,{src},{dst}).getMaterial(); '
        yield 'hashCode()', start + 'return m.hashCode();'
        yield 'equals(java.lang.Object)', start + 'var b=Decal.newDecal(new TextureRegion(),true); return m.equals(b.getMaterial());'
    for arg in ('null','new Decal()','new DecalMaterial()'):
        yield 'equals(java.lang.Object)', NEW + f'try {{ return d.getMaterial().equals({arg}); }} catch (Exception e) {{ return "error"; }}'


def fixtures():
    for group in (geometry, rotations, colors, regions, materials):
        for method, body in group():
            yield MAT if group is materials else OWNER, method, body


def cases():
    for i,(owner,method,_) in enumerate(fixtures()):
        yield owner,method,f'decalCase{i}()'


def helpers(language):
    for i,(_,_,body) in enumerate(fixtures()):
        if language=='java':
            yield f'static Object decalCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'(?<=\d)f\b','',body).replace('var ','const ').replace('catch (Exception e)','catch (e)')
            yield f'function decalCase{i}() {{ {body} }}\n'
