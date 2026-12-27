"""Lazy material type registration, factory overloads, copies and value ordering."""
import re

GDX = 'com.badlogic.gdx.'
BASE = GDX + 'graphics.g3d.Attribute'
PKG = GDX + 'graphics.g3d.attributes.'
COLOR = GDX + 'graphics.Color'
TYPES = {'ColorAttribute': ('Diffuse', 'Specular', 'Ambient', 'Emissive', 'Reflection', 'AmbientLight', 'Fog'),
         'FloatAttribute': ('Shininess', 'AlphaTest'), 'IntAttribute': ('CullFace',),
         'BlendingAttribute': ('Type',), 'DepthTestAttribute': ('Type',)}
IMPORTS = [(BASE, 'records.c')] + [(PKG + name, 'records.c') for name in TYPES] + [(COLOR, 'color.c')]
RGBA = '0.25f,0.5f,1f,0.75f'
SAMPLES = {
    'ColorAttribute': ['ColorAttribute.createDiffuse(' + RGBA + ')', 'ColorAttribute.createDiffuse(1f,0f,0f,1f)',
                       'ColorAttribute.createFog(null)'],
    'FloatAttribute': ['FloatAttribute.createAlphaTest(0.5f)', 'FloatAttribute.createAlphaTest(0.5000005f)',
                       'FloatAttribute.createAlphaTest(-1f)', 'FloatAttribute.createShininess(1f)'],
    'IntAttribute': ['IntAttribute.createCullFace(1029)', 'IntAttribute.createCullFace(1028)'],
    'BlendingAttribute': ['new BlendingAttribute()', 'new BlendingAttribute(false,0.25f)',
                          'new BlendingAttribute(1,2)', 'new BlendingAttribute(770,2)', 'new BlendingAttribute(0.5f)'],
    'DepthTestAttribute': ['new DepthTestAttribute()', 'new DepthTestAttribute(false)', 'new DepthTestAttribute(513)',
                           'new DepthTestAttribute(515,0.25f,1f)', 'new DepthTestAttribute(515,0f,0.75f)']}


