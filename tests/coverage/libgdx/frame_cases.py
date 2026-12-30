"""Frame buffers, reading the screen, the image packer and texture providers, on the JVM and ZX.
PixTrace of pixmap_cases answers the graphics calls. FrameTrace adds what only a subclass can see."""
from pathlib import Path

from pixmap_cases import END, FAIL, FILE, FMT, IMAGES, L, PIX, SIXES, START, WRAP, safe
from pixmap_cases import ts as convert
from type_cases import TYPE

ROOT = Path(__file__).resolve().parents[3]
G = 'com.badlogic.gdx.graphics.'
APP = 'com.badlogic.gdx.Application'
ARRAY = 'com.badlogic.gdx.utils.Array'
SCREEN = 'com.badlogic.gdx.utils.ScreenUtils'
GL, FRAME, FLOATS, CUBE = (L+n for n in ('GLFrameBuffer', 'FrameBuffer', 'FloatFrameBuffer', 'FrameBufferCubemap'))
MAKER = GL+'$GLFrameBufferBuilder'
PACKER = G+'g2d.PixmapPacker'
PAGE, RECT, STRATEGY = PACKER+'$Page', PACKER+'$PixmapPackerRectangle', PACKER+'$PackStrategy'
SAVE = G+'g2d.PixmapPackerIO'
FILTER = G+'Texture$TextureFilter'
ATLAS = G+'g2d.TextureAtlas'
REGION = G+'g2d.TextureRegion'
SHADER = L+'ShaderProgram'
PROVIDER = G+'g3d.utils.TextureProvider'
S = 'java.lang.String'
FRAMES = {n: L+n for n in ('GLFrameBuffer', 'FrameBuffer', 'FloatFrameBuffer', 'FrameBufferCubemap')}
FRAMES |= {n: GL+'$'+n for n in ('GLFrameBufferBuilder', 'FrameBufferBuilder', 'FloatFrameBufferBuilder', 'FrameBufferCubemapBuilder')}
FRAMES |= {'ScreenUtils': SCREEN, 'TextureProvider': PROVIDER, 'FileTextureProvider': PROVIDER+'$FileTextureProvider'}
PACKERS = {'PixmapPacker': PACKER, 'PixmapPackerPage': PAGE, 'PixmapPackerRectangle': RECT, 'PackStrategy': STRATEGY, 'PixmapPackerIO': SAVE}
PACKERS |= {n: PACKER+'$'+n for n in ('GuillotineStrategy', 'SkylineStrategy')}
BEGIN = START.replace('PixTrace', 'FrameTrace')+'Texture.clearAllTextures(Gdx.app); GLFrameBuffer.clearAllFrameBuffers(Gdx.app); '
DONE = ' GLFrameBuffer.clearAllFrameBuffers(Gdx.app); Texture.clearAllTextures(Gdx.app); Cubemap.clearAllCubemaps(Gdx.app);'+END

SETUPS = ('', 'g.modern=false; g.extensions=""; ', 'g.modern=false; g.extensions="GL_OES_packed_depth_stencil"; ', 'g.modern=false; g.extensions="GL_EXT_packed_depth_stencil OES_texture_float"; ',
          'g.kind="WebGL"; ', 'g.kind="WebGL"; g.extensions="EXT_color_buffer_float"; ', 'g.kind="Android"; ')
STATUS = (36053, 36054, 36057, 36055, 36061, 36182, 7)
SHOWN = ('g.log+="="+f.getWidth()+"/"+f.getHeight()+"/"+f.getFramebufferHandle()+"/"+f.getDepthBufferHandle()+"/"+f.getStencilBufferHandle()+"/"+f.getTextureAttachments().size+";"; ')
ADDS = {
    'addColorTextureAttachment(int,int,int)': ('addColorTextureAttachment(6408,6408,5121)', 'addColorTextureAttachment(32849,6407,5121)'),
    f'addBasicColorTextureAttachment({FMT})': tuple(f'addBasicColorTextureAttachment(Format.{f})' for f in ('RGBA8888', 'RGB565', 'Alpha', 'RGBA4444')),
    'addFloatAttachment(int,int,int,boolean)': ('addFloatAttachment(34836,6408,5126,false)', 'addFloatAttachment(33327,33319,5126,true)'),
    'addDepthTextureAttachment(int,int)': ('addDepthTextureAttachment(33190,5125)',),
    'addStencilTextureAttachment(int,int)': ('addStencilTextureAttachment(36168,5121)',),
    'addDepthRenderBuffer(int)': ('addDepthRenderBuffer(33190)',),
    'addColorRenderBuffer(int)': ('addColorRenderBuffer(32856)', 'addColorRenderBuffer(32849).addColorRenderBuffer(32856)'),
    'addStencilRenderBuffer(int)': ('addStencilRenderBuffer(36168)',),
    'addStencilDepthPackedRenderBuffer(int)': ('addStencilDepthPackedRenderBuffer(35056)',),
    'addBasicDepthRenderBuffer()': ('addBasicDepthRenderBuffer()',),
    'addBasicStencilRenderBuffer()': ('addBasicStencilRenderBuffer()',),
    'addBasicStencilDepthPackedRenderBuffer()': ('addBasicStencilDepthPackedRenderBuffer()',),
}
COLOR = '.addBasicColorTextureAttachment(Format.RGBA8888)'
RICH = ('.addColorTextureAttachment(6408,6408,5121).addColorTextureAttachment(6407,6407,5121).addDepthTextureAttachment(33190,5125)',
        '.addBasicColorTextureAttachment(Format.RGB888).addStencilTextureAttachment(36168,5121).addDepthRenderBuffer(33190)',
        COLOR+'.addDepthTextureAttachment(33190,5125).addColorRenderBuffer(32856)', COLOR+'.addStencilDepthPackedRenderBuffer(35056).addBasicDepthRenderBuffer()',
        COLOR+'.addStencilDepthPackedRenderBuffer(35056).addBasicStencilRenderBuffer()', COLOR+'.addBasicDepthRenderBuffer().addBasicStencilRenderBuffer()',
        '.addFloatAttachment(34836,6408,5126,false).addFloatAttachment(34837,6407,5126,false)')
