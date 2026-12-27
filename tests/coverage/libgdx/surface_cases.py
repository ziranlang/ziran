"""Light array ownership, sampler descriptors and texture transforms."""
import re

GRAPHICS = 'com.badlogic.gdx.graphics.'
G3 = GRAPHICS + 'g3d.'
PKG = G3 + 'attributes.'
BASE = G3 + 'Attribute'
DESC = G3 + 'utils.TextureDescriptor'
REGION = GRAPHICS + 'g2d.TextureRegion'
TEX = GRAPHICS + 'Texture'
FILTER, WRAP = TEX + '$TextureFilter', TEX + '$TextureWrap'
GL = GRAPHICS + 'GLTexture'
TYPES = ','.join([GL, FILTER, FILTER, WRAP, WRAP])
VALUES = 'null,TextureFilter.Linear,TextureFilter.Nearest,TextureWrap.Repeat,TextureWrap.ClampToEdge'
LIGHTS = ('Directional', 'Point', 'Spot')
CLASSES = [n+'LightsAttribute' for n in LIGHTS] + ['TextureAttribute','CubemapAttribute']
IMPORTS = [(DESC,'records.c')] + [(PKG+n,'records.c') for n in CLASSES]
IMPORTS += [(G3+'environment.'+n+'Light','vector3.c') for n in LIGHTS]
IMPORTS += [(REGION,'contracts.c'), (TEX+'.TextureFilter','contracts.c'), (TEX+'.TextureWrap','contracts.c'), (TEX,'game.c')]


def sampling():
    keys = ['texture','minFilter','magFilter','uWrap','vWrap']
    args = VALUES.split(',')
    setup = f'var a = new TextureDescriptor<Texture>({VALUES}); '
    for i, key in enumerate(keys):
        for sig, value in [('', ''), (GL,'null'), (TYPES,VALUES)]:
            expected = args[i] if sig == TYPES else 'null'
            yield DESC, f'<init>({sig})', f'var a = new TextureDescriptor<Texture>({value}); return a.{key} == {expected} ? 1 : 0;'
        yield DESC, key, setup + f'return a.{key} == {args[i]} ? 1 : 0;'
        yield DESC, 'set('+TYPES+')', f'var a = new TextureDescriptor<Texture>(); a.set({VALUES}); return a.{key} == {args[i]} ? 1 : 0;'
        yield DESC, 'set('+DESC+')', setup + f'var b = new TextureDescriptor<Texture>(); b.set(a); a.{key} = null; return b.{key} == {args[i]} ? 1 : 0;'
    for edits in ('', 'b.minFilter = null;', 'b.magFilter = TextureFilter.Linear;', 'b.uWrap = null;', 'b.vWrap = TextureWrap.MirroredRepeat;'):
        pair = setup + 'var b = new TextureDescriptor<Texture>(); b.set(a); ' + edits + ' '
        yield DESC, 'compareTo('+DESC+')', pair + 'return a.compareTo(b);'
        yield DESC, 'equals(java.lang.Object)', pair + 'return a.equals(b) ? 1 : 0;'
        yield DESC, 'hashCode()', pair + 'return b.hashCode();'
    for other in ('null', 'a', '"not a descriptor"'):
        yield DESC, 'equals(java.lang.Object)', setup + f'return a.equals({other}) ? 1 : 0;'


