"""Fonts, atlases and particle effects from files, repeated polygons, decal batches and shadow lights, on the JVM and ZX.
PixTrace of pixmap_cases answers the graphics calls. LoadTrace adds the text files and what only a subclass can see."""
import re
from pathlib import Path

from frame_cases import APP, ATLAS, BEGIN as FRAME_BEGIN, DONE, FILTER, REGION
from frame_cases import ts as convert
from pixmap_cases import FILE, IMAGES, safe
from type_cases import TYPE

ROOT = Path(__file__).resolve().parents[3]
G = 'com.badlogic.gdx.graphics.'
FONT, DISTANCE, REPEAT = (G+'g2d.'+n for n in ('BitmapFont', 'DistanceFieldFont', 'RepeatablePolygonSprite'))
DATA, PACKED, PAGE = FONT+'$BitmapFontData', ATLAS+'$TextureAtlasData', ATLAS+'$TextureAtlasData$Page'
EFFECT, ACTOR = G+'g2d.ParticleEffect', 'com.badlogic.gdx.scenes.scene2d.ui.ParticleEffectActor'
D = G+'g3d.decals.'
DECAL, BATCH, GROUPS, PLUG = D+'Decal', D+'DecalBatch', D+'GroupStrategy', D+'GroupPlug'
CAMERA_GROUPS, ORTHO_GROUPS, PLUGGED = D+'CameraGroupStrategy', D+'SimpleOrthoGroupStrategy', D+'PluggableGroupStrategy'
CAMERA, ARRAY, V3, COLOR = G+'Camera', 'com.badlogic.gdx.utils.Array', 'com.badlogic.gdx.math.Vector3', G+'Color'
E3 = G+'g3d.environment.'
SHADOW, MAP = E3+'DirectionalShadowLight', E3+'ShadowMap'
OWNERS = {'DistanceFieldFont': DISTANCE, 'RepeatablePolygonSprite': REPEAT, 'DecalBatch': BATCH, 'GroupStrategy': GROUPS, 'GroupPlug': PLUG, 'CameraGroupStrategy': CAMERA_GROUPS,
          'SimpleOrthoGroupStrategy': ORTHO_GROUPS, 'PluggableGroupStrategy': PLUGGED, 'DirectionalShadowLight': SHADOW, 'ShadowMap': MAP}
MODULES = {'DistanceFieldFont': 'records', 'RepeatablePolygonSprite': 'batches', 'DirectionalShadowLight': 'framebuffers', 'ShadowMap': 'framebuffers'}
BEGIN = FRAME_BEGIN.replace('FrameTrace', 'LoadTrace')
IMAGE = f'g.file("a.png","{IMAGES["rgba"]}"); g.file("b.png","{IMAGES["rgb"]}"); '

INFO = 'info face=\\"X\\" size=15 padding=1,2,3,4 spacing=1,1\\n'
COMMON = 'common lineHeight=20 base=16 scaleW=64 scaleH=32 pages=1 packed=0\\n'
PAGE_LINE = 'page id=0 file=\\"a.png\\"\\nchars count=4\\n'
CHARS = ('char id=0 x=1 y=1 width=3 height=4 xoffset=0 yoffset=2 xadvance=5 page=0 chnl=0\\n', 'char id=65 x=2 y=1 width=6 height=9 xoffset=1 yoffset=3 xadvance=7 page=0 chnl=0\\n',
         'char id=108 x=0 y=2 width=2 height=8 xoffset=-1 yoffset=11 xadvance=3 page=0 chnl=0\\n', 'char id=120 x=3 y=0 width=4 height=5 xoffset=0 yoffset=6 xadvance=6 page=0 chnl=0\\n')
KERNS = 'kernings count=3\\nkerning first=65 second=108 amount=-2\\nkerning first=90 second=65 amount=4\\nkerning first=65 second=70000 amount=4\\n'
PLAIN = INFO+COMMON+PAGE_LINE+''.join(CHARS)+KERNS
METRICS = 'metrics ascent=1.5 descent=-2.25 down=-9.5 capHeight=7.125 lineHeight=21 spaceXAdvance=3.5 xHeight=4.75\\n'
FONTS = {
    'plain': PLAIN,
    'returns': PLAIN.replace('\\n', '\\r\\n'),
    'bare': INFO+COMMON+PAGE_LINE.replace('\\"', '')+CHARS[1],
    'metrics': PLAIN+METRICS,
    'metrics early': INFO+COMMON+PAGE_LINE+CHARS[1]+METRICS,
    'space': INFO+COMMON+PAGE_LINE+CHARS[1]+'char id=32 x=0 y=0 width=0 height=0 xoffset=5 yoffset=0 xadvance=4 page=0 chnl=0\\n',
    'wide space': INFO+COMMON+PAGE_LINE+CHARS[1]+'char id=32 x=0 y=0 width=3 height=1 xoffset=5 yoffset=0 xadvance=9 page=0 chnl=0\\n',
    'no letters': INFO+COMMON+PAGE_LINE+'char id=49 x=2 y=1 width=6 height=9 xoffset=1 yoffset=3 xadvance=7 page=0 chnl=0\\nchar id=50 x=2 y=1 width=6 height=19 xoffset=1 yoffset=-3 xadvance=8 page=0 chnl=0\\n',
    'far letters': INFO+COMMON+PAGE_LINE+CHARS[1]+'char id=70000 x=0 y=2 width=2 height=80 xoffset=-1 yoffset=110 xadvance=3 page=0 chnl=0\\nchar id=-1 x=9 y=2 width=2 height=80 xoffset=-1 yoffset=110 xadvance=3 page=0\\nother line\\n',
    'pages': INFO+COMMON.replace('pages=1', 'pages=2')+'page id=0 file=\\"a.png\\"\\npage id=1 file=\\"b.png\\"\\n'+CHARS[1]+CHARS[2].replace('page=0', 'page=1')+KERNS,
    'odd pages': INFO+COMMON.replace('pages=1', 'pages=x')+PAGE_LINE+CHARS[1].replace('page=0', 'page=x'),
    'no pages': INFO+COMMON.replace('pages=1', 'pages=0')+PAGE_LINE+CHARS[1].replace(' page=0 chnl=0', ''),
    'short common': INFO+'common lineHeight=20 base=16\\n'+PAGE_LINE+CHARS[1],
    'no page number': INFO+COMMON+'page file=a.png\\n'+CHARS[1],
    'folder': INFO+COMMON+'page id=0 file=\\"sub\\\\\\\\a.png\\"\\n'+CHARS[1],
}
BROKEN = ('', 'info', INFO, INFO.replace('1,2,3,4', '1,2,3')+COMMON, INFO.replace('1,2,3,4', '1,x,3,4')+COMMON, INFO+'common lineHeight=20\\n', INFO+COMMON.replace('base', 'bass'), INFO+COMMON.replace('lineHeight=20', 'line=20'),
          INFO+COMMON, INFO+COMMON+'page id=1 file=\\"a.png\\"\\n', INFO+COMMON+'page id=0\\n', INFO+COMMON+PAGE_LINE, INFO+COMMON+PAGE_LINE+'char id=x\\n', INFO+COMMON+PAGE_LINE+'char id=65 x=1 y=2\\n',
          INFO+COMMON+PAGE_LINE+CHARS[1]+'kernings count=1\\nkerning first=65 second=66\\n', INFO+COMMON+PAGE_LINE+CHARS[1]+'metrics ascent=1.5 descent=x\\n', INFO+COMMON.replace('pages=1', 'pages=2')+'page id=0 file=\\"a.png\\"\\n')