BUILDERS = {'FrameBufferBuilder': 'FrameBuffer', 'FloatFrameBufferBuilder': 'FloatFrameBuffer', 'FrameBufferCubemapBuilder': 'FrameBufferCubemap'}


def builders():
    for kind in BUILDERS:
        owner = GL+'$'+kind
        for size in ('6,4', '3,3,4'):
            ctor = '<init>('+','.join(['int']*(size.count(',')+1))+')'
            for member in (owner, MAKER):
                yield member, ctor, BEGIN+f'var f=new {kind}({size}).addColorRenderBuffer(32856).build(); '+SHOWN+DONE
        for setup in SETUPS:
            for member, calls in ADDS.items():
                for call in calls:
                    for more in ('', COLOR):
                        body = BEGIN+setup+safe(f'var f=new {kind}(6,4).{call}{more}.build(); '+SHOWN)+DONE
                        yield MAKER, member, body
                        if member == 'addBasicDepthRenderBuffer()':
                            yield owner, 'build()', body
                            yield MAKER, 'build()', body
            for rich in RICH:
                for samples in ('', ',2'):
                    yield owner, 'build()', BEGIN+setup+safe(f'var f=new {kind}(4,4{samples}){rich}.build(); '+SHOWN+' g.log+=f.getColorBufferHandle(0);')+DONE
        for samples in (',2', ',1'):
            yield owner, 'build()', BEGIN+safe(f'var f=new {kind}(4,4{samples}).addColorRenderBuffer(32856).addColorRenderBuffer(32849).addBasicStencilDepthPackedRenderBuffer().build(); g.log+=f.getColorBufferHandle(1); '+SHOWN+' g.log+=f.getColorBufferHandle(2);')+DONE
        for first in STATUS:
            for second in (36053, 36061, 36054):
                if second != 36053 and first != 36061:
                    continue
                for setup in ('', 'g.extensions="GL_OES_packed_depth_stencil"; '):
                    for parts in (COLOR+'.addBasicDepthRenderBuffer().addBasicStencilRenderBuffer()', COLOR+'.addBasicStencilDepthPackedRenderBuffer()', COLOR+'.addBasicDepthRenderBuffer()'):
                        yield owner, 'build()', BEGIN+setup+f'g.answer({first},{second}); '+safe(f'var f=new {kind}(4,2){parts}.build(); '+SHOWN+' f.dispose();')+DONE
    asks = {'width': 'b.width', 'height': 'b.height', 'samples': 'b.samples', 'textureAttachmentSpecs': 'b.textureAttachmentSpecs.size', 'colorRenderBufferSpecs': 'b.colorRenderBufferSpecs.size'}
    asks |= {n+'Spec': n+'Spec' for n in ('stencilRenderBuffer', 'depthRenderBuffer', 'packedStencilDepthRenderBuffer')}
    asks |= {n: n for n in ('hasStencilRenderBuffer', 'hasDepthRenderBuffer', 'hasPackedStencilDepthRenderBuffer')}
    for at, name in enumerate(asks):
        for calls in ('', '.addColorRenderBuffer(1).addBasicDepthRenderBuffer()', '.addBasicStencilRenderBuffer()'+COLOR+COLOR, '.addBasicStencilDepthPackedRenderBuffer()'):
            for size in ('6,4,0', '3,5,2'):
                yield MAKER, name, BEGIN+f'var b=g.peek({size}); b{calls or ".addColorRenderBuffer(1)"}; g.log+=g.field(b,{at});'+DONE


