"""Sorted attribute collections, material copies and environment light dispatch."""
import re

G = 'com.badlogic.gdx.graphics.g3d.'
ONE, SET, MAT, ENV = [G+n for n in ('Attribute','Attributes','Material','Environment')]
BASE = G+'environment.BaseLight'
ARR = 'com.badlogic.gdx.utils.Array'
LIGHTS = ('DirectionalLight','PointLight','SpotLight')
IMPORTS = [(k,'records.c') for k in (ONE,SET,MAT,ENV,BASE,G+'attributes.ColorAttribute',G+'attributes.FloatAttribute',G+'attributes.IntAttribute')]
IMPORTS += [(G+'environment.'+n,'vector3.c') for n in LIGHTS]+[(ARR,'collections.c')]
VALUES = ('IntAttribute.createCullFace(13)', 'FloatAttribute.createShininess(0.5f)',
          'ColorAttribute.createFog(null)', 'FloatAttribute.createAlphaTest(0.25f)')
NEW = 'var a = new Attributes(); '
FILL = NEW+'a.set('+','.join(VALUES)+'); '
ARRAY = 'var values = new Array<Attribute>(); values.add('+','.join(VALUES[:3])+'); '
ITEMS = 'new Attribute[]{'+','.join('asAttribute('+v+')' for v in VALUES)+'}'


