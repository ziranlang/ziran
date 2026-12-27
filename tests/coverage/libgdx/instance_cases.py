"""Model instance selection, transform merging, keyframe ownership and rendering inputs."""

GDX = 'com.badlogic.gdx.'
G = GDX+'graphics.g3d.'
OWNER = G+'ModelInstance'
MODEL, NODE, PART, ANIM = G+'Model',G+'model.Node',G+'model.NodePart',G+'model.Animation'
MATRIX, V3, BOX = [GDX+'math.'+n for n in ('Matrix4','Vector3','collision.BoundingBox')]
ARR, S = GDX+'utils.Array', 'java.lang.String'
IMPORTS = [(n,'records.c') for n in (OWNER,MODEL,NODE,PART,ANIM,G+'model.NodeAnimation',G+'model.NodeKeyframe',G+'model.MeshPart',G+'Material',G+'Renderable')]
IMPORTS += [(ARR,'collections.c'),(BOX,'vector3.c'),(V3,'vector3.c'),(MATRIX,'math.c')]
ROOT = ('var m = new Model(); var a = new Node(); a.id = "Root"; a.translation.set(3,4,5); '
        'var b = new Node(); b.id = "Leaf"; b.translation.set(7,8,9); a.addChild(b); m.nodes.add(a); '
        'var c = new Node(); c.id = "Other"; m.nodes.add(c); m.calculateTransforms(); ')
MAKE = ROOT+'var i = new ModelInstance(m); '
TRACK = ('var anim = new Animation(); anim.id = "Run"; anim.duration = 2; var t = new NodeAnimation(); t.node = b; '
         't.translation = new Array<>(); var frames = t.translation; frames.add(new NodeKeyframe<Vector3>(1,new Vector3(2,3,4))); '
         'anim.nodeAnimations.add(t); m.animations.add(anim); ')
DRAW = ('var part = new NodePart(new MeshPart("hull",null,1,3,4),new Material("Copper")); '
        'a.parts.add(part); b.parts.add(part); var i = new ModelInstance(m,2,3,4); ')


def constructors():
    matrix = 'new Matrix4().setTranslation(1,2,3)'
    yield MODEL,'m',''
    yield MODEL+','+MATRIX, 'm,'+matrix,''
    yield MODEL+','+V3,'m,new Vector3(4,5,6)',''
    yield MODEL+',float,float,float','m,5,6,7',''
    for typed in (True,False):
        types = MODEL+','+(MATRIX+',' if typed else '')
        prefix = 'm,'+(matrix+',' if typed else '')
        yield types+S+'[]',prefix+'new String[]{"Other"}',''
        ids = 'var ids = new Array<String>(); ids.add("Root"); '
        yield types+ARR,prefix+'ids',ids
        if typed:
            yield types+ARR+',boolean',prefix+'ids,false',ids
        for name,flags in [('Root','true'), ('Leaf','true,true'), ('Leaf','true,false,true'), ('Leaf','true,true,false')]:
            yield types+S+',boolean'*(flags.count(',')+1), prefix+f'"{name}",{flags}', ''
        if typed:
            yield types+S+',boolean,boolean,boolean,boolean', prefix+'"Leaf",true,true,true,false',''
    for sig, args in [('', ''), (','+MATRIX,','+matrix), (','+MATRIX+',boolean',','+matrix+',false')]:
        yield OWNER+sig,'original'+args,'var original = new ModelInstance(m,5,6,7); '