def fonts():
    for text in FONTS.values():
        for flip in ('false', 'true'):
            write = BEGIN+IMAGE+f'var f=g.write("x.fnt","{text}"); '
            yield DATA, f'<init>({FILE},boolean)', write+safe(f'var d=new BitmapFontData(f,{flip}); g.log+=g.metrics(d);')+DONE
            yield DATA, f'load({FILE},boolean)', write+safe(f'var d=new BitmapFontData(); d.load(f,{flip}); g.log+=g.metrics(d);')+DONE
            yield DATA, 'fontFile', write+safe(f'var d=new BitmapFontData(f,{flip}); g.log+=(d.fontFile==f)+"/"+d.name+g.clean(d.getImagePath(0)); d=new BitmapFontData(); d.load(f,{flip}); g.log+=d.fontFile==null;')+DONE
            yield DATA, 'getFontFile()', write+safe(f'var d=new BitmapFontData(f,{flip}); g.log+=g.clean(d.getFontFile().toString());')+DONE
    for text in BROKEN:
        yield DATA, f'<init>({FILE},boolean)', BEGIN+f'var f=g.write("x.fnt","{text}"); '+safe('var d=new BitmapFontData(f,false); g.log+=g.metrics(d);')+DONE
    yield DATA, f'load({FILE},boolean)', BEGIN+IMAGE+f'var f=g.write("x.fnt","{PLAIN}"); var d=new BitmapFontData(f,false); '+safe('d.load(f,true);')+DONE
    yield DATA, f'load({FILE},boolean)', BEGIN+safe('new BitmapFontData().load(g.file("none.fnt",null),true);')+DONE
    images = 'var f=g.write("x.fnt","%s"); var i=g.file("b.png",null); var r=new TextureRegion(new Texture(g.file("a.png",null)),1,1,4,3); g.log=""; '
    ways = {f'{FILE}': 'f', f'{FILE},boolean': 'f,true', f'{FILE},{REGION}': 'f,r', f'{FILE},{REGION},boolean': 'f,r,true', f'{FILE},{FILE},boolean': 'f,i,true', f'{FILE},{FILE},boolean,boolean': 'f,i,false,false'}
    ways |= {f'{DATA},{REGION},boolean': 'new BitmapFontData(f,true),r,false', f'{DATA},{ARRAY},boolean': 'new BitmapFontData(f,false),g.regions(r),true'}
    for owner in (FONT, DISTANCE):
        kind = owner.rsplit('.')[-1]
        for name in ('plain', 'pages', 'returns', 'folder'):
            for sig, args in ways.items():
                if owner == FONT and DATA in sig:
                    continue
                show = 'g.log+=t.ownsTexture()+"/"+t.usesIntegerPositions()+t.isFlipped()+t.getRegions().size+g.metrics(t.getData()); '
                yield owner, f'<init>({sig})', BEGIN+IMAGE+images % FONTS[name]+safe(f'var t=new {kind}({args}); '+show+'t.dispose();')+DONE
        yield owner, f'<init>({FILE})', BEGIN+f'var f=g.write("x.fnt","{PLAIN}"); '+safe(f'new {kind}(f);')+DONE
    for args in ('f,none', 'f,none,true'):
        yield FONT, f'<init>({FILE},{REGION}'+(',boolean' if 'true' in args else '')+')', BEGIN+IMAGE+images % PLAIN+f'TextureRegion none=null; '+safe(f'var t=new BitmapFont({args}); g.log+=t.ownsTexture();')+DONE
    for sig, args in (('', ''), ('boolean', 'true'), ('boolean', 'false')):
        make = BEGIN+f'var t=new BitmapFont({args}); '
        yield FONT, f'<init>({sig})', make+'g.log+=t.ownsTexture()+"/"+t.usesIntegerPositions()+t.isFlipped()+t.getRegions().size+t.getData().getFontFile().path()+t.getData().getFontFile().exists()+t.getRegion().getTexture().getWidth();'+DONE
        yield FONT, f'<init>({sig})', make+'g.log=g.metrics(t.getData());'+DONE
        yield FONT, f'<init>({sig})', make+'g.log=""; var l=new GlyphLayout(t,"Hello, AVAST world"); g.log+=g.n(l.width)+"/"+g.n(l.height); t.dispose();'+DONE
    make = BEGIN+IMAGE+images % PLAIN+'var t=new DistanceFieldFont(f); g.log=""; '
    for smooth in ('0', '0.25f', '-3', '7.1f'):
        yield DISTANCE, 'getDistanceFieldSmoothing()', make+f'g.log+=g.n(t.getDistanceFieldSmoothing())+"/"; t.setDistanceFieldSmoothing({smooth}); g.log+=g.n(t.getDistanceFieldSmoothing());'+DONE
        yield DISTANCE, 'setDistanceFieldSmoothing(float)', make+f't.setDistanceFieldSmoothing({smooth}); g.log+=g.n(t.getDistanceFieldSmoothing());'+DONE
        for scale in ('1', '2.5f'):
            for how in ('c.draw(b);', 'c.draw(b,0.5f);', 'c.draw(b,0,1);'):
                yield DISTANCE, 'newFontCache()', make+f't.setDistanceFieldSmoothing({smooth}); t.getData().setScale({scale}); var c=t.newFontCache(); c.setText("Alx",3,4); var b=g.letters(DistanceFieldFont.createDistanceFieldShader()); g.log=""; b.begin(); g.log=""; {how}'+DONE
    yield DISTANCE, 'createDistanceFieldShader()', BEGIN+'var s=DistanceFieldFont.createDistanceFieldShader(); g.log+=s.isCompiled()+s.getVertexShaderSource()+"~"+s.getFragmentShaderSource(); s.dispose();'+DONE