def frames():
    """The JVM never finishes rebuilding buffers of the current application, as every build adds one."""
    kinds = {FRAME: ('new FrameBuffer(Format.RGBA8888,6,4,true)', 'new FrameBuffer(Format.RGB565,3,5,false,true)', 'new FrameBuffer(Format.Alpha,2,2,true,true)'),
             FLOATS: ('new FloatFrameBuffer(4,2,true)', 'new FloatFrameBuffer(4,2,false)'),
             CUBE: ('new FrameBufferCubemap(Format.RGBA8888,4,4,true)', 'new FrameBufferCubemap(Format.RGB888,2,2,false,false)', 'new FrameBufferCubemap(Format.RGB888,2,2,true,true)')}
    sizes = {1: '{0},int,int,boolean', 2: '{0},int,int,boolean,boolean'}
    for owner, makes in kinds.items():
        for make in makes:
            sig = 'int,int,boolean' if owner == FLOATS else sizes[make.count(',')-2].format(FMT)
            for setup in SETUPS:
                yield owner, f'<init>({sig})', BEGIN+setup+safe(f'var f={make}; '+SHOWN)+DONE
            new = BEGIN+f'GLFrameBuffer f={make}; g.log=""; '
            for name in ('getWidth', 'getHeight', 'getFramebufferHandle', 'getDepthBufferHandle', 'getStencilBufferHandle'):
                yield GL, name+'()', new+f'g.log+=f.{name}();'+DONE
            for name in ('bind', 'begin', 'end', 'dispose'):
                yield GL, name+'()', new+f'f.{name}(); f.{name}();'+DONE
            yield GL, 'end(int,int,int,int)', new+'f.begin(); f.end(1,2,3,4);'+DONE
            yield GL, 'getColorBufferTexture()', BEGIN+f'var f={make}; var t=f.getColorBufferTexture(); g.log+=t.getWidth()+"/"+t.getHeight()+"/"+t.getTextureObjectHandle()+t.getMinFilter()+t.getMagFilter()+t.getUWrap()+t.getVWrap()+t.isManaged();'+DONE
            yield GL, 'getTextureAttachments()', BEGIN+f'var f={make}; g.log+=f.getTextureAttachments().size+"/"+(f.getTextureAttachments().first()==f.getColorBufferTexture());'+DONE
            yield GL, f'invalidateAllFrameBuffers({APP})', new+'var held=Gdx.app; Gdx.app=g.other(); GLFrameBuffer.invalidateAllFrameBuffers(held); '+SHOWN+' g.log+=GLFrameBuffer.getManagedStatus(); GLFrameBuffer.clearAllFrameBuffers(held); g.log+=GLFrameBuffer.getManagedStatus();'+DONE
            yield GL, f'clearAllFrameBuffers({APP})', new+'GLFrameBuffer.clearAllFrameBuffers(Gdx.app); GLFrameBuffer.invalidateAllFrameBuffers(Gdx.app); g.log+=GLFrameBuffer.getManagedStatus();'+DONE
            yield GL, 'getManagedStatus()', new+'g.log+=GLFrameBuffer.getManagedStatus(); f.dispose(); g.log+=GLFrameBuffer.getManagedStatus();'+DONE
            yield GL, 'getManagedStatus(java.lang.StringBuilder)', new+'g.log+=g.status();'+DONE
    yield GL, 'unbind()', BEGIN+'GLFrameBuffer.unbind();'+DONE
    yield FRAME, 'unbind()', BEGIN+'FrameBuffer.unbind();'+DONE
    for handle in (0, 1, 2):
        yield GL, 'getColorBufferHandle(int)', BEGIN+f'var f=new FrameBufferBuilder(4,4,2).addColorRenderBuffer(32856).addColorRenderBuffer(32849).build(); '+safe(f'g.log+=f.getColorBufferHandle({handle});')+DONE
    for owner, name in ((CUBE, 'nextSide'), (CUBE, 'getSide'), (CUBE, 'bind')):
        for start in ('', 'f.begin(); ', 'f.begin(); f.end(); '):
            for steps in (0, 1, 3, 7):
                yield owner, name+'()', BEGIN+f'var f={kinds[CUBE][0]}; g.log=""; {start}for (int i=0;i<{steps};i++) g.log+=f.nextSide()+","+f.getSide()+";"; '+(f'f.{name}(); ' if name == 'bind' else '')+'g.log+=f.getSide();'+DONE


BUFFERS = {'plain': COLOR, 'depth': COLOR+'.addBasicDepthRenderBuffer()', 'packed': COLOR+'.addBasicStencilDepthPackedRenderBuffer()', 'multi': '.addColorRenderBuffer(32856).addColorRenderBuffer(32856).addBasicDepthRenderBuffer()',
           'stencil': COLOR+'.addBasicStencilRenderBuffer()', 'targets': COLOR+COLOR+'.addDepthTextureAttachment(33190,5125)', 'three': COLOR+COLOR+COLOR, 'both': COLOR+'.addDepthTextureAttachment(33190,5125).addStencilTextureAttachment(36168,5121)'}


def transfers():
    for a, first in BUFFERS.items():
        for b, second in BUFFERS.items():
            samples = ',2' if a == 'multi' else ''
            if b == 'multi':
                continue
            make = BEGIN+f'g.align=4; var a=new FrameBufferBuilder(4,3{samples}){first}.build(); var b=new FrameBufferBuilder(4,3){second}.build(); g.log=""; '
            yield GL, f'transfer({GL})', make+'a.transfer(b); a.transfer(b);'+DONE
            for bits in (0x4000, 0x100, 0x4500, 0x400, 0):
                yield GL, f'transfer({GL},int)', make+f'a.transfer(b,{bits});'+DONE
    small = BEGIN+f'var a=new FrameBufferBuilder(4,3){COLOR}.build(); var b=new FrameBufferBuilder(SIZE){COLOR}.build(); g.log=""; '
    for size in ('5,3', '4,4'):
        yield GL, f'transfer({GL},int)', small.replace('SIZE', size)+safe('a.transfer(b,16384);')+DONE
        yield GL, f'transfer({GL})', small.replace('SIZE', size)+safe('a.transfer(b);')+DONE


def screens():
    area = ('0,0,3,2', '1,2,4,4', '5,1,1,3', '0,0,5,7')
    show = 'g.log+=r.getRegionX()+"/"+r.getRegionY()+"/"+r.getRegionWidth()+"/"+r.getRegionHeight()+"/"+r.getTexture().getWidth()+"/"+r.getTexture().getHeight()+r.isFlipY();'
    yield SCREEN, 'getFrameBufferTexture()', BEGIN+'var r=ScreenUtils.getFrameBufferTexture(); '+show+DONE
    for flip in ('true', 'false'):
        yield SCREEN, 'getFrameBufferPixels(boolean)', BEGIN+f'g.list(ScreenUtils.getFrameBufferPixels({flip}));'+DONE
        for args in area:
            yield SCREEN, 'getFrameBufferPixels(int,int,int,int,boolean)', BEGIN+f'g.list(ScreenUtils.getFrameBufferPixels({args},{flip}));'+DONE
    for args in area:
        yield SCREEN, 'getFrameBufferTexture(int,int,int,int)', BEGIN+f'var r=ScreenUtils.getFrameBufferTexture({args}); '+show+DONE
        yield SCREEN, 'getFrameBufferPixmap(int,int,int,int)', BEGIN+f'g.log+=g.pix(ScreenUtils.getFrameBufferPixmap({args}));'+DONE


GUILLOTINE, SKYLINE = 'new GuillotineStrategy()', 'new SkylineStrategy()'
SIZES = ((5, 4), (3, 3), (9, 2), (2, 9), (7, 7), (1, 1), (12, 5), (6, 6), (4, 8), (3, 12), (10, 10), (5, 5))


def nine(marks, name='p'):
    """A 9 by 8 image whose border holds black marks."""
    return ('var p=new Pixmap(9,8,Format.RGBA8888); p.setBlending(Blending.None); p.setColor(0x336699ff); p.fillRectangle(1,1,7,6); p.setColor(0x000000ff); '
            + ''.join(f'p.drawLine({mark}); ' for mark in marks)).replace('p.', f'{name}.').replace('var p=', f'var {name}=')


