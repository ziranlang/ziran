"""Model node hierarchy, transforms, lookup and disposable identity."""
import re

GDX = 'com.badlogic.gdx.'
G = GDX+'graphics.g3d.'
NODE, MODEL = G+'model.Node', G+'Model'
ARR, DISP, BOX = GDX+'utils.Array', GDX+'utils.Disposable', GDX+'math.collision.BoundingBox'
S = 'java.lang.String'
IMPORTS = [(n,'records.c') for n in (NODE,MODEL,DISP,G+'Material',G+'model.Animation',G+'model.MeshPart',G+'model.NodePart')]
IMPORTS += [(ARR,'collections.c'),(GDX+'utils.ArrayMap','collections.c'),(BOX,'vector3.c'),(GDX+'math.Matrix4','math.c')]
NEW = 'var a = new Node(); '
PAIR = NEW+'var b = new Node(); a.id = "root"; b.id = "Stem"; a.addChild(b); '
TREE = PAIR+'var leaf = new Node(); leaf.id = "Leaf"; b.addChild(leaf); '
MOVE = TREE+'a.translation.set(1,2,3); a.scale.set(2,3,4); b.translation.set(4,5,6); leaf.translation.set(3,2,1); '
START = 'var model = new Model(); '


def fixtures():
    for field in ('id','inheritTransform ? 1 : 0','isAnimated ? 1 : 0','parts.size','translation.x','rotation.w','scale.z','localTransform.val[0]','globalTransform.val[15]'):
        yield NODE, '<init>()', NEW+f'return a.{field};'
        yield NODE, re.split('[. ]',field)[0], NEW+f'return a.{field};'
    for sig, expr in [('hasParent()','b.hasParent() ? 1 : 0'),('getParent()','leaf.getParent() == b ? 1 : 0'),
                      ('hasChildren()', 'leaf.hasChildren() ? 1 : 0'),('getChildCount()', 'a.getChildCount()'),
                      ('getChild(int)','a.getChild(0) == b ? 1 : 0'),('getChildren()','b.getChildren().iterator().next() == leaf ? 1 : 0')]:
        yield NODE, sig, TREE+'return '+expr+';'
    for test in ('a.getChildCount()','b.getChildCount()','leaf.getParent() == a ? 1 : 0'):
        yield NODE, 'attachTo('+NODE+')', TREE+'leaf.attachTo(a); return '+test+';'
    for test in ('a.hasChildren() ? 1 : 0','b.hasParent() ? 1 : 0','b.getChildCount()'):
        yield NODE, 'detach()', TREE+'b.detach(); b.detach(); return '+test+';'
    for child in ('b','leaf','a'):
        yield NODE, 'removeChild('+NODE+')', TREE+f'return a.removeChild({child}) ? 1 : 0;'
    for parent, child in [('a','leaf'), ('b','b'), ('leaf','a')]:
        yield NODE, 'addChild('+NODE+')', TREE+f'try {{ return {parent}.addChild({child}); }} catch (Exception ex) {{ return -1; }}'
    for index in (-2,0,1,7):
        for expr in ('result', 'a.getChild(0).id', 'b.getChildCount()'):
            yield NODE, 'insertChild(int,'+NODE+')', TREE+f'var result = a.insertChild({index},leaf); return {expr};'
        items = TREE+'var values = new Array<Node>(); values.add(new Node()); values.add(leaf); '
        for expr in ('result','a.getChildCount()','a.getChild(1) == leaf ? 1 : 0'):
            yield NODE, 'insertChildren(int,java.lang.Iterable)', items+f'var result = a.insertChildren({index},values); return {expr};'
    yield NODE, 'addChildren(java.lang.Iterable)', items+'return a.addChildren(values);'
    yield NODE, 'addChildren(java.lang.Iterable)', items+'a.addChildren(values); return a.getChild(2) == leaf ? 1 : 0;'
    for key in ('"Leaf",true,false','"leaf",true,true','"leaf",true,false','"Leaf",false,true','"Stem",false,false'):
        sig = S+',boolean,boolean)'
        yield NODE, 'getChild('+sig, TREE+f'var hit = a.getChild({key}); return hit == null ? "none" : hit.id;'
        yield NODE, 'getNode('+ARR+','+sig, TREE+'var roots = new Array<Node>(); roots.add(a); '+f'var hit = Node.getNode(roots,{key}); return hit == null ? "none" : hit.id;'
    for flag in ('true','false'):
        for index in (0,5,10,12,13,14):
            yield NODE, 'calculateLocalTransform()', MOVE+f'a.isAnimated = {flag}; return a.calculateLocalTransform().val[{index}];'
            yield NODE, 'calculateWorldTransform()', MOVE+f'a.calculateTransforms(false); b.inheritTransform = {flag}; b.calculateLocalTransform(); return b.calculateWorldTransform().val[{index}];'
            yield NODE, 'calculateTransforms(boolean)', MOVE+f'a.calculateTransforms({flag}); return leaf.globalTransform.val[{index}];'
    clone = MOVE+'a.calculateTransforms(true); var part = new NodePart(new MeshPart(),new Material("wax")); a.parts.add(part); var copy = a.copy(); a.translation.x = 91; b.id = "other"; '
    for expr in ('copy.translation.x','copy.getChild(0).id','copy.getChild(0).getParent() == copy ? 1 : 0','copy.getChild(0).getChild(0).globalTransform.val[12]',
                 'copy.parts.get(0) == part ? 1 : 0','copy.parts.get(0).material == part.material ? 1 : 0'):
        yield NODE, 'copy()', clone+'return '+expr+';'
    bone = MOVE+'var p = new NodePart(new MeshPart(),new Material("stem")); var map = new ArrayMap<Node,Matrix4>(); map.keys = new Node[2]; map.values = new Matrix4[2]; map.put(leaf,new Matrix4().setTranslation(1,2,3)); p.invBoneBindTransforms = map; var bones = new Matrix4[]{new Matrix4()}; p.bones = bones; b.parts.add(p); '
    for i in (12,13,14):
        for flag in ('true','false'):
            yield NODE, 'calculateBoneTransforms(boolean)', bone+f'a.calculateTransforms(true); a.calculateBoneTransforms({flag}); return bones[0].val[{i}];'
        yield MODEL, 'calculateTransforms()', START+bone+f'model.nodes.add(a); model.calculateTransforms(); return bones[0].val[{i}];'
    for method in ('calculateBoundingBox','extendBoundingBox'):
        empty = TREE+'var part = new NodePart(); part.enabled = false; leaf.parts.add(part); var bounds = new BoundingBox(); '
        for sig, args in [('', ''), (',boolean',',false'), (',boolean',',true')]:
            yield NODE, method+'('+BOX+sig+')', empty+f'a.{method}(bounds{args}); return bounds.isValid() ? 1 : 0;'
        yield MODEL, method+'('+BOX+')', START+empty+f'model.nodes.add(a); model.{method}(bounds); return bounds.isValid() ? 1 : 0;'
    for field in ('nodes','meshes','meshParts','animations','materials'):
        yield MODEL, '<init>()', START+f'return model.{field}.size;'
        value = dict(nodes='new Node()',meshes='null',meshParts='new MeshPart()',animations='new Animation()',materials='new Material("test")')[field]
        yield MODEL, field, START+f'model.{field}.add({value}); return model.{field}.size;'
    for item,setup in [('Animation','var obj = new Animation(); obj.id = "Run"; '),('Material','var obj = new Material("Run"); ')]:
        for sig, flag in [('',''),(',boolean',',false'),(',boolean',',true')]:
            for name in ('Run','RUN','none'):
                yield MODEL, f'get{item}({S}{sig})', START+setup+f'model.{item.lower()}s.add(obj); return model.get{item}("{name}"{flag}) == obj ? 1 : 0;'
    for n, flags in [(0,''),(1,',false'),(1,',true'),(2,',true,true'),(2,',true,false')]:
        for name in ('Leaf','leaf','Stem'):
            yield MODEL, 'getNode('+S+',boolean'*n+')', START+TREE+f'model.nodes.add(a); var hit = model.getNode("{name}"{flags}); return hit == null ? "none" : hit.id;'
    managed = START+'var item = new ModelResource(); model.manageDisposable(item); model.manageDisposable(item); '
    yield MODEL, 'manageDisposable('+DISP+')', managed+'model.dispose(); return item.calls;'
    yield MODEL, 'getManagedDisposables()', managed+'return model.getManagedDisposables().iterator().next() == item ? 1 : 0;'
    yield MODEL, 'dispose()', managed+'model.dispose(); model.dispose(); return item.calls;'


def cases():
    for i, (owner, sig, _) in enumerate(fixtures()):
        yield owner, sig, f'treeCase{i}()'


def helpers(language):
    if language == 'java':
        yield 'static class ModelResource implements Disposable { int calls = 0; public void dispose() { calls++; } }\n'
    else:
        yield 'class ModelResource { calls = 0; dispose() { this.calls++; } }\n'
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object treeCase{i}() {{ {body} }}\n'
        else:
            body = body.replace('new Array<','new GdxArray<').replace('new Node[2]', 'new Array<Node>(2)').replace('new Matrix4[2]', 'new Array<Matrix4>(2)')
            body = body.replace('var ', 'const ').replace('catch (Exception ex)', 'catch (ex)').replace('new Matrix4[]{new Matrix4()}', '[new Matrix4()]')
            yield f'function treeCase{i}() {{ {body} }}\n'