def fixtures():
    for sig, args, extra in constructors():
        setup = ROOT+extra+f'var i = new ModelInstance({args}); '
        for expr in ('i.nodes.size','i.nodes.first().id','i.nodes.first().translation.x','i.nodes.first().globalTransform.val[12]',
                     'i.model == m ? 1 : 0','i.transform == null ? -1 : i.transform.val[12]'):
            yield OWNER, f'<init>({sig})', setup+'return '+expr+';'
    for field, expr in [('model','i.model == m ? 1 : 0'),('nodes','i.nodes.first() == a ? 1 : 0'), ('animations','i.animations.size'),
                        ('userData','i.userData == null ? 1 : 0'), ('transform','i.transform == null ? -1 : i.transform.val[0]')]:
        yield OWNER, field, MAKE+'return '+expr+';'
    for expr in ('i.materials.size', 'i.materials.first() == part.material ? 1 : 0', 'i.nodes.first().parts.first().material == i.materials.first() ? 1 : 0'):
        yield OWNER, 'materials', ROOT+DRAW+'return '+expr+';'
    for expr in ('j.transform == i.transform ? 1 : 0', 'j.nodes.first() == i.nodes.first() ? 1 : 0', 'j.materials.first() == i.materials.first() ? 1 : 0', 'j.userData == null ? 1 : 0'):
        yield OWNER, 'copy()', ROOT+DRAW+'i.userData = "owner"; var j = i.copy(); return '+expr+';'
    for field, init, name in [('Animation', ROOT+TRACK+'var i = new ModelInstance(m); ','Run'),('Material',ROOT+DRAW,'Copper')]:
        for types, flags in [('', ''),(',boolean',',true'),(',boolean',',false')]:
            for key in (name,name.lower(),'missing'):
                yield OWNER, f'get{field}({S}{types})', init+f'return i.get{field}("{key}"{flags}) == null ? 0 : 1;'
    for types, flags in [('', ''),(',boolean',',false'),(',boolean',',true'),(',boolean,boolean',',true,true')]:
        for key in ('Root','Leaf','leaf'):
            yield OWNER, f'getNode({S}{types})', MAKE+f'return i.getNode("{key}"{flags}) == null ? 0 : 1;'
    for method, sig, source in [('copyAnimation',ANIM,'anim'), ('copyAnimations','java.lang.Iterable','m.animations')]:
        for types,flags in [('', ''),(',boolean',',true'),(',boolean',',false')]:
            setup = MAKE+TRACK+f'i.{method}({source}{flags}); var item = i.animations.first().nodeAnimations.first(); '
            for expr in ('item.node == b ? 1 : 0', 'item.node == i.getNode("Leaf") ? 1 : 0', 'item.translation == frames ? 1 : 0',
                         'item.translation == null ? -1 : item.translation.first() == frames.first() ? 1 : 0',
                         'item.translation == null ? -1 : item.translation.first().value == frames.first().value ? 1 : 0'):
                yield OWNER, f'{method}({sig}{types})', setup+'return '+expr+';'
    yield OWNER, 'defaultShareKeyframes', 'return ModelInstance.defaultShareKeyframes ? 1 : 0;'
    yield OWNER, 'defaultShareKeyframes', ROOT+TRACK+'ModelInstance.defaultShareKeyframes = false; var i = new ModelInstance(m); ModelInstance.defaultShareKeyframes = true; return i.animations.first().nodeAnimations.first().translation == frames ? 1 : 0;'
    for types,args in [('', ''),(','+NODE,',node'),(','+NODE+','+PART,',node,node.parts.first()')]:
        setup = ROOT+DRAW+'i.userData = "payload"; var node = i.nodes.first().getChild(0); var r = new Renderable(); '+f'var out = i.getRenderable(r{args}); '
        for expr in ('out == r ? 1 : 0','out.worldTransform.val[12]','out.material == i.materials.first() ? 1 : 0','out.meshPart.size','out.userData'):
            yield OWNER, 'getRenderable('+G+'Renderable'+types+')', setup+'return '+expr+';'
    for method in ('calculateBoundingBox','extendBoundingBox'):
        yield OWNER, method+'('+BOX+')', MAKE+f'var bounds = new BoundingBox(); i.{method}(bounds); return bounds.isValid() ? 1 : 0;'
    yield OWNER, 'calculateTransforms()', MAKE+'i.nodes.first().translation.x = 21; i.calculateTransforms(); return i.nodes.first().getChild(0).globalTransform.val[12];'


def cases():
    for i, (owner, sig, _) in enumerate(fixtures()):
        yield owner, sig, f'instanceCase{i}()'


def helpers(language):
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object instanceCase{i}() {{ {body} }}\n'
        else:
            body = body.replace('new Array<','new GdxArray<').replace('<String>','<string>').replace('var ', 'const ')
            body = body.replace('new GdxArray<>()', 'new GdxArray<NodeKeyframe<Vector3>>()')
            if 'new String[]' in body:
                body = 'const selected: string[] = ["Other"]; ' + body.replace('new String[]{"Other"}', 'selected')
            yield f'function instanceCase{i}() {{ {body} }}\n'