NINES = {'all': ('2,0,4,0', '0,3,0,4', '3,7,5,7', '8,2,8,3'), 'none': (), 'splits': ('1,0,2,0', '0,1,0,1'), 'same': ('2,0,4,0', '0,3,0,4', '2,7,4,7', '8,3,8,4'),
         'across': ('3,0,5,0',), 'down': ('0,2,0,3',), 'pads': ('2,7,6,7',), 'padsdown': ('8,1,8,5',), 'full': ('1,0,7,0', '0,1,0,6', '1,7,7,7', '8,1,8,6')}
PLACE = 'g.log+=r.getX()+","+r.getY()+","+r.getWidth()+","+r.getHeight()+" on "+k.getPages().size+";"; '


def packers():
    for strategy in (GUILLOTINE, SKYLINE):
        owner = PACKER+'$'+strategy[4:-2]
        for border, padding in (('false', 0), ('false', 2), ('true', 1), ('true', 2)):
            for size in ('16,16', '24,14'):
                make = BEGIN+f'var k=new PixmapPacker({size},Format.RGBA8888,{padding},{border},{strategy}); '
                run = make+''.join(safe(f'var r=k.pack("n{i}",g.image({w},{h},Format.{("RGBA8888", "RGB565")[i % 2]})); '+PLACE) for i, (w, h) in enumerate(SIZES))
                show = 'for (int i=0;i<k.getPages().size;i++) g.show(k.getPages().get(i).getPixmap().getPixels());'+DONE
                yield PACKER, f'<init>(int,int,{FMT},int,boolean,{STRATEGY})', make+'g.log+=k.getPageWidth()+"/"+k.getPadding()+k.getDuplicateBorder();'+DONE
                yield PACKER, f'pack({S},{PIX})', run+show
                for who in (owner, STRATEGY):
                    yield who, f'pack({PACKER},{S},{PACKER}$Bounds)', make+f'PackStrategy s={strategy}; '+''.join(safe(f'var b=new Bounds(0,0,{w},{h}); var q=s.pack(k,null,b); g.log+=b.x+","+b.y+","+b.width+","+b.height+" on "+k.getPages().size+(q==k.getPages().peek())+";";') for w, h in SIZES)+DONE
        for who in (PACKER, owner, STRATEGY):
            call = f'new PixmapPacker(9,9,Format.Alpha,0,false,{strategy})' if who == PACKER else strategy
            kind = 'PackStrategy s' if who == STRATEGY else 'var s'
            yield who, f'sort({ARRAY})', BEGIN+f'{kind}={call}; var a=g.pixmaps(); s.sort(a); for (int i=0;i<a.size;i++) g.log+=a.get(i).getWidth()+"x"+a.get(i).getHeight()+" "; s.sort(a);'+DONE
        yield owner, '<init>()', BEGIN+f'g.log+={strategy}!=null;'+DONE
    strips = ('false,false', 'true,false', 'false,true', 'true,true')
    drawn = ('p.drawPixel(2,3,-1); p.drawPixel(4,5,0x80);', 'p.drawPixel(0,0,1);', 'p.drawPixel(6,7,0xff);', '')
    for strip in strips:
        for draw in drawn:
            for strategy in (GUILLOTINE, SKYLINE):
                make = BEGIN+f'var k=new PixmapPacker(20,20,Format.RGBA8888,1,false,{strip},{strategy}); var p=new Pixmap(7,8,Format.RGBA8888); p.setBlending(Blending.None); {draw} '
                yield PACKER, f'<init>(int,int,{FMT},int,boolean,boolean,boolean,{STRATEGY})', make+safe('var r=k.pack(p); '+PLACE+' g.log+=r.offsetX+","+r.offsetY+","+r.originalWidth+","+r.originalHeight; g.show(k.getPages().first().getPixmap().getPixels());')+DONE
                if draw:
                    yield PACKER, f'generateTextureAtlas({FILTER},{FILTER},boolean)', make+'k.pack("a",p); var a=k.generateTextureAtlas(TextureFilter.Nearest,TextureFilter.Linear,false); g.log+=g.atlas(a); k.dispose();'+DONE
    new = BEGIN+'var k=new PixmapPacker(32,24,Format.RGBA8888,1,false); '
    yield PACKER, f'<init>(int,int,{FMT},int,boolean)', new+'k.pack("a",g.image(3,3,Format.RGB888)); var r=k.getRect("a"); '+PLACE+DONE
    for name, value in {'PageWidth': 40, 'PageHeight': 41, 'PageFormat': 'Format.RGB888', 'Padding': 3, 'DuplicateBorder': 'true', 'PackToTexture': 'true'}.items():
        kind = {'PageFormat': FMT, 'DuplicateBorder': 'boolean', 'PackToTexture': 'boolean'}.get(name, 'int')
        yield PACKER, f'get{name}()', new+f'g.log+=k.get{name}();'+DONE
        yield PACKER, f'set{name}({kind})', new+f'k.pack(g.image(5,5,Format.RGB565)); k.set{name}({value}); g.log+=k.get{name}(); '+safe('var r=k.pack(g.image(30,20,Format.RGBA8888)); '+PLACE)+' g.log+=g.pix(k.getPages().peek().getPixmap());'+DONE
    clear = new+'k.setTransparentColor(new Color(1,0.5f,0.25f,0.5f)); '
    yield PACKER, 'getTransparentColor()', clear+'g.log+=k.getTransparentColor()+"/"+(k.getTransparentColor()==k.getTransparentColor());'+DONE
    yield PACKER, f'setTransparentColor({G}Color)', clear+'k.pack(g.image(3,3,Format.RGBA8888)); g.show(k.getPages().first().getPixmap().getPixels());'+DONE
    yield PACKER, f'pack({PIX})', new+'var r=k.pack(g.image(4,5,Format.RGBA8888)); '+PLACE+' g.log+=(r.page==k.getPages().first())+"/"+k.getPages().first().getRects().size;'+DONE
    for body in ('k.pack("a",g.image(2,2,Format.Alpha)); k.pack("a",g.image(2,2,Format.Alpha));', 'k.pack(g.image(33,2,Format.Alpha));', 'k.pack("big",g.image(3,25,Format.Alpha));', 'k.pack("big.9",g.image(37,3,Format.Alpha));', 'k.pack(g.image(32,24,Format.Alpha));'):
        yield PACKER, f'pack({PIX})' if 'pack(g' in body else f'pack({S},{PIX})', new+safe(body)+DONE
    yield PACKER, 'dispose()', new+'k.pack("a",g.image(2,2,Format.Alpha)); k.dispose(); g.log+=k.getPages().first().getPixmap().isDisposed()+"/"+(k.pack(g.image(2,2,Format.Alpha))==null);'+DONE
    two = new+'k.pack("run_1",g.image(20,20,Format.RGBA8888)); k.pack("run_12",g.image(21,20,Format.RGBA8888)); k.pack("a_b",g.image(4,4,Format.RGB565)); k.pack("_7",g.image(2,2,Format.Alpha)); k.pack(g.image(3,3,Format.RGBA8888)); '
    for name in ('run_1', 'run_12', 'a_b', 'none'):
        yield PACKER, f'getRect({S})', two+f'var r=k.getRect("{name}"); if (r==null) g.log+="none"; else {{ {PLACE} }}'+DONE
        yield PACKER, f'getPage({S})', two+f'var q=k.getPage("{name}"); g.log+=q==null ? "none" : q.getRects().size+"/"+(q==k.getPages().first());'+DONE
        yield PACKER, f'getPageIndex({S})', two+f'g.log+=k.getPageIndex("{name}");'+DONE
    yield PACKER, 'getPages()', two+'g.log+=k.getPages().size+"/"+(k.getPages()==k.getPages());'+DONE
    filters = 'TextureFilter.Nearest,TextureFilter.Linear'
    for mips in ('false', 'true'):
        yield PACKER, f'generateTextureAtlas({FILTER},{FILTER},boolean)', two+f'var a=k.generateTextureAtlas({filters},{mips}); g.log+=g.atlas(a);'+DONE
        yield PACKER, f'updatePageTextures({FILTER},{FILTER},boolean)', two+f'g.log=""; k.updatePageTextures({filters},{mips}); k.updatePageTextures({filters},{mips}); k.pack(g.image(1,1,Format.Alpha)); k.updatePageTextures({filters},{mips}); g.log+=k.getPages().first().getTexture().getMinFilter();'+DONE
        for indexes in ('', ',true', ',false'):
            yield PACKER, f'updateTextureAtlas({ATLAS},{FILTER},{FILTER},boolean{",boolean" if indexes else ""})', two+f'var a=new TextureAtlas(); k.updateTextureAtlas(a,{filters},{mips}{indexes}); g.log+=g.atlas(a); k.updateTextureAtlas(a,{filters},{mips}{indexes}); k.pack("more_3",g.image(2,2,Format.RGB565)); k.updateTextureAtlas(a,{filters},{mips}{indexes}); g.log+=g.atlas(a);'+DONE
        yield PACKER, f'updateTextureRegions({ARRAY},{FILTER},{FILTER},boolean)', two+f'var a=new Array<TextureRegion>(); k.updateTextureRegions(a,{filters},{mips}); k.updateTextureRegions(a,{filters},{mips}); for (int i=0;i<a.size;i++) g.log+=a.get(i).getRegionWidth()+"/"+a.get(i).getRegionHeight()+"/"+(a.get(i).getTexture()==k.getPages().first().getTexture())+";";'+DONE
    for name in ('_3', 'a_', 'a_03', 'a_1_2', 'a b_2', 'a_2147483647', 'a_2147483648', 'x_1y', 'é_5'):
        yield PACKER, f'generateTextureAtlas({FILTER},{FILTER},boolean)', new+f'k.pack("{name}",g.image(2,2,Format.Alpha)); '+safe(f'g.log+=g.atlas(k.generateTextureAtlas({filters},false));')+DONE
    for to in ('true', 'false'):
        for border in ('true', 'false'):
            yield PACKER, 'setPackToTexture(boolean)', new+f'k.setPackToTexture({to}); k.setDuplicateBorder({border}); k.pack(g.image(3,3,Format.RGB565)); k.updatePageTextures({filters},false); g.log=""; var r=k.pack(g.image(4,2,Format.RGB888)); {PLACE} g.log+=k.getPages().first().updateTexture({filters},false);'+DONE
    for marks in NINES.values():
        body = new+nine(marks)+safe('var r=k.pack("a.b.9",p); '+PLACE+' g.log+=r.originalWidth+","+r.originalHeight+(k.getRect("a")==r); g.whole(r.splits); g.whole(r.pads); g.show(k.getPages().first().getPixmap().getPixels()); g.log+=g.atlas(k.generateTextureAtlas('+filters+',false));')+DONE
        yield PACKER, f'pack({S},{PIX})', body
        yield RECT, 'splits', body
        yield RECT, 'pads', body
    rect = BEGIN+f'var k=new PixmapPacker(20,20,Format.RGBA8888,1,false,true,true,{SKYLINE}); var p=new Pixmap(7,8,Format.RGBA8888); p.drawPixel(2,3,-1); p.drawPixel(5,4,-1); k.pack("z",p); var r=k.pack("a",p); '
    for name in ('offsetX', 'offsetY', 'originalWidth', 'originalHeight', 'getX()', 'getY()', 'getWidth()', 'getHeight()'):
        yield RECT, name, rect+f'g.log+=r.{name};'+DONE
    yield RECT, 'page', rect+'g.log+=(r.page==k.getPage("a"))+"/"+r.page.getRects().size;'+DONE
    yield RECT, 'bounds', rect+'g.log+=r.bounds.x+","+r.bounds.y+","+r.bounds.width+","+r.bounds.height; r.bounds.set(1,2,3,4); g.log+=r.getX()+r.getHeight();'+DONE
    page = new+'k.setTransparentColor(new Color(0.5f,1,0,1)); var q=g.fresh(k); '
    yield PAGE, f'<init>({PACKER})', page+'g.log+=g.pix(q.getPixmap())+q.getPixmap().getBlending()+(q.getTexture()==null)+k.getPages().size;'+DONE
    yield PAGE, 'getPixmap()', page+'g.log+=q.getPixmap()==q.getPixmap();'+DONE
    yield PAGE, 'getRects()', two+'var q=k.getPages().first(); g.log+=q.getRects().size+"/"+q.getRects().containsKey("run_1")+q.getRects().containsKey("a");'+DONE
    for member in ('getTexture()', f'updateTexture({FILTER},{FILTER},boolean)'):
        yield PAGE, member, page+f'g.log=""; g.log+=q.updateTexture({filters},true); g.log+=q.updateTexture({filters},true); var t=q.getTexture(); g.log+=t.getWidth()+"/"+t.getMagFilter()+q.getPixmap().isDisposed(); t.dispose(); g.log+=q.getPixmap().isDisposed();'+DONE


