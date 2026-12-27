"""Runtime type contracts independent from the ordinary API member probes."""
import re
import contracts_cases as contracts
import records_cases as records
import decal_cases as decals
import region_cases as regions

REFLECT = 'com.badlogic.gdx.utils.reflect.ClassReflection'
CLASS = 'java.lang.Class'
ENUMS = contracts.inventory()['enums']
LAYER, TILED, _, _, _, OBJECT, _, _, GROUP = contracts.MAP_CLASSES
MAPS = (OBJECT, *contracts.OBJECT_CLASSES, LAYER, GROUP, TILED)
IMPORTS = [(name.replace('$', '.'), 'contracts.c') for name in [REFLECT, *ENUMS, *MAPS]]
RECORDS = records.inventory()['fields']
ALIASES = (*RECORDS, decals.OWNER, decals.MAT, regions.REGION, regions.SPRITE)
IMPORTS += [(owner, 'contracts.c') for owner in (decals.OWNER, decals.MAT, regions.REGION, regions.SPRITE)]
IMPORTS += [(name.replace('$','.'), 'records.c') for name in RECORDS]
IMPORTS.append(('com.badlogic.gdx.scenes.scene2d.utils.BaseDrawable','records.c'))
ARRAYS = {'IntArray':'int','LongArray':'long','ShortArray':'short','ByteArray':'byte',
          'FloatArray':'float','BooleanArray':'boolean','CharArray':'char'}
IMPORTS += [('com.badlogic.gdx.utils.'+name, 'arrays.c') for name in ARRAYS]
TYPE = '@type'


def short(owner):
    return owner.replace('$', '.').split('.')[-1]


def tokens():
    for owner, names in ENUMS.items():
        name = short(owner)
        yield owner, name + '.' + names[0], 'new MapObject()'
    for owner in MAPS:
        name = short(owner)
        args = '4,3,16,24' if owner == TILED else ''
        if name in ('PolygonMapObject','PolylineMapObject'):
            args='shapeVertices()'
        yield owner, f'new {name}({args})', 'new MapObject()' if owner in (LAYER, GROUP, TILED) else 'new MapLayer()'


def reflection():
    for owner, value, foreign in tokens():
        name = short(owner)
        for op in ('getSimpleName','isEnum','isMemberClass','isStaticClass'):
            yield f'{op}({CLASS})',f'return ClassReflection.{op}({name}.class);'
        for arg in (value, foreign, 'null'):
            yield f'isInstance({CLASS},java.lang.Object)',f'return ClassReflection.isInstance({name}.class,{arg});'
        for other in (name,'MapLayer','MapObject'):
            yield f'isAssignableFrom({CLASS},{CLASS})',f'return ClassReflection.isAssignableFrom({other}.class,{name}.class);'
        constants=f'var a=ClassReflection.getEnumConstants({name}.class); '
        yield f'getEnumConstants({CLASS})',constants+'return a==null ? -1 : a.length;'
        if owner in ENUMS:
            yield f'getEnumConstants({CLASS})',constants+f'if(a==null) return false; a[0]=null; var b=ClassReflection.getEnumConstants({name}.class); return b!=null && b[0]=={value};'
        yield f'newInstance({CLASS})',f'try {{ var a=ClassReflection.newInstance({name}.class); var b=ClassReflection.newInstance({name}.class); return a!=b && ClassReflection.isInstance({name}.class,a); }} catch(Exception e) {{ return false; }}'


    for owner in (*ALIASES, *ARRAYS):
        name = short(owner)
        yield f'newInstance({CLASS})',f'try {{ var a=ClassReflection.newInstance({name}.class); return ClassReflection.isInstance({name}.class,a); }} catch(Exception e) {{ return false; }}'
    for base,sub in [('TextureRegion','Sprite'), ('Sprite','TextureRegion'), ('ButtonStyle','TextButtonStyle'), ('ButtonStyle','ImageTextButtonStyle'),
                     ('TextButtonStyle','CheckBoxStyle'), ('TextButtonStyle','ImageButtonStyle'),
                     ('ProgressBarStyle','SliderStyle'), ('SliderStyle','ProgressBarStyle')]:
        yield f'isInstance({CLASS},java.lang.Object)',f'return ClassReflection.isInstance({base}.class,new {sub}());'
        yield f'isAssignableFrom({CLASS},{CLASS})',f'return ClassReflection.isAssignableFrom({base}.class,{sub}.class);'


def record_body(owner):
    name = short(owner)
    if owner == regions.REGION:
        return ('var d=new Decal(); d.setTextureRegion(value); if(d.getTextureRegion()!=alias) return -2; '
                'try { alias.setU(seed); } catch(Exception e) { return value.getU(); } return -3;')
    if owner == regions.SPRITE:
        return 'value.setSize(seed,4); alias.setOriginCenter(); return value.getOriginX();'
    if owner == decals.OWNER:
        return 'value.setWidth(seed); alias.setScale(2); return value.getVertices()[6];'
    if owner == decals.MAT:
        return 'var d=new Decal(value); d.setBlending(seed,3); return alias.getSrcBlendFactor();'
    if name.endswith('Style'):
        field = next(f for f,t in RECORDS[owner] if t.endswith('.Drawable'))
        return (f'var d=new BaseDrawable(); value.{field}=d; d.setMinWidth(seed); '
                f'var actual=alias.{field}; if(actual==null || actual!=d) return -2; return actual.getMinWidth();')
    field, kind = next((f,t) for f,t in RECORDS[owner] if t in ('int','float','java.lang.String'))
    if kind=='java.lang.String':
        return f'value.{field}="id-"+seed; return alias.{field};'
    return f'value.{field}=seed; return alias.{field};'