HEAD = '\\na.png\\nsize:8,4\\nformat:RGB565\\nfilter:Linear,Nearest\\nrepeat:xy\\npma:true\\n'
ATLASES = {
    'plain': HEAD+'one\\n  bounds:1,2,3,4\\n  offsets:1,1,6,7\\n  index:3\\ntwo\\n  bounds:0,0,2,2\\n  rotate:true\\n  index:1\\nthree\\n  bounds:0,1,2,3\\n  rotate:180\\n  split:1,2,3,4\\n  pad:5,x,7\\n',
    'old': 'a.png\\nsize: 8, 4\\nformat: RGBA8888\\nfilter: MipMapLinearLinear, Linear\\nrepeat: none\\none\\n  rotate: false\\n  xy: 2, 1\\n  size: 3, 2\\n  orig: 5, 6\\n  offset: 1, 2\\n  index: -1\\ntwo\\n  rotate: true\\n  xy: 0, 0\\n  size: 1, 2\\n  orig: 0, 0\\n  offset: 0, 0\\n  index: 4\\n',
    'pages': 'a.png\\nrepeat:x\\none\\nbounds:0,0,1,1\\n\\n\\nb.png\\nrepeat:y\\nother:1\\nfilter:Nearest,Linear\\ntwo\\nbounds:1,1,2,2\\nindex:2\\none\\nbounds:1,0,2,1\\nindex:0\\n',
    'header': '\\n\\nversion:2\\nkind:x,y\\n\\n'+HEAD[2:]+'one\\nbounds:1,2,3,1\\n',
    'returns': (HEAD+'one\\nbounds:1,2,3,4\\nwords:-5,+6,,99999999999\\n').replace('\\n', '\\r\\n'),
    'empty': '', 'blank': '\\n \\n\\t\\n', 'only page': 'a.png', 'spaces': 'a.png\\nsize:8,4\\n  my name  \\n bounds : 1 , 2 , 3 , 1 , 9\\n',
}
BAD_ATLASES = ('a.png\\nsize:8\\n', 'a.png\\nsize:8,x\\n', 'a.png\\nformat:None\\n', 'a.png\\nfilter:Linear\\n', 'a.png\\nfilter:Linear,Other\\n', 'a.png\\none\\nbounds:1,2\\n', 'a.png\\none\\nrotate:maybe\\n', 'a.png\\none\\nindex:\\n')


def atlases():
    for text in ATLASES.values():
        for flip in ('false', 'true'):
            write = BEGIN+IMAGE+f'var f=g.write("x.atlas","{text}"); '
            yield PACKED, f'<init>({FILE},{FILE},boolean)', write+safe(f'var d=new TextureAtlasData(f,f.parent(),{flip}); g.log+=g.packed(d);')+DONE
            yield PACKED, f'load({FILE},{FILE},boolean)', write+safe(f'var d=new TextureAtlasData(); d.load(f,f.parent(),{flip}); d.load(f,f.parent().child("sub"),{flip}); g.log+=g.packed(d);')+DONE
            yield PAGE, 'textureFile', write+safe(f'var d=new TextureAtlasData(f,f.parent().child("sub"),{flip}); g.log+=g.folders(d);')+DONE
        for sig, args in ((FILE, 'f'), (f'{FILE},boolean', 'f,true'), (f'{FILE},{FILE}', 'f,f.parent()'), (f'{FILE},{FILE},boolean', 'f,f.parent(),true'), (f'{FILE},{FILE}', 'f,f.parent().child("sub")'), ('java.lang.String', '"x.atlas"')):
            yield ATLAS, f'<init>({sig})', write+'g.serve(); '+safe(f'var a=new TextureAtlas({args}); g.log+=g.atlas(a); '+('' if 'b.png' in text else 'a.dispose();'))+DONE
    for text in BAD_ATLASES:
        yield PACKED, f'<init>({FILE},{FILE},boolean)', BEGIN+f'var f=g.write("x.atlas","{text}"); '+safe('var d=new TextureAtlasData(f,f.parent(),false); g.log+=g.packed(d);')+DONE
    yield PACKED, f'<init>({FILE},{FILE},boolean)', BEGIN+'var f=g.file("none.atlas",null); '+safe('new TextureAtlasData(f,f.parent(),false);')+DONE


def effects():
    parts = f'var f=g.effect("e.p",%s); var a=new TextureAtlas(); a.addRegion("a",new Texture(g.file("a.png",null)),0,0,2,2); a.addRegion("b",a.getTextures().first(),1,1,2,1); a.addRegion("z-a",a.getTextures().first(),1,0,1,1); a.addRegion("z-b",a.getTextures().first(),0,0,1,2); var dir=f.parent(); g.log=""; '
    show = 'g.log+=g.emitters(k); '
    for texts in ('"One","a.png"', '"One","a.png","Two","x/b.png,a.png"', '"One","","Two","y\\\\b.png"', '"One","b.png","Two","b.png","Three","a.png"'):
        make = BEGIN+IMAGE+parts % texts
        loads = {f'load({FILE},{ATLAS})': 'f,a', f'load({FILE},{ATLAS},java.lang.String)': 'f,a,"z-"', f'load({FILE},{FILE})': 'f,dir'}
        for sig, args in loads.items():
            yield EFFECT, sig, make+f'var k=new ParticleEffect(); '+safe(f'k.load({args}); '+show+'k.dispose(); k.dispose();')+DONE
            yield EFFECT, sig, make+f'var k=new ParticleEffect(); '+safe(f'k.load(f,a); k.load({args}); '+show)+DONE
        yield EFFECT, f'loadEmitters({FILE})', make+'var k=new ParticleEffect(); '+safe('k.loadEmitters(f); '+show+'k.loadEmitters(f); '+show)+DONE
        yield EFFECT, f'loadEmitterImages({FILE})', make+'var k=new ParticleEffect(); '+safe('k.loadEmitters(f); k.loadEmitterImages(dir); '+show+'k.dispose();')+DONE
        yield EFFECT, f'loadEmitterImages({FILE})', make+'var k=new ParticleEffect(); '+safe('k.loadEmitters(f); k.loadEmitterImages(dir.child("sub")); ')+DONE
        for sig, args in ((f'{FILE},{ATLAS}', 'f,a'), (f'{FILE},{FILE}', 'f,dir')):
            yield ACTOR, f'<init>({sig})', make+safe(f'var p=new ParticleEffectActor({args}); g.log+=p.isResetOnStart()+"/"+p.isAutoRemove()+p.isRunning(); var k=p.getEffect(); '+show+'p.dispose();')+DONE
    for text in ('', 'One', 'One\\n- Delay -\\nactive: maybe\\n'):
        yield EFFECT, f'loadEmitters({FILE})', BEGIN+f'var f=g.write("e.p","{text}"); var k=new ParticleEffect(); '+safe('k.loadEmitters(f);')+DONE
    yield EFFECT, f'load({FILE},{ATLAS})', BEGIN+IMAGE+parts % '"One","none.png"'+'var k=new ParticleEffect(); '+safe('k.load(f,a);')+DONE