def saves():
    make = BEGIN+'var k=new PixmapPacker(24,16,Format.RGBA8888,1,false); k.pack("run_1",g.image(10,10,Format.RGBA8888)); k.pack("run_2",g.image(20,12,Format.RGB888)); k.pack(g.image(2,2,Format.Alpha)); '
    make += nine(NINES['all'])+'k.pack("box.9",p); '+nine(NINES['across'], 'q')+'k.pack("bar.9",q); var f=g.file("out.atlas",null); '
    show = 'g.log+=f.readString(); g.pages(f);'+DONE
    yield SAVE, '<init>()', BEGIN+'g.log+=new PixmapPackerIO()!=null;'+DONE
    yield SAVE, f'save({FILE},{PACKER})', make+safe('new PixmapPackerIO().save(f,k);')+show
    for fmt in ('CIM', 'PNG'):
        for indexes in ('true', 'false'):
            yield SAVE, f'save({FILE},{PACKER},{SAVE}$SaveParameters)', make+f'var s=new SaveParameters(); s.format=ImageFormat.{fmt}; s.minFilter=TextureFilter.MipMap; s.magFilter=TextureFilter.Linear; s.useIndexes={indexes}; '+safe('new PixmapPackerIO().save(f,k,s);')+show
    yield SAVE, f'save({FILE},{PACKER})', BEGIN+'var k=new PixmapPacker(24,16,Format.RGBA8888,1,false); k.pack(g.image(2,2,Format.Alpha)); var f=g.file("e.atlas",null); '+safe('new PixmapPackerIO().save(f,k);')+show