def fixtures():
    for name, fields in TYPES.items():
        owner = PKG + name
        for field in fields:
            alias = ('Alias' if field == 'Type' else field + 'Alias')
            yield owner, alias, f'return {name}.{alias};'
            yield BASE, 'getAttributeType(java.lang.String)', f'return Attribute.getAttributeType({name}.{alias});'
        for field in fields:
            key = name + '.' + field
            alias = name + '.' + ('Alias' if field == 'Type' else field + 'Alias')
            yield owner, field, f'return {key};'
            yield BASE, 'getAttributeType(java.lang.String)', f'return Attribute.getAttributeType({alias});'
            yield BASE, 'getAttributeAlias(long)', f'return Attribute.getAttributeAlias({key});'
            if name == 'ColorAttribute':
                for sig, args in [(COLOR, f'new Color({RGBA})'), ('float,float,float,float', RGBA), (COLOR, 'null')]:
                    setup = f'var a = ColorAttribute.create{field}({args}); '
                    for expr in ('a.type', 'a.color.toIntBits()'):
                        yield owner, f'create{field}({sig})', setup + f'return {expr};'
            elif field != 'Type':
                typ, arg = ('int', '-1029') if name == 'IntAttribute' else ('float', '-0.375f')
                for expr in ('a.type', 'a.value'):
                    yield owner, f'create{field}({typ})', f'var a = {name}.create{field}({arg}); return {expr};'
                yield owner, '<init>(long)', f'return new {name}({key}).value;'
                yield owner, f'<init>(long,{typ})', f'return new {name}({key},{arg}).value;'
                yield owner, 'value', f'var a = new {name}({key}); a.value = {arg}; return a.value;'
        if name in ('ColorAttribute', 'BlendingAttribute', 'DepthTestAttribute'):
            for mask in ('0', name + '.' + fields[0], name + '.' + fields[0] + ' | 65536', '65536'):
                yield owner, 'is(long)', f'return {name}.is({mask}) ? 1 : 0;'
        sample, *others = SAMPLES[name]
        setup = f'var a = {sample}; '
        for expr in ('a.copy().equals(a)', 'a.copy() == a'):
            yield owner, 'copy()', setup + f'return {expr} ? 1 : 0;'
        for other in [sample, *others]:
            yield owner, 'compareTo(' + BASE + ')', setup + f'return a.compareTo({other});'
            yield owner, 'hashCode()', f'return {other}.hashCode();'
        abstract = f'Attribute value = {sample}; '
        for sig in ('copy()', 'hashCode()', 'type', 'toString()'):
            expr = 'copy().hashCode()' if sig == 'copy()' else sig
            yield BASE, sig, abstract + f'return value.{expr};'
        for other in ['value', 'value.copy()', 'null', '"other"', *others]:
            yield BASE, 'equals(java.lang.Object)', abstract + f'return value.equals({other}) ? 1 : 0;'
    for mask in ('0', '65536', 'ColorAttribute.Fog | ColorAttribute.Specular'):
        yield BASE, 'getAttributeAlias(long)', f'return Attribute.getAttributeAlias({mask});'
    yield BASE, 'getAttributeType(java.lang.String)', 'return Attribute.getAttributeType("missing");'
    owner = PKG + 'ColorAttribute'
    for sig, args in [('long', 'ColorAttribute.Ambient'), ('long,' + COLOR, 'ColorAttribute.Fog,new Color(' + RGBA + ')'),
                      ('long,float,float,float,float', 'ColorAttribute.Specular,' + RGBA), (owner, SAMPLES['ColorAttribute'][0])]:
        for field in ('type', 'color.r', 'color.g', 'color.b', 'color.a'):
            yield owner, f'<init>({sig})', f'return new ColorAttribute({args}).{field};'
    yield owner, 'color', 'var c = new Color(' + RGBA + '); var a = ColorAttribute.createDiffuse(c); c.r = 0; return a.color.r;'
    yield owner, 'copy()', 'var a = ColorAttribute.createDiffuse(' + RGBA + '); var b = a.copy(); a.color.r = 0; return b.hashCode();'
    for name, fields, overloads in [
        ('BlendingAttribute', ('blended','sourceFunction','destFunction','opacity'),
         [('',''), ('boolean,float','false,0.5f'), ('boolean,int,int,float','false,5,4,0.75f'),
          ('float','0.25f'), ('int,int','2,3'), ('int,int,float','4,5,0.5f'),
          (PKG+'BlendingAttribute','new BlendingAttribute(false,8,7,0.25f)')]),
        ('DepthTestAttribute', ('depthFunc','depthRangeNear','depthRangeFar','depthMask'),
         [('',''), ('boolean','false'), ('int','513'), ('int,boolean','516,false'),
          ('int,float,float','514,0.25f,0.5f'), ('int,float,float,boolean','512,0.5f,0.75f,false'),
          ('long,int,float,float,boolean','DepthTestAttribute.Type,511,0.25f,0.75f,false'),
          (PKG+'DepthTestAttribute','new DepthTestAttribute(513,0.125f,0.875f,false)')])]:
        for sig, args in overloads:
            for field in fields:
                expr = field + (' ? 1 : 0' if field in ('blended', 'depthMask') else '')
                yield PKG+name, f'<init>({sig})', f'return new {name}({args}).{expr};'
        for field in fields:
            flag = field in ('blended','depthMask')
            yield PKG+name, field, f'var a = new {name}(); a.{field} = ' + ('false' if flag else '4') + f'; return a.{field}' + (' ? 1 : 0;' if flag else ';')
    for name, sig, args in [('ColorAttribute','long','0'), ('DepthTestAttribute','long,int,float,float,boolean','0,513,0f,1f,true')]:
        yield PKG+name, f'<init>({sig})', f'try {{ new {name}({args}); return 0; }} catch (Exception ex) {{ return 1; }}'


def cases():
    for i, (owner, sig, _) in enumerate(fixtures()):
        yield owner, sig, f'materialCase{i}()'


def helpers(language):
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object materialCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'(?<=\d)f\b', '', body).replace('var ', 'const ')
            body = body.replace('Attribute value = ', 'const value: Attribute = ').replace('catch (Exception ex)', 'catch (ex)')
            yield f'function materialCase{i}() {{ {body} }}\n'
