"""Compare stretched regions and capture the actual quad submissions to Batch."""
import re
import texture_cases as textures

REGION = textures.G+'g2d.TextureRegion'
SPRITE = textures.G+'g2d.Sprite'
PATCH = textures.G+'g2d.NinePatch'
BATCH = textures.G+'g2d.Batch'
COLOR = textures.G+'Color'
IMPORTS = textures.IMPORTS + [(SPRITE,'contracts.c'), (PATCH,'contracts.c'), (COLOR,'color.c')]
imports = textures.imports
BASE = textures.START + 'var r=new TextureRegion(t,2,3,16,8); var c=new Color(0.25f,0.75f,0.5f,0.8f); '
START = BASE+'var p=new NinePatch(r,2,4,3,1); '
BORDER = ('LeftWidth','RightWidth','TopHeight','BottomHeight','MiddleWidth','MiddleHeight')
PADDING = ('PadLeft','PadRight','PadTop','PadBottom')
DIMS = BORDER+PADDING+('TotalWidth','TotalHeight')


def construction():
    for kind,source in [(textures.TEX,'t'), (REGION,'r')]:
        for args in ('',',c',',2,4,3,1'):
            params = '' if not args else ','+COLOR if args==',c' else ',int,int,int,int'
            setup = BASE+f'var p=new NinePatch({source}{args}); c.set(0,0,0,0); '
            for expr in ('getTotalWidth()', 'getTotalHeight()', 'getTexture()==t', 'getColor().toString()', 'getPadTop()'):
                yield f'<init>({kind}{params})',setup+'return p.'+expr+';'
    for args in ('0,16,0,8', '2,4,0,8', '0,16,3,1', '4,12,1,7', '0,0,0,0'):
        for key in BORDER:
            yield f'<init>({REGION},int,int,int,int)',BASE+f'var p=new NinePatch(r,{args}); return p.get{key}();'
    for extra in ('',',c'):
        setup = START+'p.setPadding(-1,2,1,-1); p.setColor(new Color(1,0,1,1)); '+f'var q=new NinePatch(p{extra}); p.scale(4,5); p.setColor(new Color()); c.set(0,0,0,0); '
        for expr in ('getColor().toString()','getTexture()==t','getTotalHeight()','getMiddleWidth()','getPadLeft()','getPadRight()'):
            yield f'<init>({PATCH}'+(','+COLOR if extra else '')+')', setup+'return q.'+expr+';'
    sig=f'<init>({REGION}[])'
    single = 'var a=new TextureRegion(t,1,2,5,3); '
    for values in ('a,null,null,null,r,null,null,null,a','null,null,null,r,null,a,null,null,null'):
        for key in DIMS:
            yield sig,BASE+single+'var p=new NinePatch(new TextureRegion[]{'+values+'}); return p.get'+key+'();'
    for values in ('a,r', 'a,null,null,r,null,null,null,null,null','null,null,r,null,null,a,null,null,null',
                   'null,null,null,null,null,null,r,a,null','r,null,a,null,null,null,null,null,null',
                   'null,r,null,null,new TextureRegion(new Texture('+textures.ALLOC+')),null,null,null,null'):
        yield sig,BASE+single+'try { new NinePatch(new TextureRegion[]{'+values+'}); return "returned"; } catch (Exception e) { return e.getMessage(); }'


def dimensions():
    for key in DIMS:
        yield 'get'+key+'()',START+f'return p.get{key}();'
        yield 'scale(float,float)',START+f'p.setPadding(-1,8,2,-1); p.scale(2,0.5f); return p.get{key}();'
    for key in BORDER+PADDING:
        yield 'set'+key+'(float)',START+f'p.set{key}(8.75f); return p.get{key}();'
    for key in PADDING:
        yield 'setPadding(float,float,float,float)', START+f'p.setPadding(6,4,9,2); return p.get{key}();'
        yield 'set'+key+'(float)',START+f'p.setPadding(3,3,3,3); p.set{key}(-1); return p.get{key}();'
    yield 'getTexture()',START+'return p.getTexture()==t;'
    yield 'getColor()', START+'var alias=p.getColor(); alias.set(c); return p.getColor().toString();'
    yield f'setColor({COLOR})', START+'var alias=p.getColor(); p.setColor(c); c.set(0,0,0,0); return alias.toString();'