def leftovers():
    for args in ('0,0,1,1', '0.25f,0.5f,0.75f,1', '0.1f,0.9f,0.8f,0.2f', '0.5f,0.5f,0.625f,0.75f', '-0.5f,0,1.5f,2'):
        tell = 'g.log+=g.n(r.getU())+"/"+g.n(r.getV())+"/"+g.n(r.getU2())+"/"+g.n(r.getV2())+"/"+r.getRegionWidth()+"/"+r.getRegionHeight();'
        if '.' in args:
            yield REGION, f'<init>({G}Texture,float,float,float,float)', BEGIN+f'var t=new Texture(8,4,Format.Alpha); var r=new TextureRegion(t,{args}); '+tell+DONE
            yield REGION, 'setRegion(float,float,float,float)', BEGIN+f'var r=new TextureRegion(new Texture(8,4,Format.Alpha)); r.setRegion({args}); '+tell+DONE
    yield G+'g3d.attributes.CubemapAttribute', f'<init>(long,{G}Cubemap)', BEGIN+'var c=new Cubemap(2,2,2,Format.RGB565); var a=new CubemapAttribute(CubemapAttribute.EnvironmentMap,c); var d=a.textureDescription; g.log+=(d.texture==c)+"/"+(d.minFilter==null)+(d.magFilter==null)+(d.uWrap==null)+"/"+(((CubemapAttribute)a.copy()).textureDescription.texture==c);'+DONE
    yield L+'HdpiUtils', '<init>()', BEGIN+'g.log+=new HdpiUtils()!=null;'+DONE
    shader = 'var s=new ShaderProgram("attribute vec4 a_place;","uniform mat4 u_view;"); g.log=""; '
    yield SHADER, f'<init>({FILE},{FILE})', BEGIN+'var v=g.file("v.glsl","76657274"); var f=g.file("f.glsl","66726167"); var s=new ShaderProgram(v,f); g.log+=s.isCompiled()+s.getVertexShaderSource()+s.getFragmentShaderSource();'+DONE
    for size in (3, 4):
        for args in ('1,false', '2,true'):
            yield SHADER, f'setUniformMatrix{size}fv({S},java.nio.FloatBuffer,int,boolean)', BEGIN+shader+f'var b=BufferUtils.newFloatBuffer(32); b.put(1,2.5f); b.position(3); s.setUniformMatrix{size}fv("u_view",b,{args}); g.log+=b.position();'+DONE
    for args in ('3,5126,false,12', '4,5121,true,0'):
        yield SHADER, f'setVertexAttribute(int,int,int,boolean,int,java.nio.Buffer)', BEGIN+shader+f'var b=g.wrap(g.ramp(16)); s.setVertexAttribute(2,{args},b);'+DONE
        for name in ('a_place', 'a_none'):
            yield SHADER, f'setVertexAttribute({S},int,int,boolean,int,java.nio.Buffer)', BEGIN+shader+f'var b=g.wrap(g.ramp(16)); s.setVertexAttribute("{name}",{args},b);'+DONE
    owner = PROVIDER+'$FileTextureProvider'
    makes = {'': '', f'{FILTER},{FILTER},{WRAP},{WRAP},boolean': 'TextureFilter.Nearest,TextureFilter.MipMap,TextureWrap.MirroredRepeat,TextureWrap.ClampToEdge,true'}
    for sig, args in makes.items():
        for who, kind in ((owner, 'var'), (PROVIDER, 'TextureProvider')):
            body = BEGIN+f'g.serve(); g.file("t.png","{IMAGES["rgba"]}"); {kind} p=new FileTextureProvider({args}); var t=p.load("t.png"); g.log+=t.getWidth()+"/"+t.getMinFilter()+t.getMagFilter()+t.getUWrap()+t.getVWrap();'+DONE
            yield who, f'load({S})', body
        yield owner, f'<init>({sig})', body
        yield owner, f'load({S})', BEGIN+f'g.serve(); var p=new FileTextureProvider({args}); '+safe('p.load("none.png");')+DONE