def fixtures():
    for expr in ('a.size()', 'a.getMask()', 'a.iterator().hasNext() ? 1 : 0'):
        yield SET, '<init>()', NEW+'return '+expr+';'
    for n in range(1,5):
        sig = 'set('+','.join([ONE]*n)+')'
        setup = NEW+'a.set('+','.join(VALUES[:n])+'); '
        for expr in ('a.size()', 'a.getMask()', 'a.iterator().next().toString()'):
            yield SET, sig, setup+'return '+expr+';'
    for sig, expr, pre in [(ONE+'[]',ITEMS,''), ('java.lang.Iterable','values',ARRAY)]:
        for result in ('a.size()', 'a.attributesHash()'):
            yield SET, f'set({sig})', NEW+pre+f'a.set({expr}); return {result};'
    replace = FILL+'var next = IntAttribute.createCullFace(17); a.set(next); '
    yield SET, 'set('+ONE+')', replace+'return a.get(IntAttribute.CullFace) == next ? 1 : 0;'
    yield SET, 'size()', replace+'return a.size();'
    yield SET, 'getMask()', replace+'return a.getMask();'
    yield SET, 'compare('+ONE+','+ONE+')', NEW+f'return a.compare({VALUES[0]},{VALUES[2]});'
    for mask in ('0','IntAttribute.CullFace','FloatAttribute.Shininess | IntAttribute.CullFace',
                 'ColorAttribute.Ambient','ColorAttribute.Ambient | ColorAttribute.Fog','a.getMask()'):
        yield SET, 'has(long)', FILL+f'return a.has({mask}) ? 1 : 0;'
        yield SET, 'get(long)', FILL+f'var item = a.get({mask}); return item == null ? "missing" : item.toString();'
        out = FILL+f'var out = new Array<Attribute>(); out.add({VALUES[1]}); var result = a.get(out,{mask}); '
        for expr in ('result == out ? 1 : 0','out.size','out.peek().toString()'):
            yield SET, 'get('+ARR+',long)', out+'return '+expr+';'
        for expr in ('a.size()', 'a.getMask()', 'a.attributesHash()'):
            yield SET, 'remove(long)', FILL+f'a.remove({mask}); return {expr};'
    yield SET, 'get(java.lang.Class,long)', replace+'return a.get(IntAttribute.class,IntAttribute.CullFace) == next ? 1 : 0;'
    yield SET, 'get(java.lang.Class,long)', FILL+'return a.get(ColorAttribute.class,ColorAttribute.Specular) == null ? 1 : 0;'
    for n in range(4):
        yield SET, 'iterator()', FILL+'var it = a.iterator(); '+'it.next(); '*n+'return it.next().toString();'
        yield SET, 'sort()', FILL+'a.sort(); var it = a.iterator(); '+'it.next(); '*n+'return it.next().toString();'
    for expr in ('a.size()', 'a.getMask()', 'a.iterator().hasNext() ? 1 : 0'):
        yield SET, 'clear()', FILL+'a.clear(); return '+expr+';'
    for edit in ('', 'b.clear(); ', 'b.remove(FloatAttribute.Shininess); ', 'b.set(IntAttribute.createCullFace(17)); '):
        pair = FILL+'var b = new Attributes(); b.set(a); '+edit
        for sig, expr in [('same('+SET+')','a.same(b)'), ('same('+SET+',boolean)','a.same(b,true)'), ('equals(java.lang.Object)','a.equals(b)')]:
            yield SET, sig, pair+f'return {expr} ? 1 : 0;'
        for sig, expr in [('attributesHash()','b.attributesHash()'),('hashCode()','b.hashCode()'),('compareTo('+SET+')','a.compareTo(b)')]:
            yield SET, sig, pair+f'return {expr};'
    for named in (True, False):
        prefix = '"glass",' if named else ''
        types = 'java.lang.String,' if named else ''
        for sig, arg, pre in [('', '', ''), (ONE+'[]',ITEMS,''), (ARR,'values',ARRAY), (MAT,'original',f'var original = new Material("brick",{ITEMS}); ')]:
            constructor = 'new Material('+ (prefix+arg).rstrip(',') +')'
            setup = pre+'var a = '+constructor+'; '
            for expr in ('a.id','a.size()','a.attributesHash()'):
                yield MAT, '<init>('+ (types+sig).rstrip(',') +')', setup+f'return {expr};'
    make = f'var v = {VALUES[0]}; var a = new Material("steel",v); '
    yield MAT, 'id', make+'a.id = "wood"; return a.id;'
    yield MAT, 'copy()', make+'var b = a.copy(); v.value = 18; return b.hashCode();'
    yield MAT, 'copy()', make+'var b = a.copy(); return b.get(v.type) == v ? 1 : 0;'
    for edit in ('', 'b.id = "glass";', 'v.value = 27;'):
        pair = make+'var b = a.copy(); '+edit+' '
        yield MAT, 'hashCode()', pair+'return b.hashCode();'
        yield MAT, 'equals(java.lang.Object)', pair+'return a.equals(b) ? 1 : 0;'
    new = 'var env = new Environment(); '
    yield ENV, '<init>()', new+'return env.size();'
    yield ENV, 'shadowMap', new+'return env.shadowMap == null ? 1 : 0;'
    for name in LIGHTS:
        for abstract in (False,True):
            sig = BASE if abstract else G+'environment.'+name
            init = new+('BaseLight' if abstract else 'var')+f' light = new {name}(); '
            yield ENV, f'add({sig})', init+'return env.add(light) == env ? 1 : 0;'
            yield ENV, f'add({sig})', init+'env.add(light); return env.getMask();'
            yield ENV, f'remove({sig})', init+'env.add(light); env.remove(light); return env.size();'
            yield ENV, f'remove({sig})', init+'env.add(light); env.add(light); env.remove(light); return env.size();'
    lights = ','.join('asBaseLight(new '+n+'())' for n in LIGHTS)
    for sig,pre in [(BASE+'[]','var all = new BaseLight[]{'+lights+'}; '), (ARR, 'var all = new Array<BaseLight>(); all.add('+lights+'); ')]:
        for expr in ('env.size()', 'env.getMask()'):
            yield ENV, f'add({sig})', new+pre+'env.add(all); return '+expr+';'
            yield ENV, f'remove({sig})', new+pre+'env.add(all); env.remove(all); return '+expr+';'


def cases():
    for i, (owner, sig, _) in enumerate(fixtures()):
        yield owner, sig, f'bundleCase{i}()'


def helpers(language):
    for cls in ('Attribute', 'BaseLight'):
        if language == 'java':
            yield f'static {cls} as{cls}({cls} item) {{ return item; }}\n'
        else:
            yield f'function as{cls}(item:{cls}):{cls} {{ return item; }}\n'
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object bundleCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'(?<=\d)f\b', '', body).replace('var ', 'const ').replace('.class,', ',')
            body = re.sub(r'new (?:Attribute|BaseLight)\[\]\{([^}]*)\}', r'[\1]', body)
            body = body.replace('new Array<','new GdxArray<').replace('BaseLight light = ', 'const light: BaseLight = ')
            yield f'function bundleCase{i}() {{ {body} }}\n'