POLYGONS = ('0,0,8,0,8,6,0,6', '2,3,13,1,17,9,8,14,1,8', '-4,-4,5,-9,9,2,3,7', '0.5f,0.25f,3.5f,0.25f,3.5f,9,0.5f,9', '1,1,2,1,2,2,1,2', '0,0,20,0,10,17')


def repeated():
    make = BEGIN+IMAGE+'var r=new TextureRegion(new Texture(g.file("a.png",null)),1,0,4,3); var p=new RepeatablePolygonSprite(); '
    draw = 'var b=g.polygons(); g.log=""; p.draw(b); '
    owner = REPEAT
    for points in POLYGONS:
        for density in ('', '1', '2.5f', '-1', '0.5f'):
            sig = f'setPolygon({REGION},float[]'+(',float)' if density else ')')
            call = f'var v=new float[]{{{points}}}; p.setPolygon(r,v'+(','+density if density else '')+'); '
            yield owner, sig, make+call+draw+'g.reals(v);'+DONE
        call = f'p.setPolygon(r,new float[]{{{points}}},2); '
        yield owner, 'draw('+G+'g2d.PolygonSpriteBatch)', make+call+draw+'p.draw(b); p.draw(b);'+DONE
        yield owner, f'setColor({COLOR})', make+call+'var c=new Color(0.25f,0.5f,1,0.75f); p.setColor(c); c.r=1; '+draw+DONE
        yield owner, f'setColor({COLOR})', make+'p.setColor(new Color(1,0.5f,0,0.75f)); '+call+draw+DONE
        yield owner, 'setPosition(float,float)', make+call+'p.setPosition(11,-2.5f); g.log+=g.n(p.x)+"/"+g.n(p.y); '+draw+DONE
        yield owner, 'x', make+call+'p.x=5; '+draw+'g.log+=g.n(p.x); p.setColor(Color.RED); p.draw(b);'+DONE
        yield owner, 'y', make+call+'p.y=5; '+draw+'g.log+=g.n(p.y); p.setColor(Color.RED); p.draw(b);'+DONE
    yield owner, f'setPolygon({REGION},float[])', make+'p.setPolygon(r,new float[]{0,0,4,0,4,3,0,3}); p.setPolygon(r,new float[]{0,0,4,0,4,2,0,2}); '+draw+DONE
    yield owner, '<init>()', make+'g.log+=g.n(p.x)+"/"+g.n(p.y); '+draw+DONE


DECALS = 'var t=new Texture(g.file("a.png",null)); var r=new TextureRegion(t); var c=new PerspectiveCamera(60,8,6); c.position.set(0,0,10); c.near=1; c.far=100; c.update(); '
SOME = ('g.decal(r,0,0,1,false)', 'g.decal(r,1,2,3,true)', 'g.decal(r,-1,0,5,true)', 'g.decal(r,2,1,-4,false)')
STRATEGIES = {CAMERA_GROUPS: ('new CameraGroupStrategy(c)', 'new CameraGroupStrategy(c,g.nearest(c))'), ORTHO_GROUPS: ('new SimpleOrthoGroupStrategy()',)}