def fixtures():
    for group in (builders, frames, transfers, screens, packers, saves, leftovers):
        yield from group()


PACK = 'new PixmapPacker(9,9,Format.Alpha,0,false)'
INSTANCES = {'GLFrameBuffer': 'new FrameBuffer(Format.Alpha,1,1,false)', 'FrameBuffer': 'new FloatFrameBuffer(1,1,false)', 'FloatFrameBuffer': 'new FloatFrameBuffer(1,1,false)', 'FrameBufferCubemap': 'new FrameBufferCubemap(Format.Alpha,1,1,false)',
             'GLFrameBufferBuilder': 'new FrameBufferBuilder(1,1)', 'FrameBufferBuilder': 'new FrameBufferBuilder(1,1)', 'FloatFrameBufferBuilder': 'new FloatFrameBufferBuilder(1,1)', 'FrameBufferCubemapBuilder': 'new FrameBufferCubemapBuilder(1,1)',
             'TextureProvider': 'new FileTextureProvider()', 'FileTextureProvider': 'new FileTextureProvider()', 'PixmapPacker': PACK, 'PixmapPackerPage': f'g.fresh({PACK})',
             'PixmapPackerRectangle': PACK+'.pack(g.image(1,1,Format.Alpha))', 'PackStrategy': SKYLINE, 'GuillotineStrategy': GUILLOTINE, 'SkylineStrategy': SKYLINE, 'PixmapPackerIO': 'new PixmapPackerIO()'}


def cases():
    for i, (owner, member, _) in enumerate(fixtures()):
        yield owner, member, f'frameCase{i}()'
    for name in INSTANCES:
        yield (FRAMES | PACKERS)[name], TYPE, f'frame{name}Type()'


def type_checks():
    return (row for row in cases() if row[1] == TYPE)


def ts(body):
    body = body.replace('GLFrameBuffer f=', 'const f:GLFrameBuffer=')
    for name in ('PackStrategy s', 'TextureProvider p'):
        kind, _, value = name.partition(' ')
        body = body.replace(name+'=', f'const {value}:{kind}=')
    return convert(body).replace('((CubemapAttribute)a.copy())', '(a.copy() as CubemapAttribute)').replace('(CubemapAttribute)a.copy()', 'a.copy()').replace('new Array<', 'new GdxArray<')


def helpers(language):
    java = language == 'java'
    for name, value in INSTANCES.items():
        if java:
            test = (lambda v: f'g.isPage({v})') if name == 'PixmapPackerPage' else lambda v: f'{v} instanceof {name}'
            yield f'static Object frame{name}Type() {{ {BEGIN}Object v={value}; Object w=new Color();{DONE[:-len("return g.out();")]} return {test('v')} && !({test('w')}); }}\n'
        else:
            yield f'function frame{name}Type():any {{ {ts(BEGIN)}const v:unknown={ts(value)}; const type:any={name};{DONE[:-len("return g.out();")]} return ClassReflection.isInstance(type,v) && !ClassReflection.isInstance(type,new Color()); }}\n'
    for i, (_, _, body) in enumerate(fixtures()):
        yield f'static Object frameCase{i}() {{ {body} }}\n' if java else f'function frameCase{i}():any {{ {ts(body)} }}\n'


