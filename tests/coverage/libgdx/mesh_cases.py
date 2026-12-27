"""CPU-side mesh metadata, vertex interpolation and render input ownership."""
import re

GDX = 'com.badlogic.gdx.'
G = GDX+'graphics.g3d.'
MODEL = G+'model.'
PART, NODE, ANIM, TRACK, KEY = [MODEL+n for n in ('MeshPart','NodePart','Animation','NodeAnimation','NodeKeyframe')]
DRAW = G+'Renderable'
INFO = G+'utils.MeshPartBuilder$VertexInfo'
V3, V2, COLOR = GDX+'math.Vector3', GDX+'math.Vector2', GDX+'graphics.Color'
IMPORTS = [(n.replace('$','.'),'records.c') for n in (PART,NODE,ANIM,TRACK,KEY,DRAW,INFO,G+'Material',G+'Environment')]
IMPORTS += [(V3,'vector3.c'),(V2,'gdx.c'),(COLOR,'color.c'),(GDX+'utils.Array','collections.c'),(GDX+'math.Matrix4','math.c')]
ARGS = '"hull",null,2,12,4'
PARAMS = 'java.lang.String,'+GDX+'graphics.Mesh,int,int,int'
NEW = f'var a = new MeshPart({ARGS}); '
MESH = NEW+'a.center.set(1,2,3); a.halfExtents.set(4,5,6); a.radius = 7; '


def vertices():
    base = 'var a = new VertexInfo(); '
    entries = [('Pos','position','Position',V3,'1,2,3','x y z'),('Nor','normal','Normal',V3,'3,4,5','x y z'),
               ('Col','color','Color',COLOR,'0.25f,0.5f,0.75f,1f','r g b a'),('UV','uv','UV',V2,'0.5f,0.25f','x y')]
    full = base+''.join(f'a.set{k}({args}); ' for k,_,_,_,args,_ in entries)
    sig = 'set('+','.join(e[3] for e in entries)+')'
    args = ','.join(f'new {e[3].split(".")[-1]}({e[4]})' for e in entries)
    for k,field,suffix,typ,nums,coords in entries:
        flag = 'has'+suffix
        yield INFO, flag, full+f'return a.{flag} ? 1 : 0;'
        yield INFO, '<init>()', base+f'return a.{flag} ? 1 : 0;'
        for c in coords.split():
            expr = f'a.{field}.{c}'
            yield INFO, '<init>()', base+f'return {expr};'
            yield INFO, field, full+f'return {expr};'
            yield INFO, 'reset()', full+f'a.reset(); return {expr};'
            yield INFO, sig, base+f'a.set({args}); return {expr};'
            yield INFO, 'set('+INFO+')', full+f'var b = new VertexInfo().set(a); a.reset(); return b.{field}.{c};'
            for types,values in [(typ,f'new {typ.split(".")[-1]}({nums})'),(','.join(['float']*len(coords.split())),nums)]:
                yield INFO, f'set{k}({types})', base+f'a.set{k}({values}); return {expr};'
            for setup in ('', 'b.setPos(9,8,7).setNor(5,6,7).setCol(1,0,0,1).setUV(1,0); '):
                yield INFO, 'lerp('+INFO+',float)', full+'var b = new VertexInfo(); '+setup+f'a.lerp(b,0.25f); return {expr};'
        yield INFO, 'reset()', full+f'a.reset(); return a.{flag} ? 1 : 0;'
        yield INFO, f'set{k}({typ})', full+f'a.set{k}(null); return a.{flag} ? 1 : 0;'
        yield INFO, f'set{k}({typ})', full+f'a.set{k}(null); return a.{field}.{coords[0]};'
        yield INFO, sig, full+f'a.set(null,null,null,null); return a.{flag} ? 1 : 0;'