def decals():
    make = BEGIN+IMAGE+DECALS
    kinds = [(o, m) for o, makes in STRATEGIES.items() for m in makes]
    for owner, strategy in kinds:
        begin = make+f'var s={strategy}; '
        for size in ('', '3,', '1,'):
            fill = f'var b=new DecalBatch({size}s); g.log+=b.getSize(); '+''.join(f'b.add({d}); ' for d in SOME)
            yield BATCH, f'<init>({"int," if size else ""}{GROUPS})', begin+fill+safe('g.log=""; b.flush();')+DONE
            yield BATCH, 'flush()', begin+fill+safe('b.flush(); g.log=""; b.flush(); b.add(g.decal(r,0,0,0,true)); b.flush();')+DONE
            yield BATCH, 'dispose()', begin+fill+safe('g.log=""; b.dispose(); b.flush();')+DONE
            yield BATCH, 'getSize()', begin+fill+safe('b.initialize(7); g.log+=b.getSize();')+DONE
            yield BATCH, 'initialize(int)', begin+fill+safe('g.log=""; b.initialize(2); b.flush();')+DONE
            yield BATCH, f'add({DECAL})', begin+f'var b=new DecalBatch({size}s); var d=g.decal(r,1,1,1,true); b.add(d); b.add(d); '+safe('b.flush();')+DONE
        yield BATCH, f'setGroupStrategy({GROUPS})', begin+'var b=new DecalBatch(4,g.strategy(1)); b.setGroupStrategy(s); b.add(g.decal(r,0,0,0,false)); g.log=""; '+safe('b.flush();')+DONE
        for member, bodies in {
                f'decideGroup({DECAL})': [f'g.log+=s.decideGroup({d});' for d in SOME[1:3]] + [f'g.log+=s.decideGroup({SOME[0]});'],
                'beforeGroups()': ['s.beforeGroups();'], 'afterGroups()': ['s.beforeGroups(); g.log=""; s.afterGroups();'],
                'beforeGroup(int,'+ARRAY+')': [f'var list=g.some(r); s.beforeGroup({i},list); g.order(list);' for i in (0, 1, 2)],
                'afterGroup(int)': [f'g.log=""; s.afterGroup({i});' for i in (0, 1, 2)],
                'getGroupShader(int)': [f'g.log+=s.getGroupShader({i})==null;' for i in (0, 1)]}.items():
            for body in bodies:
                yield owner, member, begin+'g.log=""; '+safe(body)+DONE
                yield GROUPS, member, begin.replace('var s=', 'GroupStrategy s=')+'g.log=""; '+safe(body)+DONE
        sig = f'<init>({CAMERA},java.util.Comparator)' if 'nearest' in strategy else f'<init>({CAMERA})' if owner == CAMERA_GROUPS else '<init>()'
        yield owner, sig, begin+'g.log+=s.getGroupShader(0)==null;'+DONE
        if owner == CAMERA_GROUPS:
            yield owner, 'getCamera()', begin+'g.log+=(s.getCamera()==c)+"/";'+DONE
            yield owner, f'setCamera({CAMERA})', begin+'var o=new OrthographicCamera(4,4); o.position.set(3,0,-8); o.update(); s.setCamera(o); g.log+=(s.getCamera()==o)+"/"; g.log=""; var list=g.some(r); s.beforeGroup(1,list); g.order(list); s.beforeGroups();'+DONE
            yield owner, 'dispose()', begin+'g.log=""; s.dispose(); g.log+=s.getGroupShader(0)==null; '+safe('s.dispose();')+DONE
    for count in (1, 2, 4):
        yield BATCH, f'<init>(int,{GROUPS})', make+f'var b=new DecalBatch({count},g.strategy(3)); '+''.join(f'b.add({d}); ' for d in SOME+SOME)+'g.log=""; b.flush();'+DONE
        yield BATCH, 'flush()', make+f'var b=new DecalBatch({count},g.strategy(2)); '+''.join(f'b.add({d}); ' for d in SOME)+'g.log=""; b.flush(); b.flush();'+DONE
        yield BATCH, f'add({DECAL})', make+f'var b=new DecalBatch({count},g.strategy(1)); var u=new TextureRegion(new Texture(g.file("b.png",null))); b.add(g.decal(r,0,0,0,true)); b.add(g.decal(r,0,0,1,false)); b.add(g.decal(u,0,0,2,false)); b.add(g.decal(u,0,0,3,false)); g.log=""; b.flush();'+DONE
    plug = make+'var s=g.pluggable(); '
    for at in (0, 3):
        yield PLUGGED, f'plugIn({PLUG},int)', plug+f's.plugIn(g.plug("a"),{at}); s.beforeGroup({at},g.some(r)); s.plugIn(g.plug("b"),{at}); s.beforeGroup({at},g.some(r)); s.afterGroup({at});'+DONE
        yield PLUGGED, 'unPlug(int)', plug+f'var p=g.plug("a"); s.plugIn(p,{at}); g.log+=(s.unPlug({at})==p)+"/"+(s.unPlug({at})==null); '+safe(f's.afterGroup({at});')+DONE
        yield PLUGGED, 'beforeGroup(int,'+ARRAY+')', plug+f's.plugIn(g.plug("c"),{at}); s.beforeGroup({at},g.some(r));'+DONE
        yield PLUGGED, 'afterGroup(int)', plug+f's.plugIn(g.plug("d"),{at}); s.afterGroup({at}); '+safe(f's.afterGroup({at+1});')+DONE
        yield PLUG, 'beforeGroup('+ARRAY+')', plug+f's.plugIn(g.plug("e"),{at}); s.beforeGroup({at},g.some(r));'+DONE
        yield PLUG, 'afterGroup()', plug+f's.plugIn(g.plug("f"),{at}); s.afterGroup({at});'+DONE
    yield PLUGGED, '<init>()', plug+'var b=new DecalBatch(4,s); s.plugIn(g.plug("a"),0); s.plugIn(g.plug("b"),1); '+''.join(f'b.add({d}); ' for d in SOME)+'g.log=""; b.flush();'+DONE


def shadows():
    show = 'g.log+=g.camera(l.getCamera()); '
    for size, view in (('64,32', '10,8,1,20'), ('16,16', '3.5f,2.25f,0.5f,7')):
        make = BEGIN+f'var l=new DirectionalShadowLight({size},{view}); l.set(1,0.5f,0.25f,1,-2,0.5f); var c=new PerspectiveCamera(60,8,6); c.position.set(1,2,3); c.direction.set(0.6f,0,-0.8f); c.update(); var v=new Vector3(4,-1,2); g.log=""; '
        yield SHADOW, '<init>(int,int,float,float,float,float)', make+show+'g.log+=l.color.toString()+l.direction.toString();'+DONE
        yield SHADOW, '<init>(int,int,float,float,float,float)', BEGIN+f'var l=new DirectionalShadowLight({size},{view});'+DONE
        yield SHADOW, f'update({CAMERA})', make+'l.update(c); '+show+'g.log+=c.direction.toString();'+DONE
        yield SHADOW, f'update({V3},{V3})', make+'l.update(v,c.direction); '+show+'g.log+=v.toString();'+DONE
        yield SHADOW, 'begin()', make+'l.begin(); '+show+DONE
        yield SHADOW, f'begin({CAMERA})', make+'l.begin(c); '+show+DONE
        yield SHADOW, f'begin({V3},{V3})', make+'l.begin(v,c.direction); '+show+DONE
        yield SHADOW, 'end()', make+'l.begin(c); g.log=""; l.end();'+DONE
        yield SHADOW, 'getFrameBuffer()', make+'var f=l.getFrameBuffer(); g.log+=f.getWidth()+"/"+f.getHeight()+(f==l.getFrameBuffer());'+DONE
        yield SHADOW, 'getCamera()', make+show+'g.log+=l.getCamera()==l.getCamera();'+DONE
        for owner, kind in ((SHADOW, 'var'), (MAP, 'ShadowMap')):
            yield owner, 'getProjViewTrans()', make+f'l.update(c); {kind} m=l; g.log+=m.getProjViewTrans()==l.getCamera().combined; g.reals(m.getProjViewTrans().val);'+DONE
            yield owner, 'getDepthMap()', make+f'{kind} m=l; var d=m.getDepthMap(); g.log+=(d.texture==l.getFrameBuffer().getColorBufferTexture())+"/"+(d==m.getDepthMap())+d.minFilter+d.magFilter+d.uWrap+d.vWrap;'+DONE
        yield SHADOW, 'dispose()', make+'l.dispose(); g.log+=l.getFrameBuffer()==null; l.dispose(); '+safe('l.begin();')+safe('l.getDepthMap();')+DONE
        yield E3+'BaseLight', '<init>()', BEGIN+'var l=new DirectionalLight(); g.log+=l.color.toString();'+DONE


def fixtures():
    for group in (fonts, atlases, effects, repeated, decals, shadows):
        yield from group()


LIGHT = 'new DirectionalShadowLight(4,4,1,1,1,2)'
INSTANCES = {'DistanceFieldFont': 'new DistanceFieldFont(new BitmapFontData(g.write("x.fnt","'+PLAIN+'"),false),new TextureRegion(new Texture(g.file("a.png",null))),true)', 'RepeatablePolygonSprite': 'new RepeatablePolygonSprite()',
             'DecalBatch': 'new DecalBatch(1,g.strategy(1))', 'GroupStrategy': 'new SimpleOrthoGroupStrategy()', 'CameraGroupStrategy': 'new CameraGroupStrategy(new OrthographicCamera())',
             'SimpleOrthoGroupStrategy': 'new SimpleOrthoGroupStrategy()', 'PluggableGroupStrategy': 'g.pluggable()', 'DirectionalShadowLight': LIGHT, 'ShadowMap': LIGHT}