JAVA = r"""package probes;
import com.badlogic.gdx.files.FileHandle;
import com.badlogic.gdx.graphics.*;
import com.badlogic.gdx.graphics.g2d.*;
import com.badlogic.gdx.graphics.glutils.*;
import com.badlogic.gdx.graphics.Pixmap.Format;
import com.badlogic.gdx.utils.Array;
public final class FrameTrace extends PixTrace {
    /** The fields of a builder are protected. */
    public static final class Peek extends GLFrameBuffer.GLFrameBufferBuilder<FrameBuffer> {
        Peek(int w, int h) { super(w, h); }
        Peek(int w, int h, int samples) { super(w, h, samples); }
        public FrameBuffer build() { return null; }
        Object at(int i) {
            switch (i) {
            case 0: return width; case 1: return height; case 2: return samples;
            case 3: return textureAttachmentSpecs.size; case 4: return colorRenderBufferSpecs.size;
            case 5: return stencilRenderBufferSpec != null; case 6: return depthRenderBufferSpec != null; case 7: return packedStencilDepthRenderBufferSpec != null;
            case 8: return hasStencilRenderBuffer; case 9: return hasDepthRenderBuffer; default: return hasPackedStencilDepthRenderBuffer;
            }
        }
    }
    private java.io.PrintStream print;
    /** The packer prints the address of an array for some images. */
    @Override public void begin() { super.begin(); print = System.out; System.setOut(new java.io.PrintStream(java.io.OutputStream.nullOutputStream())); }
    @Override public void end() { super.end(); System.setOut(print); }
    public PixmapPacker.Page fresh(PixmapPacker k) { return new PixmapPacker.Page(k); }
    public boolean isPage(Object v) { return v instanceof PixmapPacker.Page; }
    public Peek peek(int w, int h, int samples) { return samples == 0 ? new Peek(w, h) : new Peek(w, h, samples); }
    public String field(Peek b, int at) { return "" + b.at(at); }
    public String status() { StringBuilder text = new StringBuilder("now "); return "" + (GLFrameBuffer.getManagedStatus(text) == text) + text; }
    public void list(byte[] data) { for (byte b : data) log += b + " "; }
    public void whole(int[] data) { if (data == null) log += "none;"; else for (int i : data) log += i + ","; }
    public Array<Pixmap> pixmaps() { Array<Pixmap> out = new Array<>(); int[] w = {5, 3, 9, 3, 1, 6}, h = {4, 8, 2, 7, 1, 6}; for (int i = 0; i < 6; i++) out.add(new Pixmap(w[i], h[i], Format.Alpha)); return out; }
    public String atlas(TextureAtlas a) {
        String out = "{" + a.getTextures().size;
        for (TextureAtlas.AtlasRegion r : a.getRegions()) {
            out += ";" + r.name + "#" + r.index + ":" + r.getRegionX() + "," + r.getRegionY() + "," + r.getRegionWidth() + "," + r.getRegionHeight() + "/" + r.offsetX + "," + r.offsetY + "," + r.originalWidth + "," + r.originalHeight + "," + r.packedWidth + a.getTextures().contains(r.getTexture());
            if (r.names != null) for (int i = 0; i < r.names.length; i++) { out += r.names[i]; int[] v = r.values[i]; if (v != null) for (int n : v) out += n + ","; }
        }
        return out + "}";
    }
    public void pages(FileHandle f) { for (int i = 1; i < 4; i++) for (String end : new String[] {"png", "cim"}) { FileHandle p = f.sibling(f.nameWithoutExtension() + "_" + i + "." + end); if (p.exists()) log += p.name() + pix(end.equals("cim") ? PixmapIO.readCIM(p) : new Pixmap(p)); } }
}
"""

TS = r"""
export class FrameTrace extends PixTrace {
    peek(w:number,h:number,samples:number):any { return samples===0 ? new FrameBufferBuilder(w,h) : new FrameBufferBuilder(w,h,samples); }
    field(b:any,at:number):string { return ""+[b.width,b.height,b.samples,b.textureAttachmentSpecs.size,b.colorRenderBufferSpecs.size,b.stencilRenderBufferSpec!==null,b.depthRenderBufferSpec!==null,b.packedStencilDepthRenderBufferSpec!==null,b.hasStencilRenderBuffer,b.hasDepthRenderBuffer,b.hasPackedStencilDepthRenderBuffer][at]; }
    isPage(v:any):boolean { return ClassReflection.isInstance(FreshPage as any,v); }
    fresh(k:any):any { return new FreshPage(k); }
    status():string { let text="now "; const builder={append(more:any){ text+=more; return builder; }}; return ""+(GLFrameBuffer.getManagedStatus(builder)===builder)+text; }
    list(data:number[]):void { for(const b of data) this.log+=b+" "; }
    whole(data:any):void { if(data===null) this.log+="none;"; else for(const i of data) this.log+=i+","; }
    pixmaps():any { const out:any=new FrameList<Pixmap>(), w=[5,3,9,3,1,6], h=[4,8,2,7,1,6]; for(let i=0;i<6;i++) out.add(new Pixmap(w[i],h[i],FrameFormat.Alpha)); return out; }
    real(v:number):string { return Number.isInteger(v) ? v+".0" : ""+v; }
    atlas(a:any):string {
        let out="{"+a.getTextures().size;
        for(let at=0;at<a.getRegions().size;at++) {
            const r=a.getRegions().get(at);
            out+=";"+r.name+"#"+r.index+":"+r.getRegionX()+","+r.getRegionY()+","+r.getRegionWidth()+","+r.getRegionHeight()+"/"+this.real(r.offsetX)+","+this.real(r.offsetY)+","+r.originalWidth+","+r.originalHeight+","+r.packedWidth+a.getTextures().contains(r.getTexture());
            if(r.names!==null) for(let i=0;i<r.names.length;i++) { out+=r.names[i]; const v=r.values[i]; if(v!==null) for(const n of v) out+=n+","; }
        }
        return out+"}";
    }
    pages(f:any):void { for(let i=1;i<4;i++) for(const end of ["png","cim"]) { const p=f.sibling(f.nameWithoutExtension()+"_"+i+"."+end); if(p.exists()) this.log+=p.name()+this.pix(end==="cim" ? PixmapIO.readCIM(p) : new Pixmap(p)); } }
}
"""


def imports(directory):
    directory = Path(directory)
    (directory/'fixture/FrameTrace.java').write_text(JAVA)
    M = f'"{ROOT}/modules/gdx/'
    trace = directory/'gl-trace.ts'
    head = f'import {{Array as FrameList}} from {M}collections.c";\nimport {{GLFrameBuffer, FrameBufferBuilder}} from {M}framebuffers.c";\nimport {{Page as FreshPage}} from {M}pixmap_packer.c";\nimport {{Format as FrameFormat}} from {M}contracts.c";\n'
    trace.write_text(head+trace.read_text()+TS)
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.FrameTrace gl-trace.ts\n')
    names = [n.replace('$', '.') for n in (*FRAMES.values(), *PACKERS.values()) if n not in (PAGE, SCREEN)]
    java = 'import probes.FrameTrace;\n'+''.join(f'import {n};\n' for n in names)
    frames = ', '.join(FRAMES)
    return java, f'import {{FrameTrace}} from "./gl-trace.ts";\nimport {{{frames}}} from {M}framebuffers.c";\nimport {{{", ".join(PACKERS).replace("PixmapPackerPage", "Page as PixmapPackerPage")}}} from {M}pixmap_packer.c";\n'
