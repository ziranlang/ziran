"""Scene2D drawable ownership, tint and dispatch to a recording Batch."""
import re
import nine_patch_cases as patch
import texture_cases as textures

P = 'com.badlogic.gdx.scenes.scene2d.'
UTIL = P+'utils.'
IMAGE = P+'ui.Image'
BASE = UTIL+'BaseDrawable'
DRAW = UTIL+'Drawable'
TRANS = UTIL+'TransformDrawable'
TYPES = ('NinePatchDrawable', 'SpriteDrawable', 'TextureRegionDrawable')
IMPORTS = patch.IMPORTS + [(owner,'records.c') for owner in (BASE,DRAW,TRANS,*(UTIL+k for k in TYPES))] + [(IMAGE,'scene.c')]
imports = textures.imports
START = patch.START+'var s=new Sprite(r); p.setPadding(3,7,-1,4); '
BATCH = 'var b=trace.batch(new Color(1,0.75f,0.5f,1)); '
DIMS = ('MinWidth','MinHeight','LeftWidth','RightWidth','TopHeight','BottomHeight')
SETUP = list(zip(TYPES,('Patch','Sprite','Region'),('p','s','r'),(patch.PATCH,patch.SPRITE,patch.REGION)))
NORMAL = '3,7,31,19'
TRANSFORM = '3,7,5,2,31,19,-1,0.5f,22'


def draw_sig(args):
    return 'draw('+patch.BATCH+',float'*(1+args.count(','))+')'


def constructors():
    for name,field,source,kind in SETUP:
        owner=UTIL+name
        init=START+f'var d=new {name}({source}); '
        blank=f'var d=new {name}(); '
        for key in ('getMinWidth()', 'getLeftWidth()', f'get{field}()==null', 'toString()'):
            yield owner,'<init>()',blank+'return d.'+key+';'
        yield owner,f'get{field}()',init+f'return d.get{field}()=={source};'
        for key in DIMS:
            expr=f'return d.get{key}();'
            yield owner,f'<init>({kind})',init+expr
            yield owner,f'set{field}({kind})',START+blank+f'd.set{field}({source}); '+expr
        edited=init+'d.setName("caption"); d.setMinSize(33,17); d.setPadding(2,4,6,8); '
        copied=edited+f'var q=new {name}(d); d.setPadding(99); d.setMinWidth(100); '
        for key in ('getName()',f'get{field}()=={source}',*(f'get{k}()' for k in DIMS)):
            yield owner,f'<init>({owner})',copied+'return q.'+key+';'
        if field!='Sprite':
            yield owner,f'set{field}({kind})',edited+f'd.set{field}(null); return d.get{field}()==null?d.getMinWidth():-2;'
        for key in DIMS:
            yield owner,f'tint({patch.COLOR})',edited+f'var q=d.tint(c); d.setPadding(99); return q.get{key}();'
        tinted=edited+'var q=d.tint(c); c.set(0,0,0,0); '+BATCH+'q.draw(b,2,4,15,10); '
        for expr in (('trace.vertices[2]==new Color(0.25f,0.5625f,0.25f,0.8f).toFloatBits()'), 'trace.count','trace.drawn==t'):
            yield owner,f'tint({patch.COLOR})',tinted+'return '+expr+';'
    yield UTIL+TYPES[2],f'<init>({textures.TEX})',START+'var d=new TextureRegionDrawable(t); var region=d.getRegion(); return region!=null && region.getTexture()==t;'
    for key in ('getMinWidth()', 'getMinHeight()'):
        yield UTIL+TYPES[2],f'<init>({textures.TEX})',START+'var d=new TextureRegionDrawable(t); return d.'+key+';'


def drawing():
    for name,field,source,kind in SETUP:
        init=START+BATCH+f'var d=new {name}({source}); '
        for args in (NORMAL,TRANSFORM):
            setup=init+f'd.draw(b,{args}); '
            if field=='Region':
                exprs=['trace.region==r','trace.values.length']+[f'trace.values[{i}]' for i in range(1+args.count(','))]
            else:
                exprs=['trace.drawn==t','trace.count','trace.offset','trace.vertices[2]==b.getColor().toFloatBits()']
                exprs += [f'trace.vertices[{i}]' for i in (0,1,10,11,13,14)]
                if field=='Sprite':
                    exprs += ['s.getRotation()','s.getScaleX()', 's.getColor().toString()', 's.getOriginX()']
            for expr in exprs:
                yield UTIL+name,draw_sig(args),setup+'return '+expr+';'
            interface=TRANS if args==TRANSFORM else DRAW
            alias=interface.split('.')[-1]+' alias=d; '
            for expr in exprs[:3]:
                yield interface,draw_sig(args),init+alias+f'alias.draw(b,{args}); return '+expr+';'
    for expr in ('trace.region==null','trace.drawn==null','b.getColor().toString()'):
        yield BASE,draw_sig(NORMAL),BATCH+'var d=new BaseDrawable(); d.draw(b,'+NORMAL+'); return '+expr+';'


