"""Pixmaps, image files, texture data and the textures made from them, on the JVM and ZX.
PixTrace records every graphics call with its bytes, and keeps files in a new directory."""
import gzip
import re
import struct
import zlib
from pathlib import Path

from label_cases import ts as convert
from type_cases import TYPE

ROOT = Path(__file__).resolve().parents[3]
G = 'com.badlogic.gdx.graphics.'
L = G+'glutils.'
RAW = G+'g2d.Gdx2DPixmap'
PIX, IO, PNG = G+'Pixmap', G+'PixmapIO', G+'PixmapIO$PNG'
FMT = PIX+'$Format'
HEARD = PIX+'$DownloadPixmapResponseListener'
DATA, CUBE, ARRAY, VOLUME = (G+n+'Data' for n in ('Texture', 'Cubemap', 'TextureArray', 'Texture3D'))
ETC, ETCD = L+'ETC1', L+'ETC1$ETC1Data'
FILE = 'com.badlogic.gdx.files.FileHandle'
APP = 'com.badlogic.gdx.Application'
WRAP = G+'Texture$TextureWrap'
SIDE = G+'Cubemap$CubemapSide'
BYTES = 'java.nio.ByteBuffer'
S = 'java.lang.String'
START = 'var g=new PixTrace(); g.begin(); '
END = ' g.end(); return g.out();'
FAIL = 'catch(Exception e) { g.log+="!"+g.fault(e); }'
PIXMAPS = {n: G+n for n in ('Pixmap', 'PixmapIO', 'TextureData', 'CubemapData', 'TextureArrayData', 'Texture3DData')}
PIXMAPS |= {'Gdx2DPixmap': RAW, 'DownloadPixmapResponseListener': HEARD, 'PNG': PNG, 'ETC1Data': ETCD}
PIXMAPS |= {n: L+n for n in ('PixmapTextureData', 'FileTextureData', 'FloatTextureData', 'MipMapTextureData', 'MipMapGenerator', 'ETC1', 'ETC1TextureData', 'KTXTextureData', 'FacedCubemapData', 'FileTextureArrayData', 'CustomTexture3DData', 'GLVersion')}
TEXTURES = {n: G+n for n in ('Cubemap', 'TextureArray', 'Texture3D')}
FORMATS = ('Alpha', 'Intensity', 'LuminanceAlpha', 'RGB565', 'RGBA4444', 'RGB888', 'RGBA8888')
COLORS = ('0xff8040ff', '0x10e030c0', '0x204060a0', '0x80ff0000')


def safe(body):
    return f'try {{ {body} }} {FAIL} '


def raw_pixmaps():
    ints = lambda n: '('+','.join(['int']*n)+')'
    for code in range(1, 7):
        make = START+f'var p=new Gdx2DPixmap(9,7,{code}); p.clear(0x3366ccff); '
        show = 'g.show(p.getPixels());'+END
        yield '<init>'+ints(3), make+'g.log+=p.getWidth()+"/"+p.getHeight()+"/"+p.getFormat();'+END
        for name in ('getWidth', 'getHeight', 'getFormat', 'getGLInternalFormat', 'getGLFormat', 'getGLType', 'getFormatString'):
            yield name+'()', make+f'g.log+=p.{name}();'+END
        yield f'newPixmap{ints(3)}', START+f'var p=Gdx2DPixmap.newPixmap(3,2,{code}); p.clear(-1); g.log+=p.getFormatString(); '+show
        shapes = [('clear', 1, ('',)),
                  ('setPixel', 3, ('0,0,', '8,6,', '9,3,', '-1,2,', '4,7,', '4,5,')),
                  ('drawLine', 5, ('0,0,8,6,', '8,1,0,5,', '3,-4,3,20,', '-5,2,12,3,', '2,2,2,2,', '7,6,6,0,')),
                  ('drawRect', 5, ('1,1,5,4,', '-2,-1,20,5,', '4,4,0,0,', '6,5,8,8,', '2,2,1,1,')),
                  ('fillRect', 5, ('1,1,5,4,', '-2,-1,5,5,', '4,4,0,2,', '6,5,8,8,', '3,3,-2,2,')),
                  ('drawCircle', 4, ('4,3,3,', '4,3,0,', '0,0,5,', '8,6,2,', '4,3,1,', '4,3,-2,')),
                  ('fillCircle', 4, ('4,3,3,', '4,3,0,', '0,0,5,', '8,6,2,', '4,3,1,')),
                  ('fillTriangle', 7, ('0,0,8,0,4,6,', '1,5,7,2,3,-3,', '4,1,4,1,4,1,', '-5,3,12,3,4,9,', '2,2,6,2,2,5,', '8,6,0,3,8,0,'))]
        for name, count, places in shapes:
            for blend in (0, 1):
                for at, place in enumerate(places):
                    color = COLORS[(at+blend) % 4]
                    yield name+ints(count), make+f'p.setBlend({blend}); p.{name}({place}{color}); '+show
        for blend in (0, 1):
            yield 'setBlend(int)', make+f'p.setBlend({blend}); for (int i=0;i<7;i++) p.setPixel(i,1,0x20406000+i*42); '+show
        yield 'getPixel(int,int)', make+'p.setPixel(2,3,0x12345678); for (int i=-1;i<9;i++) g.log+=g.hex(p.getPixel(i,3))+","; g.log+=g.hex(p.getPixel(3,7))+","+g.hex(p.getPixel(2,-1));'+END
        yield 'getPixels()', make+'var b=p.getPixels(); g.log+=b.capacity()+"/"+b.position()+"/"+b.limit(); b.put(3,g.byteOf(77)); '+show
        source = 'var s=new Gdx2DPixmap(5,4,CODE); s.clear(0x10203040); for (int i=0;i<20;i++) s.setPixel(i%5,i/5,i*0x0a1b2c3d+0x55); '
        for other in range(1, 7):
            for args in ('0,0,2,1,5,4', '1,1,-1,-2,4,3', '-1,-1,7,5,9,9'):
                yield f'drawPixmap({RAW},{",".join(["int"]*6)})', make+source.replace('CODE', str(other))+f'p.setBlend({other%2}); p.drawPixmap(s,{args}); '+show
        for scale in (0, 1):
            for args in ('0,0,5,4,0,0,9,7', '1,1,3,2,2,2,2,2', '0,0,5,4,-3,-2,12,12', '-1,0,4,4,0,0,7,3', '2,1,3,3,4,4,3,3'):
                for blend in (0, 1):
                    yield f'drawPixmap({RAW},{",".join(["int"]*8)})', make+source.replace('CODE', str(code % 6+1))+f'p.setScale({scale}); p.setBlend({blend}); p.drawPixmap(s,{args}); '+show
            yield 'setScale(int)', make+source.replace('CODE', str(code))+f'p.setScale({scale}); p.setBlend(0); p.drawPixmap(s,0,0,5,4,0,0,9,7); '+show
        yield 'drawPixmap('+RAW+',int,int,int,int,int,int)', make+'p.setPixel(1,1,-1); p.drawPixmap(p,0,0,3,3,4,4); '+show
        yield f'<init>({BYTES},long[])', START+f'var p=g.twin(4,3,{code}); g.log+=p.getWidth()+"/"+p.getHeight()+"/"+p.getFormat();'+END
        read = 'g.log+=p.getWidth()+"/"+p.getHeight()+"/"+p.getFormat(); '
        for name in ('rgb', 'rgba'):
            yield '<init>(byte[],int,int,int)', START+f'var d=g.data("{IMAGES[name]}"); '+safe(f'var p=new Gdx2DPixmap(d,0,d.length,{code}); '+read+'g.show(p.getPixels());')+END
            yield f'<init>({BYTES},int,int,int)', START+f'var d=g.wrap(g.data("0102{IMAGES[name]}")); '+safe(f'var p=new Gdx2DPixmap(d,2,d.capacity()-2,{code}); '+read+'g.show(p.getPixels());')+END
            yield '<init>(java.io.InputStream,int)', START+safe(f'var p=new Gdx2DPixmap(g.input("{IMAGES[name]}"),{code}); '+read+'g.show(p.getPixels());')+END
            yield 'newPixmap(java.io.InputStream,int)', START+f'var p=Gdx2DPixmap.newPixmap(g.input("{IMAGES[name]}"),{code}); '+read+show
    for code in (0, 7):
        yield '<init>(int,int,int)', START+safe(f'new Gdx2DPixmap(4,4,{code});')+END
    for body in ('Gdx2DPixmap.newPixmap(g.input("0011"),4)==null', 'Gdx2DPixmap.newPixmap(4,4,0)==null'):
        yield 'newPixmap(java.io.InputStream,int)' if 'input' in body else 'newPixmap(int,int,int)', START+f'g.log+={body};'+END
    yield 'getFailureReason()', START+safe('var d=g.data("0011"); new Gdx2DPixmap(d,0,2,0);')+'g.log+=Gdx2DPixmap.getFailureReason();'+END
    yield 'dispose()', START+'var p=new Gdx2DPixmap(4,4,4); g.log+=p.getWidth(); p.dispose();'+END