def fixtures():
    yield from vertices()
    fields = ['id','mesh == null ? 1 : 0','offset','size','primitiveType','center.x','halfExtents.z','radius']
    for expr in fields:
        field = expr.split('.')[0].split()[0]
        yield PART, field, MESH+f'return a.{expr};'
        yield PART, '<init>()', f'var a = new MeshPart(); return a.{expr};'
        yield PART, '<init>('+PARAMS+')', NEW+f'return a.{expr};'
        yield PART, 'set('+PARAMS+')', MESH+f'a.set("other",null,7,8,1); return a.{expr};'
        for sig, make in [('<init>('+PART+')','new MeshPart(a)'), ('set('+PART+')','new MeshPart().set(a)')]:
            yield PART, sig, MESH+f'var b = {make}; a.set("new",null,0,0,1); return b.{expr};'
    for change in ('', 'b.id = "other";', 'b.offset = 1;', 'b.size = 1;', 'b.primitiveType = 1;', 'b.radius = 1;'):
        yield PART, 'equals('+PART+')', MESH+f'var b = new MeshPart(a); {change} return a.equals(b) ? 1 : 0;'
    for other in ('"mesh"','new MeshPart(a)'):
        yield PART, 'equals(java.lang.Object)', MESH+f'Object other = {other}; return a.equals(other) ? 1 : 0;'
    make = MESH+'var mat = new Material("wood"); var part = new NodePart(a,mat); '
    for field in ('meshPart','material','enabled','invBoneBindTransforms','bones'):
        expr = 'part.'+field+(' ? 1 : 0' if field=='enabled' else ' == null ? 1 : 0')
        yield NODE, '<init>()', 'var part = new NodePart(); return '+expr+';'
        yield NODE, field, make+'return '+expr+';'
    for field, value in [('meshPart','a'), ('material','mat')]:
        yield NODE, '<init>('+PART+','+G+'Material)', make+f'return part.{field} == {value} ? 1 : 0;'
    for expr in ('b.material == mat ? 1 : 0','b.enabled ? 1 : 0','b.meshPart == a ? 1 : 0','b.meshPart == null ? -1 : b.meshPart.center.x'):
        yield NODE, 'copy()', make+'part.enabled = false; var b = part.copy(); a.center.x = 18; return '+expr+';'
    for expr in ('output == b ? 1 : 0','b.material == mat ? 1 : 0','b.meshPart == a ? 1 : 0','b.meshPart.center.x','b.bones == part.bones ? 1 : 0'):
        yield NODE, 'setRenderable('+DRAW+')', make+'part.bones = new Matrix4[]{new Matrix4()}; var b = new Renderable(); var output = part.setRenderable(b); a.center.x = 19; return '+expr+';'
    render = 'var a = new Renderable(); '
    for field in ('bones','shader','environment','material','userData','meshPart','worldTransform'):
        for sig in ('<init>()',field):
            yield DRAW, sig, render+f'return a.{field} == null ? 1 : 0;'
    source = render+'a.material = new Material("iron"); a.environment = new Environment(); a.userData = "hull"; a.bones = new Matrix4[]{new Matrix4()}; a.worldTransform.setTranslation(2,3,4); a.meshPart.size = 21; var b = new Renderable(); var out = b.set(a); a.worldTransform.val[12] = 8; a.meshPart.size = 3; '
    for expr in ('out == b ? 1 : 0','b.material == a.material ? 1 : 0','a.environment == b.environment ? 1 : 0','a.bones == b.bones ? 1 : 0','b.meshPart.size','b.worldTransform.val[12]','b.userData'):
        yield DRAW, 'set('+DRAW+')', source+'return '+expr+';'
    anim = 'var a = new Animation(); '
    for expr in ('id','duration','nodeAnimations.size'):
        yield ANIM, '<init>()', anim+'return a.'+expr+';'
    yield ANIM, 'id', anim+'a.id = "walk"; return a.id;'
    yield ANIM, 'duration', anim+'a.duration = 1.25f; return a.duration;'
    yield ANIM, 'nodeAnimations', anim+'a.nodeAnimations.add(new NodeAnimation()); return a.nodeAnimations.size;'
    for field in ('node','translation','rotation','scaling'):
        for sig in ('<init>()',field):
            yield TRACK, sig, f'var a = new NodeAnimation(); return a.{field} == null ? 1 : 0;'
    key = 'var pos = new Vector3(1,2,3); var k = new NodeKeyframe<Vector3>(0.375f,pos); '
    for expr in ('k.keytime','k.value == pos ? 1 : 0'):
        yield KEY, '<init>(float,java.lang.Object)', key+'return '+expr+';'
    yield KEY, 'keytime', key+'k.keytime = 0.75f; return k.keytime;'
    yield KEY, 'value', key+'pos.x = 11; return k.value.x;'


def cases():
    for i, (owner, sig, _) in enumerate(fixtures()):
        yield owner, sig, f'meshCase{i}()'


def helpers(language):
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object meshCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'(?<=\d)f\b', '', body).replace('var ', 'const ').replace('Object other = ', 'const other: unknown = ')
            body = body.replace('new Matrix4[]{new Matrix4()}', '[new Matrix4()]')
            yield f'function meshCase{i}() {{ {body} }}\n'