def images():
    for kind,source in ((patch.PATCH,'p'),(patch.REGION,'r'),(textures.TEX,'t')):
        init=START+f'var image=new Image({source}); '
        for expr in ('getPrefWidth()', 'getPrefHeight()', 'getWidth()', 'getHeight()', 'toString()'):
            yield IMAGE,f'<init>({kind})',init+'return image.'+expr+';'
    for data in ('p','r','new SpriteDrawable(s)'):
        setup=START+BATCH+f'var image=new Image({data}); image.setBounds(3,5,37,25); image.setColor(c); '
        for change in ('','image.setOrigin(2,3); image.setScale(2,-0.5f); image.setRotation(36); '):
            exprs=['b.getColor().toString()', 'image.getImageWidth()', 'image.getColor().a']
            if data=='r':
                exprs+=['trace.region==r', 'trace.values.length']+[f'trace.values[{i}]' for i in range(9 if change else 4)]
            else:
                exprs+=['trace.drawn==t','trace.count','trace.vertices[2]==b.getColor().toFloatBits()']
                exprs += [f'trace.vertices[{i}]' for i in (0,1,10,11)]
            for expr in exprs:
                yield IMAGE,f'draw({patch.BATCH},float)',setup+change+'image.draw(b,0.5f); return '+expr+';'


def fixtures():
    yield from constructors()
    yield from drawing()
    yield from images()


IDENTITIES = [('Drawable','BaseDrawable','Color'),
              ('TransformDrawable','SpriteDrawable','BaseDrawable'),
              ('BaseDrawable','SpriteDrawable','Color')]
IDENTITIES += [(name,name,TYPES[i-1]) for i,name in enumerate(TYPES)]


def type_checks():
    for name,_,_ in IDENTITIES:
        yield UTIL+name,'@type',f'identity{name}()'


def cases():
    yield from type_checks()
    for target,_,_ in IDENTITIES:
        for source,_,_ in IDENTITIES:
            yield ('com.badlogic.gdx.utils.reflect.ClassReflection',
                   'isAssignableFrom(java.lang.Class,java.lang.Class)',
                   f'drawableAssignable{target}From{source}()')
    for i,(owner,method,_) in enumerate(fixtures()):
        yield owner,method,f'drawableCase{i}()'


def helpers(language):
    java=language=='java'
    for name,value,other in IDENTITIES:
        if java:
            yield (f'static Object identity{name}() {{ var d=new {value}(); Object item=d; Object other=new {other}(); '
                   f'if(!(item instanceof {name}) || other instanceof {name}) return -1; '
                   f'{name} alias=({name})item; alias.setMinWidth(23); return d.getMinWidth();}}\n')
        else:
            yield (f'function identity{name}() {{ const d=new {value}(); const item:unknown=d; const other=new {other}(); '
                   f'if(!ClassReflection.isInstance({name},item) || ClassReflection.isInstance({name},other)) return -1; '
                   f'const alias=item as {name}; alias.setMinWidth(23); return d.getMinWidth();}}\n')
        for source,_,_ in IDENTITIES:
            decl='static Object' if java else 'function'
            suffix='.class' if java else ''
            yield (f'{decl} drawableAssignable{name}From{source}() {{ '
                   f'return ClassReflection.isAssignableFrom({name}{suffix},{source}{suffix});}}\n')
    for i,(_,_,body) in enumerate(fixtures()):
        if language=='java':
            yield f'static Object drawableCase{i}() {{ var trace=new TextureTrace(); trace.prepare(); {body} }}\n'
        else:
            body = re.sub(r'(?<=\d)f\b','',body).replace('var ','const ')
            body = re.sub(r'\b(TransformDrawable|Drawable) alias=',r'const alias:\1=',body)
            yield f'function drawableCase{i}() {{ const trace=new TextureTrace(); trace.prepare(); {body} }}\n'