PLUG_TYPE = (PLUG, TYPE, 'loadedPlugType()')


def cases():
    yield PLUG_TYPE
    yield from ((OWNERS[name], TYPE, f'loaded{name}Type()') for name in INSTANCES)
    yield from ((owner, method, f'loadedCase{i}()') for i, (owner, method, _) in enumerate(fixtures()))


def type_checks():
    yield PLUG_TYPE
    yield from ((OWNERS[name], TYPE, f'loaded{name}Type()') for name in INSTANCES)


def ts(body):
    for kind in ('GroupStrategy', 'ShadowMap', 'TextureRegion'):
        for value in ('s', 'm', 'none'):
            body = body.replace(f'{kind} {value}=', f'const {value}:{"any" if value == "none" else kind}=')
    return convert(re.sub(r'new float\[\]\{(.*?)\}', r'[\1]', body))


def helpers(language):
    java = language == 'java'
    end = DONE[:-len('return g.out();')]
    for name, value in INSTANCES.items():
        if java:
            yield f'static Object loaded{name}Type() {{ {BEGIN+IMAGE}Object v={value}; Object w=new Color();{end} return v instanceof {name} && !(w instanceof {name}); }}\n'
        else:
            yield f'function loaded{name}Type():any {{ {ts(BEGIN+IMAGE)}const v:unknown={ts(value)}; const type:any={name};{end} return ClassReflection.isInstance(type,v) && !ClassReflection.isInstance(type,new Color()); }}\n'
    yield 'static Object loadedPlugType() { return new LoadTrace().plugType(); }\n' if java else 'function loadedPlugType():any { return new LoadTrace().plugType(); }\n'
    for i, (_, _, body) in enumerate(fixtures()):
        yield f'static Object loadedCase{i}() {{ {body} }}\n' if java else f'function loadedCase{i}():any {{ {ts(body)} }}\n'


JAVA = r"""package probes;
import com.badlogic.gdx.files.FileHandle;
import com.badlogic.gdx.graphics.*;
import com.badlogic.gdx.graphics.g2d.*;
import com.badlogic.gdx.graphics.g3d.decals.*;
import com.badlogic.gdx.graphics.glutils.ShaderProgram;
import com.badlogic.gdx.math.Vector3;
import com.badlogic.gdx.utils.Array;
import java.util.Comparator;
public final class LoadTrace extends FrameTrace {
    @Override protected void names(String text, String word, java.util.ArrayList<String> list) {
        for (String row : text.split("\n")) { String line = row.trim(); if (line.startsWith(word + " ")) list.add(line.substring(line.lastIndexOf(' ') + 1, line.indexOf(';'))); }
    }
    public FileHandle write(String name, String text) { FileHandle f = file(name, null); f.writeString(text, false); return f; }
    public void reals(float[] v) { for (float x : v) log += n(x) + ","; }
    private String glyph(BitmapFont.Glyph c) {
        if (c == null) return "none;";
        String out = c.id + ":" + c.srcX + "," + c.srcY + "," + c.width + "," + c.height + "," + n(c.u) + "," + n(c.v) + "," + n(c.u2) + "," + n(c.v2) + "," + c.xoffset + "," + c.yoffset + "," + c.xadvance + "," + c.page + c.fixedWidth;
        if (c.kerning != null) for (int i = 0; i < c.kerning.length; i++) if (c.kerning[i] != null) for (int j = 0; j < c.kerning[i].length; j++) if (c.kerning[i][j] != 0) out += "k" + (i * 512 + j) + "=" + c.kerning[i][j];
        return out + ";";
    }
    public String metrics(BitmapFont.BitmapFontData d) {
        String out = d.name + d.flipped;
        for (float v : new float[] {d.padTop, d.padRight, d.padBottom, d.padLeft, d.lineHeight, d.capHeight, d.ascent, d.descent, d.down, d.blankLineScale, d.scaleX, d.scaleY, d.cursorX, d.spaceXadvance, d.xHeight}) out += n(v) + ",";
        for (String p : d.imagePaths) out += clean(p) + ";";
        out += glyph(d.missingGlyph);
        for (BitmapFont.Glyph[] page : d.glyphs) if (page != null) for (BitmapFont.Glyph c : page) if (c != null) out += glyph(c);
        return out;
    }
    public Array<TextureRegion> regions(TextureRegion r) { Array<TextureRegion> out = new Array<>(); out.add(r); out.add(new TextureRegion(r, 0, 0, 2, 2)); return out; }
    public String packed(TextureAtlas.TextureAtlasData d) {
        String out = "";
        for (TextureAtlas.TextureAtlasData.Page p : d.getPages()) out += p.name + "/" + n(p.width) + "," + n(p.height) + p.useMipMaps + p.format + p.minFilter + p.magFilter + p.uWrap + p.vWrap + p.pma + (p.texture == null) + ";";
        for (TextureAtlas.TextureAtlasData.Region r : d.getRegions()) {
            out += r.name + d.getPages().indexOf(r.page, true) + "/" + r.left + "," + r.top + "," + r.width + "," + r.height + "," + n(r.offsetX) + "," + n(r.offsetY) + "," + r.originalWidth + "," + r.originalHeight + "," + r.degrees + r.rotate + r.index + r.flip + (r.names == null);
            if (r.names != null) for (int i = 0; i < r.names.length; i++) { out += r.names[i] + "="; for (int v : r.values[i]) out += v + ","; }
            out += ";";
        }
        return out;
    }
    public String folders(TextureAtlas.TextureAtlasData d) { String out = ""; for (TextureAtlas.TextureAtlasData.Page p : d.getPages()) out += clean(p.textureFile.path()) + ";"; return out; }
    /** An effect file with pairs of an emitter name and its images. */
    public FileHandle effect(String name, String... parts) {
        java.io.StringWriter out = new java.io.StringWriter();
        try {
            for (int i = 0; i < parts.length; i += 2) {
                if (i > 0) out.write("\n");
                ParticleEmitter e = new ParticleEmitter(); e.setName(parts[i]); e.setMaxParticleCount(i + 2); e.setAdditive(i > 0);
                Array<String> paths = new Array<>(); if (!parts[i + 1].isEmpty()) paths.addAll(parts[i + 1].split(",")); e.setImagePaths(paths);
                e.save(out);
            }
        } catch (java.io.IOException e) { throw new RuntimeException(e); }
        return write(name, out.toString());
    }
    public String emitters(ParticleEffect effect) {
        String out = "";
        for (ParticleEmitter e : effect.getEmitters()) {
            out += e.getName() + e.getMaxParticleCount() + e.isAdditive() + "(";
            for (String path : e.getImagePaths()) out += path + ",";
            if (e.getSprites() != null) for (Sprite s : e.getSprites()) out += s.getRegionX() + "/" + s.getRegionY() + "/" + s.getRegionWidth() + "/" + s.getRegionHeight() + "/" + s.getTexture().getTextureObjectHandle() + ",";
            out += ")";
        }
        return out;
    }
    public Decal decal(TextureRegion r, float x, float y, float z, boolean clear) { Decal d = Decal.newDecal(2, 1.5f, r, clear); d.setPosition(x, y, z); d.setColor(1, 0.5f, 0.25f, 0.75f); return d; }
    public Array<Decal> some(TextureRegion r) { Array<Decal> out = new Array<>(); float[] z = {3, -2, 7, 0.5f}; for (int i = 0; i < 4; i++) out.add(decal(r, i, 0, z[i], false)); return out; }
    public void order(Array<Decal> list) { for (Decal d : list) log += n(d.getX()) + ","; }
    public Comparator<Decal> nearest(Camera c) { return (a, b) -> Float.compare(c.position.dst(a.getPosition()), c.position.dst(b.getPosition())); }
    public String plugType() { return GroupPlug.class.getSimpleName(); }
    private void drawn(Texture t, float[] v, int from, int count) { log += "draw" + t.getTextureObjectHandle() + "/" + from + "/" + count + ":"; for (int i = from; i < from + count; i++) log += (i % 5 == 2 ? Integer.toHexString(Float.floatToRawIntBits(v[i])) : n(v[i])) + ","; }
    public SpriteBatch letters(ShaderProgram s) {
        return new SpriteBatch(4, s) { public void draw(Texture t, float[] v, int from, int count) { drawn(t, v, from, count); } public void flush() { log += "flush;"; } };
    }
    public PolygonSpriteBatch polygons() {
        return new PolygonSpriteBatch(300) {
            public void draw(Texture t, float[] v, int from, int count, short[] order, int start, int length) { drawn(t, v, from, count); log += start + "/" + length + ":"; for (short i : order) log += i + ","; }
        };
    }
    private ShaderProgram shader;
    private ShaderProgram painter() { if (shader == null) shader = new ShaderProgram("attribute vec4 a_position;\nattribute vec4 a_color;\nattribute vec2 a_texCoord0;\nuniform mat4 u_all;", "void main;"); return shader; }
    /** Says what a batch asks of it. Decals fall in COUNT groups by their height. */
    public GroupStrategy strategy(int count) {
        return new GroupStrategy() {
            public ShaderProgram getGroupShader(int group) { log += "shader" + group + ";"; return painter(); }
            public int decideGroup(Decal d) { return Math.abs((int)d.getZ()) % count; }
            public void beforeGroup(int group, Array<Decal> list) { log += "before" + group + "/" + list.size + ";"; order(list); }
            public void afterGroup(int group) { log += "after" + group + ";"; }
            public void beforeGroups() { log += "start;"; }
            public void afterGroups() { log += "stop;"; }
        };
    }
    public GroupPlug plug(String name) {
        return new GroupPlug() {
            public void beforeGroup(Array<Decal> list) { log += name + "before" + list.size + ";"; }
            public void afterGroup() { log += name + "after;"; }
        };
    }
    public PluggableGroupStrategy pluggable() {
        return new PluggableGroupStrategy() {
            public ShaderProgram getGroupShader(int group) { return painter(); }
            public int decideGroup(Decal d) { return d.getZ() > 2 ? 1 : 0; }
            public void beforeGroups() { log += "start;"; }
            public void afterGroups() { log += "stop;"; }
        };
    }
    private void point(Vector3 v) { log += n(v.x) + "," + n(v.y) + "," + n(v.z) + ";"; }
    public String camera(Camera c) { point(c.position); point(c.direction); point(c.up); log += n(c.near) + "," + n(c.far) + "," + n(c.viewportWidth) + "," + n(c.viewportHeight) + ";"; reals(c.combined.val); return ""; }
}
"""