def draws():
    batch='var b=trace.batch(new Color(0.75f,0.25f,1,0.625f)); '
    for args in ('-3,4,37,15','-3,4,2,5,37,15,2,0.25f,0','-3,4,2,5,37,15,-1,1.5f,38'):
        sig=f'draw({BATCH}'+',float'*(1+args.count(','))+')'
        setup=START+batch+'p.setColor(c); '+f'p.draw(b,{args}); '
        for expr in ('trace.drawn==t', 'trace.count', 'trace.offset', 'trace.vertices.length','p.getColor().toString()',
                     'trace.vertices[2]==c.cpy().mul(b.getColor()).toFloatBits()'):
            yield PATCH,sig,setup+'return '+expr+';'
        for i in range(9):
            for j in (0,1,10,11):
                yield PATCH,sig,setup+f'return trace.vertices[{i*20+j}];'
    sig=f'draw({BATCH},float,float,float,float)'
    for edit in ('', 'r.flip(false,true); ', 't.setFilter(TextureFilter.Linear,TextureFilter.Nearest); ',
                 'r.flip(false,true); t.setFilter(TextureFilter.Nearest,TextureFilter.Linear); '):
        setup=BASE+edit+'var p=new NinePatch(r,2,4,3,1); '+batch+'p.draw(b,2,1,16,9); '
        for i in (0,1,3,4,5,7,8):
            for j in (3,4,13,14):
                yield PATCH,sig,setup+f'return trace.vertices[{i*20+j}];'
    for edit in ('var q=new NinePatch(p); p.scale(3,5); ', 'var q=new NinePatch(r); ', 'var q=new NinePatch(r,0,16,3,1); '):
        for expr in ('trace.count','trace.vertices[10]', 'trace.vertices[11]', 'trace.vertices[13]'):
            yield PATCH,sig,START+edit+batch+'q.draw(b,3,1,7,2); return '+expr+';'
    for extra in ('',',0.5f'):
        sig=f'draw({BATCH}'+(',float' if extra else '')+')'
        setup=BASE+batch+'var s=new Sprite(r); s.setPosition(4,8); s.setRotation(31); s.setColor(c); '+f's.draw(b{extra}); '
        for expr in ('trace.count','trace.offset','trace.drawn==t','trace.vertices[10]','trace.vertices[11]',
                     'trace.vertices[3]', 's.getColor().a','s.getVertices()[2]==c.toFloatBits()',
                     'trace.vertices[2]=='+('new Color(0.25f,0.75f,0.5f,0.4f)' if extra else 'c')+'.toFloatBits()'):
            yield SPRITE,sig,setup+'return '+expr+';'


def fixtures():
    for group in (construction,dimensions):
        for method,body in group():
            yield PATCH,method,body
    yield from draws()


def type_checks():
    yield PATCH,'@type','patchIdentity()'


def cases():
    yield from type_checks()
    for i,(owner,method,_) in enumerate(fixtures()):
        yield owner,method,f'patchCase{i}()'


def helpers(language):
    if language=='java':
        yield ('static Object patchIdentity() {var trace=new TextureTrace(); trace.prepare(); '+START+
               'Object item=p; Object other=r; if(!(item instanceof NinePatch) || other instanceof NinePatch) return -1; '
               'NinePatch alias=(NinePatch)item; alias.setPadLeft(11); return p.getPadLeft();}\n')
    else:
        yield ('function patchIdentity() {const trace=new TextureTrace(); trace.prepare(); '+re.sub(r'(?<=\d)f\b','',START).replace('var ','const ')+
               'const item:unknown=p; if(!ClassReflection.isInstance(NinePatch,item) || ClassReflection.isInstance(NinePatch,r)) return -1; '
               'const alias=item as NinePatch; alias.setPadLeft(11); return p.getPadLeft();}\n')
    for i,(_,_,body) in enumerate(fixtures()):
        if language=='java':
            yield f'static Object patchCase{i}() {{ var trace=new TextureTrace(); trace.prepare(); {body} }}\n'
        else:
            body = re.sub(r'(?<=\d)f\b','',body).replace('var ','const ').replace('catch (Exception e)','catch (e)').replace('e.getMessage()','(e as Error).message')
            body = re.sub(r'new TextureRegion\[\]\{([^}]+)\}',r'[\1] as (TextureRegion|null)[]',body)
            yield f'function patchCase{i}() {{ const trace=new TextureTrace(); trace.prepare(); {body} }}\n'