def cases():
    for i,(owner,value,foreign) in enumerate(tokens()):
        if owner in ENUMS:
            name = short(owner)
            other = 'FileType.Internal' if name=='ApplicationType' else 'ApplicationType.Desktop'
            for selected in dict.fromkeys((ENUMS[owner][0],ENUMS[owner][-1])):
                yield owner,TYPE,f'enumIdentity{i}({name}.{selected},{other})'
        else:
            for label in ('first', 'second'):
                yield owner,TYPE,f'mapIdentity{i}({value},{foreign},"{label}")'
    for i,owner in enumerate(ALIASES):
        name = short(owner)
        other = 'ModelMaterial' if name=='ModelMesh' else 'ModelMesh'
        for seed in (7,103):
            yield owner,TYPE,f'recordIdentity{i}(new {name}(),new {other}(),{seed})'
    for name in ARRAYS:
        other='IntArray' if name=='FloatArray' else 'FloatArray'
        for seed in (7,24):
            yield 'com.badlogic.gdx.utils.'+name,TYPE,f'primitiveIdentity{name}(new {name}(),new {other}(),{seed})'
    for i,(method,_) in enumerate(reflection()):
        yield REFLECT,method,f'reflectCase{i}()'


def helpers(language):
    java = language=='java'
    yield ('static float[] shapeVertices() {return new float[]{0,0,10,2,5,9};}\n' if java else
           'function shapeVertices() {return [0,0,10,2,5,9];}\n')
    for i,(owner,_,_) in enumerate(tokens()):
        name = short(owner)
        if owner in ENUMS:
            # Require the actual type at the call boundary, membership after
            # widening to Object, and a successful lookup after array mutation.
            header = (f'static String enumIdentity{i}({name} item,Object other)' if java else
                      f'function enumIdentity{i}(item:{name},other:unknown)')
            body = (f'Object data=item; if(!(data instanceof {name}) || other instanceof {name}) return "wrong class"; '
                    if java else f'const data:unknown=item; if(!ClassReflection.isInstance({name},data) || ClassReflection.isInstance({name},other)) return "wrong class"; ')
            token = name+'.class' if java else name
            body += (f'var values=ClassReflection.getEnumConstants({token}); if(values==null) return "missing"; '
                     'var at=item.ordinal(); if(values[at]!=item || item.equals(other)) return "wrong value"; '
                     f'values[at]=null; var fresh=ClassReflection.getEnumConstants({token}); '
                     'if(fresh==null || fresh[at]!=item) return "aliased"; '
                     f'return item.name()+"/"+item.compareTo({name}.values()[0]);')
        else:
            parent = 'MapLayer' if owner in (LAYER,GROUP,TILED) else 'MapObject'
            header = (f'static String mapIdentity{i}({name} value,Object other,String label)' if java else
                      f'function mapIdentity{i}(value:{name},other:unknown,label:string)')
            body = (f'{parent} alias=value; Object data=alias; if(!(data instanceof {name}) || other instanceof {name}) return "wrong type"; '
                    if java else f'const alias:{parent}=value; if(!ClassReflection.isInstance({name},alias) || ClassReflection.isInstance({name},other)) return "wrong type"; ')
            body += 'value.setName(label); alias.setOpacity(0.5f); return alias.getName()+"/"+value.getOpacity();'
        if not java:
            body = body.replace('var ','const ').replace('0.5f','0.5')
        yield f'{header} {{ {body} }}\n'
    for i,owner in enumerate(ALIASES):
        name = short(owner)
        body = record_body(owner)
        if java:
            yield (f'static Object recordIdentity{i}({name} value,Object other,int seed) {{ '
                   f'Object wide=value; if(!(wide instanceof {name}) || other instanceof {name}) return -1; '
                   f'{name} alias=({name})wide; {body} }}\n')
        else:
            body = body.replace('var ','const ').replace('catch(Exception e)','catch(e)')
            yield (f'function recordIdentity{i}(value:{name},other:unknown,seed:number) {{ '
                   f'const wide:unknown=value; if(!ClassReflection.isInstance({name},wide) || ClassReflection.isInstance({name},other)) return -1; '
                   f'const alias=wide as {name}; {body} }}\n')
    for name,kind in ARRAYS.items():
        arg='seed==7' if kind=='boolean' else f'({kind})seed' if java and kind in ('short','byte','char') else 'seed'
        observation='value.get(0)' if kind=='boolean' else '(int)value.get(0)' if java else 'value.get(0)'
        if java:
            yield (f'static Object primitiveIdentity{name}({name} value,Object other,int seed) {{ '
                   f'Object wide=value; if(!(wide instanceof {name}) || other instanceof {name}) return -1; '
                   f'{name} alias=({name})wide; alias.add({arg}); return {observation}; }}\n')
        else:
            yield (f'function primitiveIdentity{name}(value:{name},other:unknown,seed:number) {{ '
                   f'const wide:unknown=value; if(!ClassReflection.isInstance({name},wide) || ClassReflection.isInstance({name},other)) return -1; '
                   f'const alias=wide as {name}; alias.add({arg}); return {observation}; }}\n')
    for i,(_,body) in enumerate(reflection()):
        if java:
            yield f'static Object reflectCase{i}() {{ {body} }}\n'
        else:
            body=re.sub(r'\b(\w+)\.class\b',r'\1',body).replace('var ','const ').replace('catch(Exception e)','catch(e)')
            yield f'function reflectCase{i}() {{ {body} }}\n'