TS = r"""
export class LoadTrace extends FrameTrace {
    names(text:string,word:string,list:string[]):void { for(const row of text.split("\n")) { const line=row.trim(); if(line.startsWith(word+" ")) list.push(line.substring(line.lastIndexOf(" ")+1,line.indexOf(";"))); } }
    write(name:string,text:any,last?:any):any { if(last!==undefined) return super.write(name as any,text,last); const f=this.file(name,null); f.writeString(text,false); return f; }
    reals(v:number[]):void { for(const x of v) this.log+=this.n(x)+","; }
    glyph(c:any):string {
        if(c===null) return "none;";
        let out=c.id+":"+c.srcX+","+c.srcY+","+c.width+","+c.height+","+this.n(c.u)+","+this.n(c.v)+","+this.n(c.u2)+","+this.n(c.v2)+","+c.xoffset+","+c.yoffset+","+c.xadvance+","+c.page+c.fixedWidth;
        if(c.kerning!==null) for(let i=0;i<c.kerning.length;i++) if(c.kerning[i]!==null && c.kerning[i]!==undefined) for(let j=0;j<c.kerning[i].length;j++) if(c.kerning[i][j]) out+="k"+(i*512+j)+"="+c.kerning[i][j];
        return out+";";
    }
    metrics(d:any):string {
        let out=d.name+d.flipped;
        for(const v of [d.padTop,d.padRight,d.padBottom,d.padLeft,d.lineHeight,d.capHeight,d.ascent,d.descent,d.down,d.blankLineScale,d.scaleX,d.scaleY,d.cursorX,d.spaceXadvance,d.xHeight]) out+=this.n(v)+",";
        for(const p of d.imagePaths) out+=this.clean(p)+";";
        out+=this.glyph(d.missingGlyph);
        for(const page of d.glyphs) if(page!==null) for(const c of page) if(c!==null) out+=this.glyph(c);
        return out;
    }
    regions(r:any):any { const out:any=new FrameList<any>(); out.add(r); out.add(new LoadRegion(r,0,0,2,2)); return out; }
    packed(d:any):string {
        let out=""; const pages=d.getPages(), all=d.getRegions();
        for(let i=0;i<pages.size;i++) { const p=pages.get(i); out+=p.name+"/"+this.n(p.width)+","+this.n(p.height)+p.useMipMaps+p.format+p.minFilter+p.magFilter+p.uWrap+p.vWrap+p.pma+(p.texture===null)+";"; }
        for(let at=0;at<all.size;at++) {
            const r=all.get(at);
            out+=r.name+pages.indexOf(r.page,true)+"/"+r.left+","+r.top+","+r.width+","+r.height+","+this.n(r.offsetX)+","+this.n(r.offsetY)+","+r.originalWidth+","+r.originalHeight+","+r.degrees+r.rotate+r.index+r.flip+(r.names===null);
            if(r.names!==null) for(let i=0;i<r.names.length;i++) { out+=r.names[i]+"="; for(const v of r.values[i]) out+=v+","; }
            out+=";";
        }
        return out;
    }
    folders(d:any):string { let out=""; for(let i=0;i<d.getPages().size;i++) out+=this.clean(d.getPages().get(i).textureFile.path())+";"; return out; }
    effect(name:string,...parts:string[]):any {
        let text=""; const out:any={write(more:any){ text+=more; }};
        for(let i=0;i<parts.length;i+=2) {
            if(i>0) out.write("\n");
            const e:any=new LoadEmitter(); e.setName(parts[i]); e.setMaxParticleCount(i+2); e.setAdditive(i>0);
            const paths:any=new FrameList<string>(); if(parts[i+1]!=="") for(const part of parts[i+1].split(",")) paths.add(part); e.setImagePaths(paths);
            e.save(out);
        }
        return this.write(name,text);
    }
    emitters(effect:any):string {
        let out=""; const all=effect.getEmitters();
        for(let i=0;i<all.size;i++) {
            const e=all.get(i), paths=e.getImagePaths(), sprites=e.getSprites();
            out+=e.getName()+e.getMaxParticleCount()+e.isAdditive()+"(";
            for(let j=0;j<paths.size;j++) out+=paths.get(j)+",";
            if(sprites!==null) for(let j=0;j<sprites.size;j++) { const s=sprites.get(j); out+=s.getRegionX()+"/"+s.getRegionY()+"/"+s.getRegionWidth()+"/"+s.getRegionHeight()+"/"+s.getTexture().getTextureObjectHandle()+","; }
            out+=")";
        }
        return out;
    }
    decal(r:any,x:number,y:number,z:number,clear:boolean):any { const d:any=Decal.newDecal(2,1.5,r,clear); d.setPosition(x,y,z); d.setColor(1,0.5,0.25,0.75); return d; }
    some(r:any):any { const out:any=new FrameList<any>(), z=[3,-2,7,0.5]; for(let i=0;i<4;i++) out.add(this.decal(r,i,0,z[i],false)); return out; }
    order(list:any):void { for(let i=0;i<list.size;i++) this.log+=this.n(list.get(i).getX())+","; }
    nearest(c:any):any { return (a:any,b:any)=>c.position.dst(a.getPosition())-c.position.dst(b.getPosition()); }
    plugType():string { return ClassReflection.getSimpleName(GroupPlug as any); }
    drawn(t:any,v:number[],from:number,count:number):void { this.log+="draw"+t.getTextureObjectHandle()+"/"+from+"/"+count+":"; for(let i=from;i<from+count;i++) this.log+=(i%5===2 ? (new Uint32Array(new Float32Array([v[i]]).buffer)[0]).toString(16) : this.n(v[i]))+","; }
    letters(s:any):any { const self=this, b:any=new LoadBatch(4,s); b.draw=(t:any,v:number[],from:number,count:number)=>self.drawn(t,v,from,count); b.flush=()=>{ self.log+="flush;"; }; return b; }
    polygons():any { const self=this, b:any=new LoadPolygons(300); b.draw=(t:any,v:number[],from:number,count:number,order:number[],start:number,length:number)=>{ self.drawn(t,v,from,count); self.log+=start+"/"+length+":"; for(const i of order) self.log+=i+","; }; return b; }
    made0:any=null;
    painter():any { if(this.made0===null) this.made0=new LoadShader("attribute vec4 a_position;\nattribute vec4 a_color;\nattribute vec2 a_texCoord0;\nuniform mat4 u_all;","void main;"); return this.made0; }
    strategy(count:number):any {
        const self=this;
        return {getGroupShader(group:number){ self.log+="shader"+group+";"; return self.painter(); },decideGroup(d:any){ return Math.abs(Math.trunc(d.getZ()))%count; },beforeGroup(group:number,list:any){ self.log+="before"+group+"/"+list.size+";"; self.order(list); },
                afterGroup(group:number){ self.log+="after"+group+";"; },beforeGroups(){ self.log+="start;"; },afterGroups(){ self.log+="stop;"; }};
    }
    plug(name:string):any { const self=this; return {beforeGroup(list:any){ self.log+=name+"before"+list.size+";"; },afterGroup(){ self.log+=name+"after;"; }}; }
    pluggable():any { const self=this, s:any=new PluggableGroupStrategy(); s.getGroupShader=()=>self.painter(); s.decideGroup=(d:any)=>d.getZ()>2 ? 1 : 0; s.beforeGroups=()=>{ self.log+="start;"; }; s.afterGroups=()=>{ self.log+="stop;"; }; return s; }
    spot(v:any):void { this.log+=this.n(v.x)+","+this.n(v.y)+","+this.n(v.z)+";"; }
    camera(c:any):string { this.spot(c.position); this.spot(c.direction); this.spot(c.up); this.log+=this.n(c.near)+","+this.n(c.far)+","+this.n(c.viewportWidth)+","+this.n(c.viewportHeight)+";"; this.reals(c.combined.val); return ""; }
}
"""


def imports(directory):
    directory = Path(directory)
    (directory/'fixture/LoadTrace.java').write_text(JAVA)
    M = f'"{ROOT}/modules/gdx/'
    trace = directory/'gl-trace.ts'
    head = f'import {{Decal, TextureRegion as LoadRegion, ShaderProgram as LoadShader}} from {M}contracts.c";\nimport {{ParticleEmitter as LoadEmitter}} from {M}records.c";\nimport {{SpriteBatch as LoadBatch, PolygonSpriteBatch as LoadPolygons}} from {M}batches.c";\nimport {{GroupPlug, PluggableGroupStrategy}} from {M}decals.c";\n'
    trace.write_text(head+trace.read_text()+TS)
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.LoadTrace gl-trace.ts\n')
    java = 'import probes.LoadTrace;\n'+''.join(f'import {n};\n' for n in OWNERS.values())
    groups = {}
    for name in OWNERS:
        groups.setdefault(MODULES.get(name, 'decals'), []).append(name)
    return java, 'import {LoadTrace} from "./gl-trace.ts";\n'+''.join(f'import {{{", ".join(names)}}} from {M}{module}.c";\n' for module, names in groups.items())