def png(kind, bits, rows, extra=b'', width=5, interlace=0):
    def chunk(name, data):
        return struct.pack('>I', len(data))+name+data+struct.pack('>I', zlib.crc32(name+data))
    head = struct.pack('>IIBBBBB', width, len(rows), bits, kind, 0, 0, interlace)
    return (b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR', head)+extra+chunk(b'IDAT', zlib.compress(b''.join(bytes([i % 5])+row for i, row in enumerate(rows))))+chunk(b'IEND', b'')).hex()


def part(name, data):
    return struct.pack('>I', len(data))+name+data+struct.pack('>I', zlib.crc32(name+data))


def line(row, count):
    return bytes((row*37+i*29+i*i*3) % 256 for i in range(count))


def bmp(bits, flip=False):
    width, height = 5, 3
    size = (width*bits//8+3)//4*4
    table = b''.join(bytes((i, 255-i, i*3 % 256, 0)) for i in range(256)) if bits == 8 else b''
    start = 54+len(table)
    body = b''.join(line(y, width*bits//8).ljust(size, b'\0') for y in range(height))
    info = struct.pack('<IiiHHIIiiII', 40, width, -height if flip else height, 1, bits, 0, len(body), 2835, 2835, len(table)//4, 0)
    return (b'BM'+struct.pack('<IHHI', start+len(body), 0, 0, start)+info+table+body).hex()


PALETTE = part(b'PLTE', bytes((i*16, 255-i*9, i*5) [j] for i in range(16) for j in range(3)))
IMAGES = {
    'rgb': png(2, 8, [line(y, 15) for y in range(6)]),
    'rgba': png(6, 8, [line(y, 20) for y in range(6)]),
    'gray': png(0, 8, [line(y, 5) for y in range(4)]),
    'gray1': png(0, 1, [bytes([y*53 % 256]) for y in range(3)]),
    'gray4': png(0, 4, [line(y, 3) for y in range(3)]),
    'grayalpha': png(4, 8, [line(y, 10) for y in range(5)]),
    'palette': png(3, 4, [bytes((0x12, 0x34, 0x50)), bytes((0x10, 0x2f, 0x10))], PALETTE),
    'clear': png(3, 4, [bytes((0x12, 0x34, 0x50)), bytes((0x10, 0x2f, 0x10))], PALETTE+part(b'tRNS', bytes((0, 80, 160)))),
    'key': png(2, 8, [bytes(15), line(1, 15)], part(b'tRNS', bytes(6))),
    'deep': png(2, 16, [line(y, 30) for y in range(3)]),
    'bmp24': bmp(24), 'bmp32': bmp(32), 'bmp8': bmp(8), 'bmpflip': bmp(24, True),
}
SHORT = {'empty': '', 'text': '68656c6c6f', 'head': IMAGES['rgb'][:16], 'cut': IMAGES['rgb'][:80]}


def pixmaps():
    ints = lambda n: '('+','.join(['int']*n)+')'
    for fmt in FORMATS:
        make = START+f'var p=new Pixmap(9,7,Format.{fmt}); '
        show = 'g.show(p.getPixels());'+END
        yield f'<init>(int,int,{FMT})', make+'g.log+=p.getWidth()+"/"+p.getHeight()+p.getFormat(); '+show
        for name in ('getWidth', 'getHeight', 'getFormat', 'getGLInternalFormat', 'getGLFormat', 'getGLType', 'getBlending', 'getFilter', 'isDisposed'):
            yield name+'()', make+f'g.log+=p.{name}();'+END
        for color in COLORS:
            yield 'setColor(int)', make+f'p.setColor({color}); p.fill(); '+show
        for color in ('1,0.5f,0.25f,1', '0.1f,0.9f,0.3f,0.5f', '0,0,0,0'):
            yield 'setColor(float,float,float,float)', make+f'p.setColor({color}); p.fill(); '+show
            yield f'setColor({G}Color)', make+f'p.setColor(new Color({color})); p.fill(); '+show
        for blending in ('SourceOver', 'None'):
            ready = make+f'p.setColor(0x4488ccff); p.fill(); p.setBlending(Blending.{blending}); p.setColor(0xf0a05080); '
            yield f'setBlending({PIX}$Blending)', ready+'p.fillRectangle(1,1,4,4); g.log+=p.getBlending(); '+show
            for name, count, places in (
                    ('drawLine', 4, ('0,0,8,6', '-3,4,20,1')), ('drawRectangle', 4, ('1,1,6,4', '-1,-1,4,4')), ('fillRectangle', 4, ('1,1,6,4', '5,5,9,9')),
                    ('drawCircle', 3, ('4,3,3', '0,0,4')), ('fillCircle', 3, ('4,3,3', '0,0,4')), ('fillTriangle', 6, ('0,0,8,1,3,6', '4,-3,-2,5,12,4')),
                    ('drawPixel', 2, ('3,3', '20,20')), ('drawPixel', 3, ('3,3,0x11223344', '0,0,-1'))):
                for place in places:
                    yield name+ints(count), ready+f'p.{name}({place}); '+show
            yield 'fill()', ready+'p.fill(); '+show
        other = f'var s=new Pixmap(4,5,Format.RGBA8888); s.setBlending(Blending.None); for (int i=0;i<20;i++) s.drawPixel(i%4,i/4,i*0x0c1b2a39+0x70); '
        for filter in ('NearestNeighbour', 'BiLinear'):
            use = make+other+f'p.setFilter(Filter.{filter}); '
            yield f'setFilter({PIX}$Filter)', use+'g.log+=p.getFilter(); p.drawPixmap(s,0,0,4,5,0,0,9,7); '+show
            yield f'drawPixmap({PIX},int,int)', use+'p.drawPixmap(s,2,1); '+show
            yield f'drawPixmap({PIX},{",".join(["int"]*6)})', use+'p.drawPixmap(s,3,2,1,1,2,3); '+show
            yield f'drawPixmap({PIX},{",".join(["int"]*8)})', use+'p.drawPixmap(s,1,0,3,4,2,2,6,5); '+show
        yield 'getPixel(int,int)', make+'p.setBlending(Blending.None); p.drawPixel(2,2,0x89abcdef); g.log+=g.hex(p.getPixel(2,2))+g.hex(p.getPixel(-1,0));'+END
        yield 'getPixels()', make+'g.log+=p.getPixels().capacity();'+END
        yield f'setPixels({BYTES})', make+'var b=g.wrap(g.ramp(p.getPixels().capacity())); p.setPixels(b); g.log+=b.position()+"/"; '+show
    owner = START+'var p=new Pixmap(3,2,Format.RGBA8888); '
    yield f'setPixels({BYTES})', owner+safe('p.setPixels(g.wrap(g.ramp(5)));')+END
    yield f'setPixels({BYTES})', owner+safe('p.setPixels(g.heap(24));')+END
    yield 'dispose()', owner+'p.dispose(); g.log+=p.isDisposed(); '+safe('p.dispose();')+END
    yield f'<init>({RAW})', START+'var r=new Gdx2DPixmap(4,3,3); r.clear(0x11223344); var p=new Pixmap(r); g.log+=p.getFormat(); g.show(p.getPixels());'+END
    for name, data in {**IMAGES, **SHORT}.items():
        read = 'g.log+=p.getWidth()+"/"+p.getHeight()+p.getFormat(); g.show(p.getPixels()); '
        yield '<init>(byte[],int,int)', START+f'var d=g.data("{data}"); '+safe('var p=new Pixmap(d,0,d.length); '+read)+END
        yield f'<init>({BYTES})', START+f'var d=g.wrap(g.data("{data}")); '+safe('var p=new Pixmap(d); '+read)+END
        yield f'<init>({BYTES},int,int)', START+f'var d=g.wrap(g.data("ffff{data}00")); '+safe('var p=new Pixmap(d,2,d.capacity()-3); '+read)+END
        yield f'<init>({FILE})', START+f'var f=g.file("a.img","{data}"); '+safe('var p=new Pixmap(f); '+read)+END
        for method, call in (('downloadComplete('+PIX+')', 200), ('downloadFailed(java.lang.Throwable)', 404)):
            if name in ('rgb', 'text', 'gray'):
                body = START+f'g.net({call},"{data}"); Pixmap.downloadFromUrl("http://example.test/a.png",g.listener());'+END
                yield f'downloadFromUrl({S},{HEARD})', body
                yield HEARD+'#'+method, body
    yield f'<init>({FILE})', START+safe('new Pixmap(g.file("none.png",null));')+END
    for args in ('0,0,3,2', '5,6,2,4', '1,1,1,1'):
        yield 'createFromFrameBuffer(int,int,int,int)', START+f'var p=Pixmap.createFromFrameBuffer({args}); g.log+=p.getWidth()+"/"+p.getHeight()+p.getFormat(); g.show(p.getPixels());'+END


SAMPLE = 'var p=g.image(6,5,Format.RGBA8888); '


def files():
    for fmt in FORMATS:
        make = START+f'var p=g.image(7,5,Format.{fmt}); var f=g.file("x.cim",null); '
        back = 'var q=PixmapIO.readCIM(f); g.log+=q.getWidth()+"/"+q.getHeight()+q.getFormat(); g.show(q.getPixels());'+END
        yield IO, f'writeCIM({FILE},{PIX})', make+'PixmapIO.writeCIM(f,p); g.log+=p.getPixels().position()+"/"+g.wide(f);'+END
        yield IO, f'readCIM({FILE})', make+'PixmapIO.writeCIM(f,p); '+back
        again = 'var q=new Pixmap(f); g.log+=q.getWidth()+"/"+q.getHeight()+q.getFormat(); g.show(q.getPixels()); g.log+=g.chunks(f);'+END
        yield IO, f'writePNG({FILE},{PIX})', make+'PixmapIO.writePNG(f,p); '+again
        for level, flip in ((0, 'true'), (9, 'false'), (-1, 'false')):
            yield IO, f'writePNG({FILE},{PIX},int,boolean)', make+f'PixmapIO.writePNG(f,p,{level},{flip}); '+again
        yield PNG, f'write({FILE},{PIX})', make+'var w=new PNG(); '+safe('w.write(f,p);')+'w.dispose(); '+again
        yield PNG, f'write(java.io.OutputStream,{PIX})', make+'var w=new PNG(64); w.setFlipY(false); g.write(w,f,p); '+again
        yield PNG, 'setFlipY(boolean)', make+'var w=new PNG(); w.setFlipY(false); '+safe('w.write(f,p);')+again
        yield PNG, 'setCompression(int)', make+'var w=new PNG(); w.setCompression(1); '+safe('w.write(f,p); w.write(f,g.image(3,2,Format.RGB888));')+again
    big = START+SAMPLE+'var f=g.file("x.png",null); '
    for ctor in ('', '10'):
        yield PNG, f'<init>({"int" if ctor else ""})', big+f'var w=new PNG({ctor}); '+safe('w.write(f,p); w.write(f,g.image(40,3,Format.RGBA8888));')+'w.dispose(); var q=new Pixmap(f); g.show(q.getPixels());'+END
    yield PNG, 'dispose()', big+'var w=new PNG(); '+safe('w.write(f,p);')+'w.dispose(); g.log+=new Pixmap(f).getWidth();'+END
    yield IO, '<init>()', START+'g.log+=new PixmapIO()!=null;'+END
    for code, pixel in ((1, 1), (2, 2), (3, 3), (4, 4), (5, 2), (6, 2)):
        packed = zlib.compress(struct.pack('>III', 5, 3, code)+line(code, 15*pixel)).hex()
        yield IO, f'readCIM({FILE})', START+f'var q=PixmapIO.readCIM(g.file("x.cim","{packed}")); g.log+=q.getWidth()+"/"+q.getHeight()+q.getFormat(); g.show(q.getPixels());'+END
    for data in ('""', '"0011"', 'null'):
        yield IO, f'readCIM({FILE})', START+f'var f=g.file("bad.cim",{data}); '+safe('PixmapIO.readCIM(f);')+END


TOLD = ('getWidth', 'getHeight', 'getFormat', 'getType', 'isPrepared', 'isManaged', 'useMipMaps')
MADE = {
    'PixmapTextureData': [(f'{PIX},{FMT},boolean,boolean', SAMPLE, 'p,null,false,false'), (f'{PIX},{FMT},boolean,boolean', SAMPLE, 'p,Format.RGB565,true,true'),
                          (f'{PIX},{FMT},boolean,boolean,boolean', SAMPLE, 'p,Format.RGBA4444,false,true,true'), (f'{PIX},{FMT},boolean,boolean,boolean', SAMPLE, 'p,Format.RGBA8888,true,false,false')],
    'FileTextureData': [(f'{FILE},{PIX},{FMT},boolean', SAMPLE+f'var f=g.file("a.png","{IMAGES["rgb"]}"); ', args) for args in ('f,null,null,false', 'f,p,null,true', 'f,null,Format.RGBA4444,true', 'f,p,Format.Alpha,false')]
    + [(f'{FILE},{PIX},{FMT},boolean', 'var f=g.file("a.cim",null); PixmapIO.writeCIM(f,g.image(3,4,Format.RGB565)); ', 'f,null,null,false')],
    'FloatTextureData': [('int,int,int,int,int,boolean', '', args) for args in ('3,2,34836,6408,5126,false', '3,2,34837,6407,5126,false', '3,2,34843,6407,5126,false', '4,1,33327,33319,5126,false', '4,1,33325,6403,5126,true', '2,2,33326,6403,5126,false', '2,2,33328,33319,5126,false')],
    'MipMapTextureData': [(f'{DATA}[]', SAMPLE+'var one=new PixmapTextureData(p,null,false,false); var two=new PixmapTextureData(g.image(3,2,Format.RGB888),null,false,true); ', args) for args in ('one', 'one,two', 'two,one')],
    'ETC1TextureData': [(f'{ETCD},boolean', 'var c=ETC1.encodeImagePKM(g.image(8,4,Format.RGB565)); ', 'c,true'), (f'{ETCD},boolean', 'var c=ETC1.encodeImage(g.image(8,8,Format.RGB888)); ', 'c,false'),
                        (FILE, 'var f=g.file("a.etc1",null); ETC1.encodeImagePKM(g.image(8,4,Format.RGB888)).write(f); ', 'f'), (f'{FILE},boolean', 'var f=g.file("a.etc1",null); ETC1.encodeImagePKM(g.image(4,8,Format.RGB565)).write(f); ', 'f,true')],
}


def sources():
    """The same questions for everything that gives a texture its image."""
    for name, rows in MADE.items():
        for args, before, call in rows:
            def told(member, body):
                yield L+name, member, START+before+f'var d=new {name}({call}); '+body
                yield DATA, member, START+before+f'TextureData d=new {name}({call}); '+body
            yield L+name, f'<init>({args})', START+before+f'var d=new {name}({call}); g.log+=d.getWidth()+"/"+d.isPrepared();'+END
            for method in TOLD:
                yield from told(method+'()', f'g.log+=d.{method}();'+END)
                yield from told(method+'()', safe('d.prepare();')+f'g.log+=d.{method}();'+END)
            yield from told('prepare()', safe('d.prepare(); g.log+=d.isPrepared(); d.prepare();')+END)
            for ready in ('', safe('if (!d.isPrepared()) d.prepare();')):
                yield from told('consumePixmap()', ready+safe('var q=d.consumePixmap(); g.log+=g.pix(q)+d.isPrepared(); d.consumePixmap(); g.log+="twice";')+END)
                yield from told('disposePixmap()', ready+safe('g.log+=d.disposePixmap();')+END)
                for target in (3553, 34070):
                    yield from told('consumeCustomData(int)', ready+safe(f'd.consumeCustomData({target}); g.log+=d.isPrepared();')+END)
                    yield G+'GLTexture', f'uploadImageData(int,{DATA},int)', START+before+f'var d=new {name}({call}); '+ready+safe(f'GLTexture.uploadImageData({target},d,2); g.log+=d.isPrepared();')+END
            for setup in ('g.extensions="GL_ARB_texture_float"; g.modern=false;', 'g.extensions=""; g.modern=false;', 'g.extensions="OES_texture_float GL_OES_compressed_ETC1_RGB8_texture"; g.kind="Android";', 'g.extensions=""; g.kind="WebGL"; g.modern=false;', 'g.kind="iOS";'):
                if name in ('FloatTextureData', 'ETC1TextureData'):
                    yield from told('consumeCustomData(int)', setup+safe('d.prepare(); d.consumeCustomData(3553);')+END)
            if name == 'FloatTextureData':
                yield L+name, 'getBuffer()', START+f'var d=new {name}({call}); g.log+=d.getBuffer()==null; d.prepare(); g.log+=d.getBuffer()==null ? "none" : "holds "+d.getBuffer().capacity();'+END
            if name == 'FileTextureData':
                yield L+name, 'getFileHandle()', START+before+f'var d=new {name}({call}); g.log+=d.getFileHandle()==f;'+END
                yield L+name, 'toString()', START+before+f'var d=new {name}({call}); g.log+=g.clean(d.toString());'+END
    yield L+'ETC1TextureData', f'<init>({FILE})', START+safe('new ETC1TextureData(g.file("none.etc1",null)).prepare();')+END
    for name, data in (('a.png', f'"{IMAGES["rgba"]}"'), ('b.bmp', f'"{IMAGES["bmp24"]}"'), ('a.txt', '"00"'), ('none.png', 'null')):
        for args, sig in (('f,true', f'{FILE},boolean'), ('f,Format.RGB565,false', f'{FILE},{FMT},boolean'), ('f,null,true', f'{FILE},{FMT},boolean')):
            if args != 'f,null,true':
                yield DATA+'$Factory', f'loadFromFile({sig})', START+f'var f=g.file("{name}",{data}); '+safe(f'var d=TextureData.Factory.loadFromFile({args}); d.prepare(); g.log+=d.getType()+"/"+d.useMipMaps()+"/"+g.pix(d.consumePixmap())+d.getFormat();')+END
    for name in ('a.etc1', 'a.ktx', 'a.zktx', 'a.cim'):
        write = 'ETC1.encodeImagePKM(p).write(f);' if name == 'a.etc1' else 'PixmapIO.writeCIM(f,p);'
        for args, sig in (('f,true', f'{FILE},boolean'), ('f,Format.RGB565,false', f'{FILE},{FMT},boolean')):
            yield DATA+'$Factory', f'loadFromFile({sig})', START+f'var p=g.image(8,4,Format.RGB565); var f=g.file("{name}",null); {write} var d=TextureData.Factory.loadFromFile({args}); g.log+=d.getType()+"/"+d.useMipMaps()+"/"+d.isPrepared()+"/"+d.isManaged(); '+safe('d.prepare(); g.log+=d.getWidth();')+END
    yield DATA+'$Factory', f'loadFromFile({FILE},boolean)', START+'g.log+=TextureData.Factory.loadFromFile(null,true)==null;'+END
    yield DATA+'$Factory', f'loadFromFile({FILE},{FMT},boolean)', START+'g.log+=TextureData.Factory.loadFromFile(null,Format.Alpha,true)==null;'+END
    yield DATA+'$Factory', '<init>()', START+'g.log+=g.factory(0);'+END
    yield ARRAY+'$Factory', '<init>()', START+'g.log+=g.factory(1);'+END
    for hard in ('true', 'false'):
        for setup in ('', 'g.extensions=""; g.lose();', 'g.extensions="GL_EXT_framebuffer_object"; g.lose();'):
            for size, fmt in (('8,4', 'RGBA8888'), ('5,5', 'RGB565'), ('1,6', 'LuminanceAlpha')):
                run = START+f'var p=g.image({size},Format.{fmt}); '+setup+f'MipMapGenerator.setUseHardwareMipMap({hard}); '
                tail = ' MipMapGenerator.setUseHardwareMipMap(true);'+END
                yield L+'MipMapGenerator', 'setUseHardwareMipMap(boolean)', run+safe(f'MipMapGenerator.generateMipMap(p,{size});')+tail
                yield L+'MipMapGenerator', f'generateMipMap({PIX},int,int)', run+safe(f'MipMapGenerator.generateMipMap(p,{size});')+tail
                yield L+'MipMapGenerator', f'generateMipMap(int,{PIX},int,int)', run+safe(f'MipMapGenerator.generateMipMap(34071,p,{size});')+tail


def compressed():
    for width, height in ((0, 0), (1, 1), (4, 4), (5, 9), (8, 4), (100, 3)):
        yield ETC, 'getCompressedDataSize(int,int)', START+f'g.log+=ETC1.getCompressedDataSize({width},{height});'+END
        yield ETC, f'formatHeader({BYTES},int,int,int)', START+f'var b=BufferUtils.newByteBuffer(20); for (int i=0;i<20;i++) b.put(i,g.byteOf(9)); ETC1.formatHeader(b,2,{width},{height}); g.show(b);'+END
    yield ETC, '<init>()', START+'g.log+=new ETC1()!=null;'+END
    yield ETC, 'PKM_HEADER_SIZE', START+'g.log+=ETC1.PKM_HEADER_SIZE;'+END
    yield ETC, 'ETC1_RGB8_OES', START+'g.log+=ETC1.ETC1_RGB8_OES;'+END
    for fmt in ('RGB565', 'RGB888', 'RGBA8888', 'Alpha'):
        for size in ('4,4', '8,4', '2,8', '1,1', '16,4'):
            for picture in ('image', 'smooth'):
                make = START+f'var p=g.{picture}({size},Format.{fmt}); '
                if fmt not in ('RGB565', 'RGB888') and size != '4,4':
                    continue
                for method, has in (('encodeImage', 0), ('encodeImagePKM', 1)):
                    yield ETC, f'{method}({PIX})', make+safe(f'var c=ETC1.{method}(p); g.show(c.compressedData); g.log+=c.width+"/"+c.height+"/"+c.dataOffset;')+END
                    for back in ('RGB565', 'RGB888', 'RGBA4444'):
                        yield ETC, f'decodeImage({ETCD},{FMT})', make+safe(f'var c=ETC1.{method}(p); g.log+=g.pix(ETC1.decodeImage(c,Format.{back}));')+END
    make = START+'var p=g.image(8,4,Format.RGB565); var c=ETC1.encodeImagePKM(p); var r=ETC1.encodeImage(p); '
    for field in ('width', 'height', 'dataOffset'):
        yield ETCD, field, make+f'g.log+=c.{field}+"/"+r.{field};'+END
    yield ETCD, 'compressedData', make+'g.show(c.compressedData); g.show(r.compressedData);'+END
    for method in ('hasPKMHeader', 'toString'):
        yield ETCD, method+'()', make+f'g.log+=c.{method}()+"/"+r.{method}();'+END
    yield ETCD, 'dispose()', make+'g.log+=c.width; c.dispose(); r.dispose();'+END
    yield ETCD, f'<init>(int,int,{BYTES},int)', START+'var b=BufferUtils.newByteBuffer(24); var c=new ETC1Data(4,4,b,16); g.log+=c.width+"/"+c.height+c.hasPKMHeader()+(c.compressedData==b)+c.toString();'+END
    for which in 'cr':
        run = make+f'var f=g.file("a.etc1",null); {which}.write(f); g.log+=g.wide(f)+"/"+{which}.compressedData.position(); '
        yield ETCD, f'write({FILE})', run+END
        if which == 'c':
            yield ETCD, f'<init>({FILE})', run+safe('var q=new ETC1Data(f); g.log+=q.width+"/"+q.height+"/"+q.dataOffset+q.toString()+q.compressedData.position()+"/"+q.compressedData.capacity();')+END
    for header in (True, False):
        data = b'PKM 10\0\0'+struct.pack('>4H', 8, 4, 8, 2) if header else b'PKM 20\0\0'+struct.pack('>4H', 8, 4, 4, 4)
        yield ETCD, f'<init>({FILE})', START+f'var f=g.file("a.etc1","{pack((data+line(5, 16)).hex())}"); var c=new ETC1Data(f); g.log+=c.toString()+c.width+"/"+c.height; c.compressedData.position(0); g.show(c.compressedData);'+(safe('g.log+=g.pix(ETC1.decodeImage(c,Format.RGB888));') if header else '')+END
    yield ETCD, f'<init>({FILE})', START+safe('new ETC1Data(g.file("none.etc1",null));')+END


def ktx(faces=1, levels=1, kind=5121, glformat=6407, internal=6407, width=4, height=2, big=False, depth=0, layers=0, keys=b''):
    order = '>' if big else '<'
    out = bytes((171, 75, 84, 88, 32, 49, 49, 187, 13, 10, 26, 10))+struct.pack(order+'13I', 0x04030201, kind, 1, glformat, internal, 6407, width, height, depth, layers, faces, levels, len(keys))+keys
    for level in range(max(levels, 1)):
        wide, high = max(width >> level, 1), max(height >> level, 1)
        size = (wide+3)//4*((high+3)//4)*8 if internal == 36196 else wide*high*3
        out += struct.pack(order+'I', size)+b''.join(line(level*7+face, size).ljust((size+3)//4*4, b'\0') for face in range(faces))
    return out.hex()


def pack(data):
    data = bytes.fromhex(data)
    return gzip.compress(struct.pack('>I', len(data))+data, mtime=0).hex()


KTX = {'plain': ktx(), 'levels': ktx(levels=3), 'mips': ktx(levels=0), 'big': ktx(big=True), 'cube': ktx(faces=6, width=2), 'cubes': ktx(faces=6, levels=2, width=2), 'etc': ktx(kind=0, glformat=0, internal=36196, width=8, height=4, levels=2),
       'keys': ktx(keys=b'\4\0\0\0abc\0'), 'half': ktx(kind=0), 'volume': ktx(depth=2), 'layers': ktx(layers=2), 'line': ktx(height=0), 'three': ktx(faces=3), 'order': ktx()[:24]+'00000000'+ktx()[32:], 'magic': '00'+ktx()[2:]}


def containers():
    owner = L+'KTXTextureData'
    for name, data in KTX.items():
        for packed in ((False, True) if name in ('plain', 'cube', 'keys') else (False,)):
            make = START+(f'var f=g.file("a.zktx","{pack(data)}"); ' if packed else f'var f=g.file("a.ktx","{data}"); ')
            new = f'var d=new KTXTextureData(f,{"true" if name == "keys" else "false"}); '
            ready = safe('d.prepare();')
            yield owner, f'<init>({FILE},boolean)', make+new+'g.log+=d.isPrepared()+"/"+d.getWidth()+"/"+d.useMipMaps();'+END
            yield owner, 'prepare()', make+new+safe('d.prepare(); d.prepare();')+END
            if name in ('order', 'magic'):
                continue
            for method in ('getWidth', 'getHeight', 'getNumberOfMipMapLevels', 'getNumberOfFaces', 'getGlInternalFormat', 'useMipMaps', 'isPrepared', 'isManaged', 'getType'):
                for before in ('', ready):
                    yield owner, method+'()', make+new+before+f'g.log+=d.{method}();'+END
            for method in ('getFormat', 'consumePixmap', 'disposePixmap'):
                yield owner, method+'()', make+new+safe(f'd.{method}();')+END
            for target in (3553, 34067, 34070, 34074, 12, 35866):
                yield owner, 'consumeCustomData(int)', make+new+ready+safe(f'd.consumeCustomData({target}); g.log+=d.isPrepared();')+END
            for setup in ('', 'g.align=1;', 'g.extensions="GL_OES_compressed_ETC1_RGB8_texture";'):
                yield owner, 'consumeCubemapData()', make+new+ready+setup+safe('d.consumeCubemapData(); g.log+=d.isPrepared();')+END
                yield owner, 'consumeCustomData(int)', make+new+ready+setup+safe('d.consumeCustomData(3553); d.consumeCustomData(3553);')+END
            yield owner, 'disposePreparedData()', make+new+'d.disposePreparedData(); '+ready+'d.disposePreparedData(); g.log+=d.isPrepared();'+END
            for args in ('0,0', '1,0', '0,5', '1,3', '0,6', '9,0'):
                yield owner, 'getData(int,int)', make+new+ready+safe(f'g.show(d.getData({args}));')+END
    yield owner, 'consumeCustomData(int)', START+f'var d=new KTXTextureData(g.file("a.ktx","{KTX["plain"]}"),false); '+safe('d.consumeCustomData(3553);')+END
    yield owner, 'prepare()', START+safe('new KTXTextureData(null,false).prepare();')+END
    yield owner, 'prepare()', START+safe('new KTXTextureData(g.file("bad.zktx","0011"),false).prepare();')+END


SIDES = ('PositiveX', 'NegativeX', 'PositiveY', 'NegativeY', 'PositiveZ', 'NegativeZ')
SIX = ','.join(f'g.image({w},{w},Format.RGB565)' for w in (2, 2, 3, 3, 4, 4))
SIXES = ''.join(f'var f{i}=g.file("{i}.png","{IMAGES["rgb" if i % 2 else "rgba"]}"); ' for i in range(6))
NAMES = ','.join(f'f{i}' for i in range(6))
DATAS = ','.join(f'new PixmapTextureData(g.image(2,2,Format.{f}),null,false,true)' for f in ('RGB565', 'RGB888', 'RGBA8888', 'Alpha', 'RGBA4444', 'LuminanceAlpha'))
CUBES = [('', '', ''), (f'int,int,int,{FMT}', '', '2,3,4,Format.RGB565'), (','.join([PIX]*6), '', SIX), (','.join([PIX]*6)+',boolean', '', SIX+',true'),
         (','.join([FILE]*6), SIXES, NAMES), (','.join([FILE]*6)+',boolean', SIXES, NAMES+',true'), (','.join([DATA]*6), '', DATAS)]


def cubes():
    owner = L+'FacedCubemapData'
    for sig, before, args in CUBES:
        def told(member, body):
            yield owner, member, START+before+f'var d=new FacedCubemapData({args}); '+body
            yield CUBE, member, START+before+f'CubemapData d=new FacedCubemapData({args}); '+body
        make = START+before+f'var d=new FacedCubemapData({args}); '
        yield owner, f'<init>({sig})', make+'g.log+=d.isComplete();'+END
        for method in ('getWidth', 'getHeight', 'isManaged', 'isPrepared'):
            for ready in ('', safe('d.prepare();')):
                yield from told(method+'()', ready+safe(f'g.log+=d.{method}();')+END)
        yield from told('prepare()', safe('d.prepare(); g.log+=d.isPrepared();')+END)
        yield owner, 'isComplete()', make+f'd.load(CubemapSide.PositiveY,g.none()); g.log+=d.isComplete();'+END
        yield from told('consumeCubemapData()', safe('d.prepare(); d.consumeCubemapData();')+END)
        for side in SIDES:
            yield owner, f'getTextureData({SIDE})', make+f'var t=d.getTextureData(CubemapSide.{side}); g.log+=t==null ? "none" : t.getWidth()+"/"+t.getFormat()+t.useMipMaps();'+END
            yield owner, f'load({SIDE},{PIX})', make+f'd.load(CubemapSide.{side},g.image(7,1,Format.RGB888)); g.log+=d.getWidth()+"/"+d.getHeight()+"/"+d.getTextureData(CubemapSide.{side}).getType();'+END
            yield owner, f'load({SIDE},{FILE})', make+f'd.load(CubemapSide.{side},g.file("s.png","{IMAGES["gray"]}")); var t=d.getTextureData(CubemapSide.{side}); t.prepare(); g.log+=d.getWidth()+"/"+d.getHeight()+"/"+t.getFormat();'+END
    owner = L+'FileTextureArrayData'
    three = SIXES+'var s=g.file("s.bmp","'+IMAGES['bmp24']+'"); '
    arrays = [(f'{FMT},boolean,{FILE}[]', three, f'Format.{fmt},{mips},g.files({names})') for fmt, mips, names in (('RGB888', 'false', 'f0,f1,f2'), ('RGBA4444', 'true', 'f3'), ('RGBA8888', 'false', 'f1,s'))]
    arrays += [(f'{FMT},boolean,{DATA}[]', SAMPLE, f'Format.RGBA8888,{mips},g.datas(p,{n})') for mips, n in (('false', 2), ('true', 1))]
    for sig, before, args in arrays:
        def layer(member, body):
            yield owner, member, START+before+f'var d=new FileTextureArrayData({args}); '+body
            yield ARRAY, member, START+before+f'TextureArrayData d=new FileTextureArrayData({args}); '+body
        yield from layer('isPrepared()', 'g.log+=d.isPrepared(); '+safe('d.prepare();')+'g.log+=d.isPrepared();'+END)
        yield owner, f'<init>({sig})', START+before+f'var d=new FileTextureArrayData({args}); g.log+=d.getDepth()+"/"+d.isPrepared();'+END
        for method in ('getWidth', 'getHeight', 'getDepth', 'getInternalFormat', 'getGLType', 'isManaged'):
            for ready in ('', safe('d.prepare();')):
                yield from layer(method+'()', ready+f'g.log+=d.{method}();'+END)
        yield from layer('prepare()', safe('d.prepare(); d.prepare(); g.log+=d.getWidth();')+END)
        yield from layer('consumeTextureArrayData()', safe('d.prepare(); d.consumeTextureArrayData();')+END)
    for args in ('Format.RGB565,true,g.files(f0,f1)', 'Format.RGBA8888,false,g.files(f2)'):
        yield ARRAY+'$Factory', f'loadFromFiles({FMT},boolean,{FILE}[])', START+SIXES+f'var d=TextureArrayData.Factory.loadFromFiles({args}); d.prepare(); g.log+=d.getDepth()+"/"+d.getWidth()+"/"+d.getInternalFormat()+"/"+d.getGLType(); d.consumeTextureArrayData();'+END
    owner = L+'CustomTexture3DData'
    for args in ('2,3,2,0,6408,32856,5121', '4,1,1,1,33319,33327,5126', '1,2,3,0,6403,33325,5131', '2,2,2,0,6407,32849,5121', '2,2,2,0,99,1,5121', '2,2,2,0,6408,1,99', '1,1,2,0,6410,6410,5123', '1,1,2,2,36249,36208,5125', '1,1,1,0,6406,6406,5122', '1,1,1,0,36248,1,5124', '1,1,1,0,33320,1,5120', '1,1,1,0,6409,6409,5121', '1,1,1,0,36244,1,5121'):
        def deep(member, body):
            yield owner, member, START+f'var d=new CustomTexture3DData({args}); '+body
            yield VOLUME, member, START+f'Texture3DData d=new CustomTexture3DData({args}); '+body
        make = START+f'var d=new CustomTexture3DData({args}); '
        yield owner, '<init>(int,int,int,int,int,int,int)', make+'g.log+=d.getWidth()+"/"+d.getMipMapLevel();'+END
        for method in ('getWidth', 'getHeight', 'getDepth', 'getInternalFormat', 'getGLType', 'useMipMaps', 'isPrepared', 'isManaged'):
            yield from deep(method+'()', f'g.log+=d.{method}();'+END)
        for method in ('getGLFormat', 'getMipMapLevel'):
            yield owner, method+'()', make+f'g.log+=d.{method}();'+END
        yield owner, 'getPixels()', make+safe('g.log+=d.getPixels().capacity()+"/"+(d.getPixels()==d.getPixels())+d.isManaged();')+END
        yield owner, 'consume3DData()', make+safe('d.getPixels().put(0,g.byteOf(5)); d.consume3DData();')+END
        yield from deep('consume3DData()', 'd.consume3DData();'+END)
        yield from deep('prepare()', 'd.prepare(); g.log+=d.isPrepared();'+END)


VERSIONS = (('Desktop', '4.6.0 NVIDIA 470.1'), ('Desktop', '3.3 (Core Profile) Mesa 22'), ('Desktop', 'OpenGL 2'), ('Desktop', 'nothing'), ('Android', 'OpenGL ES 3.2 V@415'), ('Android', '3.2'), ('iOS', 'OpenGL ES 2.0 Apple A8'),
            ('WebGL', 'WebGL 2.0 (OpenGL ES 3.0)'), ('WebGL', 'WebGL 1'), ('HeadlessDesktop', '4.5'), ('Applet', '2.1.2 x'), ('Android', 'OpenGL ES 1.x OpenGL ES 3.1.7'), ('Desktop', ''))


def versions():
    owner = L+'GLVersion'
    for app, text in VERSIONS:
        make = START+f'var v=new GLVersion(ApplicationType.{app},"{text}","Vendor","Renderer"); '
        yield owner, f'<init>({APP}$ApplicationType,{S},{S},{S})', make+'g.log+=v.getType()+"/"+v.getMajorVersion();'+END
        for method in ('getType', 'getMajorVersion', 'getMinorVersion', 'getReleaseVersion', 'getVersionString', 'getVendorString', 'getRendererString', 'getDebugVersionString'):
            yield owner, method+'()', make+f'g.log+=v.{method}();'+END
        yield owner, 'isVersionEqualToOrHigher(int,int)', make+'for (int i=0;i<5;i++) for (int j=0;j<4;j++) g.log+=v.isVersionEqualToOrHigher(i,j)+",";'+END
    kind = owner+'$Type'
    for name in ('OpenGL', 'GLES', 'WebGL', 'NONE'):
        yield kind, name, START+f'g.log+=GLVersion.Type.{name}+"/"+GLVersion.Type.{name}.ordinal();'+END
        yield kind, f'valueOf({S})', START+f'g.log+=GLVersion.Type.valueOf("{name}")==GLVersion.Type.{name};'+END
    yield kind, 'values()', START+'for (var t:GLVersion.Type.values()) g.log+=t.name()+t.ordinal();'+END


KINDS = {
    'Texture': ('clearAllTextures', 'invalidateAllTextures', 'getNumManagedTextures', [
        ('int,int,'+FMT, '', '5,3,Format.RGB565'), (S, '', '"no/such.png"'), (PIX, SAMPLE, 'p'), (f'{PIX},boolean', SAMPLE, 'p,true'), (f'{PIX},{FMT},boolean', SAMPLE, 'p,Format.RGB888,false'),
        (FILE, SIXES, 'f0'), (f'{FILE},boolean', SIXES, 'f1,true'), (f'{FILE},{FMT},boolean', SIXES, 'f2,Format.RGBA4444,false'), (DATA, SIXES, 'new FileTextureData(f3,null,null,true)')]),
    'Cubemap': ('clearAllCubemaps', 'invalidateAllCubemaps', 'getNumManagedCubemaps', [row for row in CUBES if row[0]]+[(CUBE, SIXES, f'new FacedCubemapData({NAMES})')]),
    'TextureArray': ('clearAllTextureArrays', 'invalidateAllTextureArrays', 'getNumManagedTextureArrays', [
        (f'{FILE}[]', SIXES, 'g.files(f0,f1)'), (f'boolean,{FILE}[]', SIXES, 'true,g.files(f0,f1,f3)'), (f'boolean,{FMT},{FILE}[]', SIXES, 'false,Format.RGB565,g.files(f0)'), (f'{S}[]', '', 'g.texts("no.png")'),
        (ARRAY, SAMPLE, 'new FileTextureArrayData(Format.RGBA8888,true,g.datas(p,2))')]),
    'Texture3D': ('clearAllTextureArrays', 'invalidateAllTextureArrays', 'getNumManagedTextures3D', [('int,int,int,int,int,int', '', '2,3,2,6408,32856,5121'), (VOLUME, '', 'new CustomTexture3DData(2,2,2,1,6407,6407,5121)')]),
}
MODES = [f'TextureWrap.{n}' for n in ('Repeat', 'MirroredRepeat', 'ClampToEdge')]


def textures():
    """Every way to make a texture, and the list of those that must load again."""
    for name, (clear, again, count, rows) in KINDS.items():
        owner = G+name
        app = f'({APP})'
        for sig, before, args in rows:
            make = START+f'{name}.{clear}(Gdx.app); '+before
            new = f'var t=new {name}({args}); '
            tail = f' {name}.{clear}(Gdx.app);'+END
            yield owner, f'<init>({sig})', make+safe(new+'g.log+=t.getTextureObjectHandle();')+tail
            yield owner, f'<init>({sig})', make+'g.lose(); '+safe(new)+tail
            if 'no' in args and '"' in args:
                continue
            for method in ('getWidth', 'getHeight', 'getDepth', 'isManaged'):
                yield owner, method+'()', make+new+f'g.log=""; g.log+=t.{method}();'+tail
            yield owner, 'dispose()' if name in ('Texture', 'Cubemap') else 'isManaged()', make+new+f'g.log=""; t.dispose(); g.log+=t.getTextureObjectHandle(); t.dispose(); g.log+={name}.getManagedStatus();'+tail
            yield owner, 'getManagedStatus()', make+f'g.log+={name}.getManagedStatus(); '+new+f'g.log=""; g.log+={name}.getManagedStatus(); {name}.{clear}(Gdx.app); g.log+={name}.getManagedStatus();'+tail
            yield owner, count+'()', make+safe(f'g.log+={name}.{count}();')+new+'g.log=""; '+safe(f'g.log+={name}.{count}();')+tail
            yield owner, clear+app, make+new+f'g.log=""; {name}.{clear}(Gdx.app); {name}.{again}(Gdx.app); g.log+={name}.getManagedStatus();'+tail
            yield owner, again+app, make+f'{name}.{again}(Gdx.app); '+new+f'g.log=""; '+safe(f'{name}.{again}(Gdx.app);')+' g.log+=t.getTextureObjectHandle();'+tail
            yield G+'GLTexture', 'dispose()', make+f'GLTexture t=new {name}({args}); g.log=""; t.dispose(); g.log+=t.getTextureObjectHandle();'+tail
            if name == 'Texture':
                yield owner, f'draw({PIX},int,int)', make+new+'g.log=""; '+safe('t.draw(g.image(2,2,Format.RGB888),3,1);')+tail
                yield owner, 'toString()', make+new+'g.log=""; g.log+=g.named(t.toString());'+tail
                yield owner, f'load({DATA})', make+new+'g.log=""; '+safe('t.load(new PixmapTextureData(g.image(3,1,Format.Alpha),null,false,true)); g.log+=t.getWidth();')+tail
            if name == 'Cubemap':
                yield owner, 'getCubemapData()', make+new+'g.log=""; g.log+=t.getCubemapData().getWidth()+"/"+t.getCubemapData().isManaged();'+tail
                yield owner, f'load({CUBE})', make+new+'g.log=""; '+safe('t.load(new FacedCubemapData(1,1,1,Format.Alpha)); g.log+=t.getWidth();')+tail
            if name == 'Texture3D':
                yield owner, 'getData()', make+new+'g.log=""; g.log+=t.getData().getInternalFormat();'+tail
                yield owner, 'upload()', make+new+'g.log=""; t.upload();'+tail
                for u, v, r in ((0, 0, 0), (0, 1, 2), (2, 2, 1), (1, 0, 0)):
                    u, v, r = MODES[u], MODES[v], MODES[r]
                    yield owner, f'setWrap({WRAP},{WRAP},{WRAP})', make+new+f'g.log=""; t.setWrap({u},{v},{r}); t.unsafeSetWrap({u},{v},{r}); g.log+=t.getUWrap()+"/"+t.getVWrap();'+tail
                    yield owner, f'unsafeSetWrap({WRAP},{WRAP},{WRAP})', make+new+f'g.log=""; t.unsafeSetWrap({u},{v},{r}); t.unsafeSetWrap({u},{v},{r}); t.setWrap({v},{u});'+tail
                    for force in ('true', 'false'):
                        yield owner, f'unsafeSetWrap({WRAP},{WRAP},{WRAP},boolean)', make+new+f'g.log=""; t.unsafeSetWrap({u},{v},{r},{force}); t.unsafeSetWrap(null,{v},null,{force}); t.unsafeSetWrap({u},{v},{r},{force});'+tail
    two = START+'Texture.clearAllTextures(Gdx.app); '+SIXES+'var a=new Texture(f0); var b=new Texture(f1); var c=new Texture(3,3,Format.Alpha); g.log=""; '
    yield G+'Texture', f'invalidateAllTextures({APP})', two+'Texture.invalidateAllTextures(Gdx.app); g.log+=a.getTextureObjectHandle()+"/"+b.getTextureObjectHandle()+"/"+c.getTextureObjectHandle();'+' Texture.clearAllTextures(Gdx.app);'+END
    yield G+'Texture', 'getNumManagedTextures()', two+'a.dispose(); g.log+=Texture.getNumManagedTextures(); b.dispose(); g.log+=Texture.getNumManagedTextures()+Texture.getManagedStatus(); Texture.clearAllTextures(Gdx.app);'+END
    base = 'com.badlogic.gdx.graphics.GLTexture'
    for sig, args in (('int', '3553'), ('int,int', '3553,44'), ('int,int', '34067,0')):
        yield base, f'<init>({sig})', START+f'var t=g.bare({args}); g.log+=t.glTarget+"/"+t.getTextureObjectHandle()+t.getMinFilter()+t.getUWrap()+g.n(t.getAnisotropicFilter()); t.bind(); t.dispose(); t.dispose();'+END


def fixtures():
    yield from textures()
    for name, body in raw_pixmaps():
        yield RAW, name, body
    for name, body in pixmaps():
        owner, _, member = name.rpartition('#')
        yield owner or PIX, member, body
    yield from files()
    yield from sources()
    yield from compressed()
    yield from containers()
    yield from cubes()
    yield from versions()


INSTANCES = {'Cubemap': 'new Cubemap(1,1,1,Format.Alpha)', 'TextureArray': SAMPLE+'|new TextureArray(new FileTextureArrayData(Format.Alpha,false,g.datas(p,1)))', 'Texture3D': 'new Texture3D(1,1,1,6406,6406,5121)', 'Gdx2DPixmap': 'new Gdx2DPixmap(1,1,1)', 'Pixmap': SAMPLE+'|p', 'PixmapIO': 'new PixmapIO()', 'PNG': 'new PNG()', 
             'PixmapTextureData': SAMPLE+'|new PixmapTextureData(p,null,false,false)', 'FileTextureData': 'new FileTextureData(null,null,null,false)', 'FloatTextureData': 'new FloatTextureData(1,1,1,1,1,true)',
             'MipMapTextureData': 'new MipMapTextureData()', 'ETC1': 'new ETC1()', 'ETC1Data': 'ETC1.encodeImage(g.image(4,4,Format.RGB565))', 'ETC1TextureData': 'new ETC1TextureData(ETC1.encodeImage(g.image(4,4,Format.RGB565)),false)',
             'KTXTextureData': 'new KTXTextureData(null,false)', 'CubemapData': 'new FacedCubemapData()', 'FacedCubemapData': 'new FacedCubemapData()', 'TextureArrayData': SAMPLE+'|new FileTextureArrayData(Format.Alpha,false,g.datas(p,1))',
             'FileTextureArrayData': SAMPLE+'|new FileTextureArrayData(Format.Alpha,false,g.datas(p,1))', 'Texture3DData': 'new CustomTexture3DData(1,1,1,1,1,1,1)', 'CustomTexture3DData': 'new CustomTexture3DData(1,1,1,1,1,1,1)',
             'GLVersion': 'new GLVersion(ApplicationType.Desktop,"1.1","a","b")'}


def cases():
    for i, (owner, member, _) in enumerate(fixtures()):
        yield owner, member, f'pixmapCase{i}()'
    for name in INSTANCES:
        yield (PIXMAPS | TEXTURES)[name], TYPE, f'pixmap{name}Type()'
    for i, owner in enumerate((L+'GLVersion$Type', DATA+'$Factory', ARRAY+'$Factory', L+'MipMapGenerator', HEARD)):
        yield owner, TYPE, f'pixmapNestedType({i})'


def type_checks():
    return (row for row in cases() if row[1] == TYPE)


def ts(body):
    held = re.findall(r'"[0-9a-f]{9,}"', body)
    text = convert(re.sub(r'"[0-9a-f]{9,}"', '"@"', body))
    text = re.sub(r'"@"', lambda _: held.pop(0), text)
    text = re.sub(r'for \(var (\w+):([^)]*\))\)', r'for (const \1 of \2)', text)
    text = re.sub(r'\bint (\w+)=', r'let \1=', text)
    text = re.sub(r'\b(TextureData|CubemapData|TextureArrayData|Texture3DData|GLTexture) (d|t)=', r'const \2:\1=', text)
    return re.sub(r'(?<=[,/])(i)/(\d)', r'Math.trunc(\1/\2)', text).replace(',i/5,', ',Math.trunc(i/5),').replace(',i/4,', ',Math.trunc(i/4),')


def helpers(language):
    java = language == 'java'
    for name, value in INSTANCES.items():
        before, _, value = value.rpartition('|')
        if java:
            yield f'static Object pixmap{name}Type() {{ {START}{before}Object v={value}; Object w=new Color(); g.end(); return v instanceof {name} && !(w instanceof {name}); }}\n'
        else:
            yield f'function pixmap{name}Type():any {{ {ts(START+before)}const v:unknown={ts(value)}; const type:any={name}; g.end(); return ClassReflection.isInstance(type,v) && !ClassReflection.isInstance(type,new Color()); }}\n'
    yield ('static Object' if java else 'function')+f' pixmapNestedType({"int i" if java else "i:number"}) {{ return new PixTrace().nested(i); }}\n'
    for i, (_, _, body) in enumerate(fixtures()):
        yield f'static Object pixmapCase{i}() {{ {body} }}\n' if java else f'function pixmapCase{i}():any {{ {ts(body)} }}\n'


JAVA = r"""package probes;
import com.badlogic.gdx.*;
import com.badlogic.gdx.files.FileHandle;
import com.badlogic.gdx.graphics.*;
import com.badlogic.gdx.graphics.Pixmap.*;
import com.badlogic.gdx.graphics.g2d.Gdx2DPixmap;
import com.badlogic.gdx.graphics.glutils.*;
import com.badlogic.gdx.net.HttpStatus;
import com.badlogic.gdx.utils.*;
import java.io.*;
import java.lang.reflect.Proxy;
import java.nio.*;
import java.util.zip.*;
public class PixTrace extends GlTrace {
    public String extensions = "GL_ARB_framebuffer_object", kind = "Desktop";
    public boolean modern = true;
    public int align = 4;
    private int next = 5;
    private int[] answers = {};
    private Application app; private Graphics graphics; private Net net; private Files service; private FileHandle root;
    private static <T> T fake(Class<T> type, java.lang.reflect.InvocationHandler run) { return type.cast(Proxy.newProxyInstance(PixTrace.class.getClassLoader(), new Class<?>[] {type}, run)); }
    /** One more application, equal only to itself. */
    public Application other() {
        return fake(Application.class, (p, m, a) -> {
            switch (m.getName()) {
            case "getType": return Application.ApplicationType.valueOf(kind);
            case "log": case "error": log += a[0] + ":" + a[1] + ";"; return null;
            case "postRunnable": ((Runnable)a[0]).run(); return null;
            case "equals": return p == a[0];
            case "hashCode": return 7;
            default: return null;
            }
        });
    }
    @Override public void begin() {
        super.begin();
        app = Gdx.app; graphics = Gdx.graphics; net = Gdx.net; service = Gdx.files;
        Gdx.app = other();
        Gdx.graphics = fake(Graphics.class, (p, m, a) -> {
            switch (m.getName()) {
            case "supportsExtension": return (" " + extensions + " ").contains(" " + a[0] + " ");
            case "isGL30Available": return modern;
            case "getBackBufferWidth": case "getWidth": return 5;
            case "getBackBufferHeight": case "getHeight": return 4;
            case "getGLVersion": return new GLVersion(Application.ApplicationType.valueOf(kind), "3.0", "v", "r");
            default: return null;
            }
        });
    }
    @Override public void end() { super.end(); Gdx.app = app; Gdx.graphics = graphics; Gdx.net = net; Gdx.files = service; if (root != null) root.deleteDirectory(); }
    public void lose() { Gdx.gl30 = null; }
    public void answer(int... values) { answers = values; }
    public void serve() { Gdx.files = fake(Files.class, (p, m, a) -> { log += m.getName() + "/" + a[0] + ";"; return file((String)a[0], null); }); }
    @Override protected Object call(String name, Object[] a) {
        Object value = super.call(name, a);
        switch (name) {
        case "glGenTexture": case "glGenFramebuffer": case "glGenRenderbuffer": return next++;
        case "glGetError": return 0;
        case "glCheckFramebufferStatus": { int first = 36053; if (answers.length > 0) { first = answers[0]; answers = java.util.Arrays.copyOfRange(answers, 1, answers.length); } return first; }
        case "glDrawBuffers": { IntBuffer list = (IntBuffer)a[1]; for (int i = 0; i < list.limit(); i++) log += list.get(i) + ","; log += list.position() + ";"; return null; }
        case "glGetIntegerv": ((IntBuffer)a[1]).put(0, align); return null;
        case "glReadPixels": ByteBuffer b = (ByteBuffer)a[6]; for (int i = 0; i < b.capacity(); i++) b.put(i, (byte)(i * 7)); return null;
        default: return value;
        }
    }
    public String out() { return log.replace('\n', '|'); }
    public String clean(String text) { return root == null ? text : text.replace(root.path(), "D"); }
    public String fault(Exception e) { return e instanceof GdxRuntimeException || e instanceof IllegalArgumentException && e.getMessage() != null || e.getClass() == IOException.class ? clean("" + e.getMessage()) : e.getClass().getSimpleName(); }
    public String hex(int value) { return Integer.toHexString(value); }
    public String pix(Pixmap p) { return p == null ? "none" : p.getWidth() + "x" + p.getHeight() + p.getFormat() + text(p.getPixels()); }
    public Pixmap image(int w, int h, Format format) {
        Pixmap p = new Pixmap(w, h, format); p.setBlending(Blending.None);
        for (int i = 0; i < w * h; i++) p.drawPixel(i % w, i / w, i * 0x1f3d5b79 + 0x40);
        p.setBlending(Blending.SourceOver); return p;
    }
    public Pixmap smooth(int w, int h, Format format) {
        Pixmap p = new Pixmap(w, h, format); p.setBlending(Blending.None);
        for (int i = 0; i < w * h; i++) p.drawPixel(i % w, i / w, (i % w * 13 + 40) << 24 | (i / w * 17 + 30) << 16 | (i % w + i / w) * 9 << 8 | 255);
        p.setBlending(Blending.SourceOver); return p;
    }
    public Pixmap none() { return null; }
    public byte[] data(String hex) { byte[] out = new byte[hex.length() / 2]; for (int i = 0; i < out.length; i++) out[i] = (byte)Integer.parseInt(hex.substring(i * 2, i * 2 + 2), 16); return out; }
    public byte[] ramp(int size) { byte[] out = new byte[size]; for (int i = 0; i < size; i++) out[i] = (byte)(i * 7); return out; }
    public ByteBuffer wrap(byte[] data) { ByteBuffer b = BufferUtils.newByteBuffer(data.length); b.put(data); b.position(0); return b; }
    public ByteBuffer heap(int size) { return ByteBuffer.allocate(size); }
    public InputStream input(String hex) { return new ByteArrayInputStream(data(hex)); }
    public Gdx2DPixmap twin(int w, int h, int format) { return new Gdx2DPixmap(BufferUtils.newByteBuffer(w * h * 4), new long[] {0, w, h, format}); }
    public FileHandle file(String name, String hex) {
        if (root == null) root = FileHandle.tempDirectory("gdxpix");
        FileHandle f = root.child(name); if (hex != null) f.writeBytes(data(hex), false); return f;
    }
    public FileHandle[] files(FileHandle... files) { return files; }
    public TextureData[] datas(Pixmap p, int count) { TextureData[] out = new TextureData[count]; for (int i = 0; i < count; i++) out[i] = new PixmapTextureData(p, null, false, false); return out; }
    public boolean wide(FileHandle f) { return f.length() > 20; }
    public void write(PixmapIO.PNG w, FileHandle f, Pixmap p) { try { OutputStream out = f.write(false); w.write(out, p); out.close(); } catch (IOException e) { throw new RuntimeException(e); } }
    public String chunks(FileHandle f) {
        byte[] d = f.readBytes(); String out = "";
        for (int i = 8; i < d.length; ) { int size = ByteBuffer.wrap(d, i, 4).getInt(); String name = new String(d, i + 4, 4); out += name; if (name.equals("IHDR")) for (int j = 0; j < size; j++) out += d[i + 8 + j] + ","; i += size + 12; }
        return out;
    }
    public void net(int status, String hex) {
        Gdx.net = fake(Net.class, (p, m, a) -> {
            Net.HttpRequest request = (Net.HttpRequest)a[0]; Net.HttpResponseListener heard = (Net.HttpResponseListener)a[1];
            log += m.getName() + request.getMethod() + request.getUrl() + ";";
            if (status == 200) heard.handleHttpResponse(fake(Net.HttpResponse.class, (q, n, b) -> n.getName().equals("getResult") ? data(hex) : null)); else heard.failed(new RuntimeException("offline"));
            return null;
        });
    }
    public DownloadPixmapResponseListener listener() {
        return new DownloadPixmapResponseListener() {
            public void downloadComplete(Pixmap p) { log += "done" + pix(p); }
            public void downloadFailed(Throwable t) { log += "failed" + t.getMessage(); }
        };
    }
    public String[] texts(String... names) { return names; }
    /** The hash behind a plain object differs between runs. */
    public String named(String text) { return clean(text).replaceAll("@[0-9a-f]+", "@"); }
    public GLTexture bare(int target) { return new Bare(target); }
    public GLTexture bare(int target, int handle) { return new Bare(target, handle); }
    private static final class Bare extends GLTexture {
        Bare(int target) { super(target); }
        Bare(int target, int handle) { super(target, handle); }
        public int getWidth() { return 0; } public int getHeight() { return 0; } public int getDepth() { return 0; } public boolean isManaged() { return false; } protected void reload() {}
    }
    public boolean factory(int kind) { return (kind == 0 ? (Object)new TextureData.Factory() : new TextureArrayData.Factory()) != null; }
    public String nested(int kind) { return new Class<?>[] {GLVersion.Type.class, TextureData.Factory.class, TextureArrayData.Factory.class, MipMapGenerator.class, DownloadPixmapResponseListener.class}[kind].getSimpleName(); }
}
"""

TS = r"""
export class PixTrace extends GlTrace {
    extensions="GL_ARB_framebuffer_object"; kind="Desktop"; modern=true; align=4; made=5;
    app:any=null; graphics:any=null; net0:any=null; service:any=null; root:any=null; answers:number[]=[];
    other():any {
        const self=this;
        return {getType(){ return ApplicationType.valueOf(self.kind); },log(tag:string,text:string){ self.log+=tag+":"+text+";"; },error(tag:string,text:string){ self.log+=tag+":"+text+";"; },postRunnable(task:any){ task.run(); }};
    }
    begin():void {
        super.begin();
        this.app=Gdx.app; this.graphics=Gdx.graphics; this.net0=(Gdx as any).net; this.service=Gdx.files;
        const self=this;
        Gdx.app=this.other();
        Gdx.graphics={supportsExtension(name:string){ return (" "+self.extensions+" ").includes(" "+name+" "); },isGL30Available(){ return self.modern; },getWidth(){ return 5; },getHeight(){ return 4; },getBackBufferWidth(){ return 5; },getBackBufferHeight(){ return 4; },getGLVersion(){ return new GLVersion(ApplicationType.valueOf(self.kind),"3.0","v","r"); }} as any;
    }
    end():void { super.end(); Gdx.app=this.app; Gdx.graphics=this.graphics; (Gdx as any).net=this.net0; Gdx.files=this.service; if(this.root!==null) this.root.deleteDirectory(); }
    lose():void { Gdx.gl30=null as any; }
    answer(...values:number[]):void { this.answers=values; }
    serve():void { Gdx.files={internal:(name:string)=>{ this.log+="internal/"+name+";"; return this.file(name,null); }} as any; }
    call(name:string,a:any[]):any {
        const value=super.call(name,a);
        switch(name) {
        case "glGenTexture": case "glGenFramebuffer": case "glGenRenderbuffer": return this.made++;
        case "glGetError": return 0;
        case "glCheckFramebufferStatus": return this.answers.length>0 ? this.answers.shift() : 36053;
        case "glDrawBuffers": for(let i=0;i<a[1].limit();i++) this.log+=a[1].get(i)+","; this.log+=a[1].position()+";"; return;
        case "glGetIntegerv": a[1].put(0,this.align); return;
        case "glReadPixels": for(let i=0;i<a[6].capacity();i++) a[6].put(i,this.byte(i*7)); return;
        default: return value;
        }
    }
    byte(v:number):number { return ((v&255)^128)-128; }
    out():string { return this.log.split("\n").join("|"); }
    clean(text:string):string { return this.root===null ? text : text.split(this.root.path()).join("D"); }
    fault(e:any):string { return ["GdxRuntimeException","IllegalArgumentException","IOException","NumberFormatException"].includes(e.name) ? this.clean(""+e.message) : e.name==="TypeError" ? "NullPointerException" : ""+e.name; }
    hex(value:number):string { return (value>>>0).toString(16); }
    pix(p:any):string { return p===null ? "none" : p.getWidth()+"x"+p.getHeight()+p.getFormat()+this.text(p.getPixels()); }
    image(w:number,h:number,format:any):Pixmap {
        const p=new Pixmap(w,h,format); p.setBlending(Blending.None);
        for(let i=0;i<w*h;i++) p.drawPixel(i%w,Math.trunc(i/w),(Math.imul(i,0x1f3d5b79)+0x40)|0);
        p.setBlending(Blending.SourceOver); return p;
    }
    smooth(w:number,h:number,format:any):Pixmap {
        const p=new Pixmap(w,h,format); p.setBlending(Blending.None);
        for(let i=0;i<w*h;i++) { const y=Math.trunc(i/w); p.drawPixel(i%w,y,(i%w*13+40)<<24|(y*17+30)<<16|(i%w+y)*9<<8|255); }
        p.setBlending(Blending.SourceOver); return p;
    }
    none():Pixmap { return null as any; }
    data(hex:string):number[] { const out:number[]=[]; for(let i=0;i<hex.length;i+=2) out.push(this.byte(parseInt(hex.substring(i,i+2),16))); return out; }
    ramp(size:number):number[] { const out:number[]=[]; for(let i=0;i<size;i++) out.push(this.byte(i*7)); return out; }
    wrap(data:number[]):ByteBuffer { const b=BufferUtils.newByteBuffer(data.length); b.put(data); b.position(0); return b; }
    heap(size:number):ByteBuffer { const b:any=BufferUtils.newByteBuffer(size); b.isDirect=()=>false; return b; }
    input(hex:string):any { const all=this.data(hex); let at=0; return {read(target:number[]) { if(at>=all.length) return -1; let n=0; while(n<target.length && at<all.length) target[n++]=all[at++]; return n; }}; }
    twin(w:number,h:number,format:number):Gdx2DPixmap { return new Gdx2DPixmap(BufferUtils.newByteBuffer(w*h*4),[0,w,h,format]); }
    file(name:string,hex:any):FileHandle { if(this.root===null) this.root=FileHandle.tempDirectory("gdxpix"); const f=this.root.child(name); if(hex!==null) f.writeBytes(this.data(hex),false); return f; }
    files(...files:FileHandle[]):FileHandle[] { return files; }
    datas(p:any,count:number):TextureData[] { const out:TextureData[]=[]; for(let i=0;i<count;i++) out.push(new PixmapTextureData(p,null,false,false)); return out; }
    wide(f:any):boolean { return f.length()>20; }
    write(w:any,f:any,p:any):void { const out=f.write(false); w.write(out,p); out.close(); }
    chunks(f:any):string {
        const d=f.readBytes(); let out="";
        for(let i=8;i<d.length;) { const size=(d[i]&255)*16777216+(d[i+1]&255)*65536+(d[i+2]&255)*256+(d[i+3]&255); const name=String.fromCharCode(d[i+4],d[i+5],d[i+6],d[i+7]); out+=name; if(name==="IHDR") for(let j=0;j<size;j++) out+=d[i+8+j]+","; i+=size+12; }
        return out;
    }
    net(status:number,hex:string):void {
        (Gdx as any).net={sendHttpRequest:(request:any,heard:any)=>{
            this.log+="sendHttpRequest"+request.getMethod()+request.getUrl()+";";
            if(status===200) heard.handleHttpResponse({getResult:()=>this.data(hex)}); else heard.failed(new Error("offline"));
        }} as any;
    }
    listener():DownloadPixmapResponseListener { const self=this, out:any={downloadComplete(p:any){ self.log+="done"+self.pix(p); },downloadFailed(e:any){ self.log+="failed"+e.message; }}; return out; }
    texts(...names:string[]):string[] { return names; }
    named(text:string):string { return this.clean(text).replace(/@[0-9a-f]+/,"@"); }
    bare(target:number,handle?:number):GLTexture { return handle===undefined ? new GLTexture(target) : new GLTexture(target,handle); }
    factory(kind:number):boolean { return (kind===0 ? new TextureData.Factory() as any : new TextureArrayData.Factory())!==null; }
    nested(kind:number):string { return ClassReflection.getSimpleName(([GLVersion.Type,TextureData.Factory,TextureArrayData.Factory,MipMapGenerator,DownloadPixmapResponseListener] as any[])[kind]); }
}
"""


def imports(directory):
    directory = Path(directory)
    (directory/'fixture/PixTrace.java').write_text(JAVA)
    M = f'"{ROOT}/modules/gdx/'
    names = ', '.join(PIXMAPS)
    head = f"""import {{Blending, ApplicationType}} from {M}contracts.c";
import {{FileHandle}} from {M}files.c";
import {{GLTexture}} from {M}game.c";
import type {{ByteBuffer}} from {M}buffers.c";
import {{{names}}} from {M}pixmaps.c";
"""
    trace = directory/'gl-trace.ts'
    trace.write_text(head+trace.read_text()+TS)
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.PixTrace gl-trace.ts\n')
    java = 'import probes.PixTrace;\n'+''.join(f'import {n.replace("$", ".")};\n' for n in (*PIXMAPS.values(), *TEXTURES.values()))
    return java, f'import {{PixTrace}} from "./gl-trace.ts";\nimport {{{names}}} from {M}pixmaps.c";\nimport {{{", ".join(TEXTURES)}}} from {M}textures.c";\n'