def fixtures():
    yield from sampling()
    for light in LIGHTS:
        name = light+'LightsAttribute'
        owner = PKG + name
        init = f'var a = new {name}(); '
        make = init + f'var l = new {light}Light(); a.lights.add(l); '
        yield owner, 'Alias', f'return {name}.Alias;'
        yield owner, 'Type', f'return {name}.Type;'
        for mask in ('0', name+'.Type', name+'.Type | 65536'):
            yield owner, 'is(long)', f'return {name}.is({mask}) ? 1 : 0;'
        yield owner, '<init>()', init+'return a.lights.size;'
        yield owner, 'lights', make+'return a.lights.get(0) == l ? 1 : 0;'
        for sig, expr in [('<init>('+owner+')','new '+name+'(a)'), ('copy()', 'a.copy()')]:
            pair = make+f'var b = {expr}; '
            yield owner, sig, pair+'a.lights.clear(); return b.lights.size;'
            yield owner, sig, pair+'return b.lights.get(0) == l ? 1 : 0;'
            yield owner, sig, pair+'return b.hashCode() == a.hashCode() ? 1 : 0;'
        yield owner, 'hashCode()', init+'a.lights.add(null); a.lights.add(null); return a.hashCode();'
        yield owner, 'hashCode()', make+'return a.hashCode() == a.copy().hashCode() ? 1 : 0;'
        for other in (name,'DirectionalLightsAttribute','SpotLightsAttribute'):
            yield owner, 'compareTo('+BASE+')', make+f'return a.compareTo(new {other}());'
    for name, fields in [('TextureAttribute', ('Diffuse','Specular','Bump','Normal','Ambient','Emissive','Reflection')),
                         ('CubemapAttribute', ('EnvironmentMap',))]:
        owner = PKG+name
        key = name+'.'+fields[0]
        for field in fields:
            yield owner, field+'Alias', f'return {name}.{field}Alias;'
            yield owner, field, f'return {name}.{field};'
            if name == 'TextureAttribute':
                for sig, arg, pre in [(REGION,'new TextureRegion()',''), (TEX,'tex','Texture tex = null; ')]:
                    for prop in ('type','scaleU'):
                        yield owner, f'create{field}({sig})', pre+f'return TextureAttribute.create{field}({arg}).{prop};'
        for mask in ('0', key, key+' | 65536', '65536'):
            yield owner, 'is(long)', f'return {name}.is({mask}) ? 1 : 0;'
        init = f'var a = new {name}({key}); '
        make = init + f'a.textureDescription.set({VALUES}); '
        yield owner, '<init>(long)', init+'return a.textureDescription.texture == null ? 1 : 0;'
        yield owner, 'textureDescription', make+'return a.textureDescription.minFilter == TextureFilter.Linear ? 1 : 0;'
        for sig, expr in [('<init>('+owner+')','new '+name+'(a)'), ('<init>(long,'+DESC+')', 'new '+name+'('+key+',a.textureDescription)'), ('copy()', 'a.copy()')]:
            pair = make+f'var b = {expr}; '
            yield owner, sig, pair+'return b.equals(a) ? 1 : 0;'
            yield owner, sig, pair+'a.textureDescription.minFilter = null; return b.hashCode();'
        for edit in ('', 'b.textureDescription.minFilter = null;'):
            pair = make+f'var b = new {name}(a); {edit} '
            yield owner, 'compareTo('+BASE+')', pair+'return a.compareTo(b);'
            yield owner, 'hashCode()', pair+'return b.hashCode();'
    owner = PKG+'TextureAttribute'
    key = 'TextureAttribute.Bump'
    yield owner, '<init>(long,'+TEX+')', f'Texture tex = null; var a = new TextureAttribute({key},tex); return a.scaleU;'
    yield owner, '<init>(long,'+REGION+')', f'var a = new TextureAttribute({key},new TextureRegion()); return a.scaleV;'
    setup = f'var d = new TextureDescriptor<Texture>({VALUES}); '
    for suffix, arg in [('', ''), (',int', ',3')]:
        make = setup+f'var a = new TextureAttribute({key},d,-0.25f,0.125f,2f,3f{arg}); '
        sig = '<init>(long,'+DESC+',float,float,float,float'+suffix+')'
        for field in ('offsetU','offsetV','scaleU','scaleV','uvIndex'):
            yield owner, sig, make+f'return a.{field};'
            yield owner, field, make+f'a.{field} = 7; return a.{field};'
            yield owner, 'compareTo('+BASE+')', make+f'var b = new TextureAttribute(a); b.{field} = 5; return a.compareTo(b);'
            yield owner, 'set('+REGION+')', make+f'a.set(new TextureRegion()); return a.{field};'
        yield owner, 'hashCode()', make+'return a.hashCode();'
        yield owner, 'copy()', make+'var b = a.copy(); a.scaleU = 19; return b.hashCode();'
    yield REGION, 'getTexture()', 'var r = new TextureRegion(); return r.getTexture() == null ? 1 : 0;'


def cases():
    for i, (owner, sig, _) in enumerate(fixtures()):
        yield owner, sig, f'surfaceCase{i}()'


def helpers(language):
    for i, (_, _, body) in enumerate(fixtures()):
        if language == 'java':
            yield f'static Object surfaceCase{i}() {{ {body} }}\n'
        else:
            body = re.sub(r'(?<=\d)f\b', '', body).replace('var ', 'const ')
            body = body.replace('Texture tex = null;', 'const tex = null;').replace('Descriptor<Texture>', 'Descriptor')
            yield f'function surfaceCase{i}() {{ {body} }}\n'
