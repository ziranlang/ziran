"""Direct buffers, BufferUtils, vertex, index and instance buffers, and Mesh drawing.

GlTrace records every graphics call with the bytes that it carries, on the JVM and on ZX."""
from pathlib import Path
import json
import re
from label_cases import ts as convert

ROOT = Path(__file__).resolve().parents[3]
G = 'com.badlogic.gdx.graphics.'
GL = G+'glutils.'
UTILS = 'com.badlogic.gdx.utils.BufferUtils'
MESH, KIND, BUILDER = G+'Mesh', G+'Mesh$VertexDataType', G+'g3d.utils.MeshBuilder'
LAYOUT, ATTR, PROGRAM = G+'VertexAttributes', G+'VertexAttribute', GL+'ShaderProgram'
VERTEX = ('VertexArray', 'VertexBufferObject', 'VertexBufferObjectSubData', 'VertexBufferObjectWithVAO')
INSTANCE = ('InstanceBufferObject', 'InstanceBufferObjectSubData')
INDEX = ('IndexArray', 'IndexBufferObject', 'IndexBufferObjectSubData')
FACES = {'VertexData': VERTEX, 'InstanceData': INSTANCE, 'IndexData': INDEX}
NAMES = (*FACES, *VERTEX, *INSTANCE, *INDEX)
IMPORTS = [(UTILS, 'buffers.c')] + [(GL+name, 'records.c') for name in NAMES]
START = 'var g=new GlTrace(); g.begin(); var p=g.shader(); g.log=""; '
END = ' g.end(); return g.log;'
FIELDS = 'VertexAttribute.Position(),VertexAttribute.ColorPacked()'
LAYER = f'new VertexAttributes({FIELDS})'
DATA = 'new float[]{1,2,3,0.5f,5,6,7,0.25f,9,-10,11,2.5f}'
FAIL = 'catch(Exception e) { g.log+="!"; }'
NIO = 'java.nio.'


def safe(body):
    return f'try {{ {body} }} {FAIL} '


def utilities():
    new = 'var g=new GlTrace(); '
    out = ' return g.log;'
    kinds = ('Byte', 'Char', 'Short', 'Int', 'Long', 'Float', 'Double')
    for kind in kinds:
        yield UTILS, f'new{kind}Buffer(int)', new+f'var b=BufferUtils.new{kind}Buffer(3); g.log+=b.capacity()+"/"+b.limit()+"/"+b.position()+"/"+b.isDirect()+"/"+b.remaining();'+out
        copies = [f'BufferUtils.copy(b,c,2);', 'b.position(1); c.position(1); BufferUtils.copy(b,c,2);']
        if kind != 'Char':
            for copy in copies:
                yield UTILS, f'copy({NIO}Buffer,{NIO}Buffer,int)', new+f'var b=BufferUtils.new{kind}Buffer(4); var c=BufferUtils.new{kind}Buffer(4); for (int i=0;i<4;i++) b.put(g.{kind.lower()}Of(i*3-2)); b.flip(); {copy} g.log+=c.position()+"/"+c.limit()+"/"+b.position(); for (int i=0;i<c.limit();i++) g.log+=","+g.n(c.get(i));'+out
    for kind, item in (('short', 'Short'), ('int', 'Int'), ('long', 'Long'), ('float', 'Float'), ('double', 'Double'), ('byte', 'Byte')):
        values = f'g.{kind}s()'
        for at, start, count in ((0, 0, 4), (1, 2, 3), (3, 1, 1)):
            make = new+f'var b=BufferUtils.new{item}Buffer(6); b.position({at}); '
            show = ' g.log+=b.position()+"/"+b.limit(); b.limit(6); for (int i=0;i<6;i++) g.log+=","+g.n(b.get(i));'+out
            yield UTILS, f'copy({kind}[],int,{NIO}Buffer,int)', make+f'BufferUtils.copy({values},{start},b,{count});'+show
            if kind not in ('short', 'byte'):
                yield UTILS, f'copy({kind}[],int,int,{NIO}Buffer)', make+f'BufferUtils.copy({values},{start},{count},b);'+show
    for at, start, count in ((0, 0, 4), (1, 2, 3)):
        make = new+f'var b=BufferUtils.newCharBuffer(6); b.position({at}); '
        show = ' g.log+=b.position()+"/"+b.limit(); b.limit(6); for (int i=0;i<6;i++) g.log+=","+(int)b.get(i);'+out
        yield UTILS, f'copy(char[],int,{NIO}Buffer,int)', make+f'BufferUtils.copy(g.chars(),{start},b,{count});'+show
        yield UTILS, f'copy(char[],int,int,{NIO}Buffer)', make+f'BufferUtils.copy(g.chars(),{start},{count},b);'+show
    for kind in ('Byte', 'Float'):
        view = 'b.asFloatBuffer()' if kind == 'Byte' else 'b'
        size = 24 if kind == 'Byte' else 6
        for count, start in ((5, 0), (2, 3)):
            yield UTILS, f'copy(float[],{NIO}Buffer,int,int)', new+f'var b=BufferUtils.new{kind}Buffer({size}); BufferUtils.copy(g.floats(),b,{count},{start}); g.log+=b.position()+"/"+b.limit(); var f={view}; for (int i=0;i<{count};i++) g.log+=","+g.n(f.get(i));'+out
        yield UTILS, f'copy(float[],{NIO}Buffer,int,int)', new+f'var b=BufferUtils.new{kind}Buffer(4); try {{ BufferUtils.copy(g.floats(),b,5,0); }} catch(Exception e) {{ g.log+=e.getMessage(); }}'+out
    matrices = {3: 'new Matrix3().setToScaling(2,3).translate(1,-2)', 4: 'new Matrix4().setToTranslation(2,5,-1).rotate(0,0,1,30).scale(2,1,3)'}
    for wide, matrix in matrices.items():
        type = f'com.badlogic.gdx.math.Matrix{wide}'
        for size in range(2, wide+2):
            for offset in ('', ',4'):
                sig = f'int,int,int,{type}' + (',int' if offset else '')
                call = f'{size},16,2,{matrix}{offset}'
                yield UTILS, f'transform(float[],{sig})', new+f'var d=new float[]{{1,2,3,4,5,6,7,8,9,10,11,12}}; try {{ BufferUtils.transform(d,{call}); }} catch(Exception e) {{ g.log+="!"; }} for (int i=0;i<12;i++) g.log+=","+g.n(d[i]);'+out
                yield UTILS, f'transform({NIO}Buffer,{sig})', new+f'var b=BufferUtils.newFloatBuffer(12); b.put(new float[]{{1,2,3,4,5,6,7,8,9,10,11,12}}); b.position(1); try {{ BufferUtils.transform(b,{call}); }} catch(Exception e) {{ g.log+="!"; }} for (int i=0;i<12;i++) g.log+=","+g.n(b.get(i));'+out
    wrap = {'float[]': 'new float[]{%s}', NIO+'Buffer': 'g.direct(new float[]{%s})'}
    for a, first in wrap.items():
        for b, second in wrap.items():
            for near in ('', ',0.1f', ',0'):
                for vertex in ('3,4', '1,2.0625f', '9,9'):
                    yield UTILS, f'findFloats({a},int,{b},int{",float" if near else ""})', new+f'return BufferUtils.findFloats({first % vertex},8,{second % "1,2,3,4,1,2.0625f,3,4"},4{near});'
    before = new+'int before=BufferUtils.getAllocatedBytesUnsafe(); var b=BufferUtils.newUnsafeByteBuffer(40); '
    after = ' BufferUtils.disposeUnsafeByteBuffer(b);'
    yield UTILS, 'newUnsafeByteBuffer(int)', before+'g.log+=b.capacity()+"/"+b.limit();'+after+out
    yield UTILS, 'getAllocatedBytesUnsafe()', before+'g.log+=BufferUtils.getAllocatedBytesUnsafe()-before;'+after+' g.log+="/"+(BufferUtils.getAllocatedBytesUnsafe()-before);'+out
    yield UTILS, f'isUnsafeByteBuffer({NIO}ByteBuffer)', before+'g.log+=BufferUtils.isUnsafeByteBuffer(b)+"/"+BufferUtils.isUnsafeByteBuffer(BufferUtils.newByteBuffer(40));'+after+' g.log+="/"+BufferUtils.isUnsafeByteBuffer(b);'+out
    yield UTILS, f'disposeUnsafeByteBuffer({NIO}ByteBuffer)', before+after+'try { BufferUtils.disposeUnsafeByteBuffer(b); } catch(Exception e) { g.log+=e.getMessage(); }'+out
    yield UTILS, f'newUnsafeByteBuffer({NIO}ByteBuffer)', new+'int before=BufferUtils.getAllocatedBytesUnsafe(); var b=BufferUtils.newUnsafeByteBuffer(8); BufferUtils.newUnsafeByteBuffer(b); g.log+=(BufferUtils.getAllocatedBytesUnsafe()-before)+"/"+BufferUtils.isUnsafeByteBuffer(b);'+out
    yield UTILS, f'getUnsafeBufferAddress({NIO}Buffer)', before+'var s=BufferUtils.getUnsafeBufferAddress(b); b.position(12); g.log+=(BufferUtils.getUnsafeBufferAddress(b)-s)+"/"+(BufferUtils.getUnsafeBufferAddress(b.slice())-s);'+after+out
    yield UTILS, f'clear({NIO}ByteBuffer,int)', new+'var b=BufferUtils.newByteBuffer(8); b.putInt(0,-1); b.putInt(4,-1); BufferUtils.clear(b,3); for (int i=0;i<8;i++) g.log+=","+g.n(b.get(i));'+out


def writes(name, instanced):
    """The same script for every vertex or instance class, bound and unbound."""
    size = 3
    flag = '' if name == 'VertexArray' else 'true,'
    make = f'var d=new {name}({flag}{size},layout); '
    attrs = f'var layout={LAYER}; ' if not instanced else 'var layout=new VertexAttributes(new VertexAttribute(8,4,"a_offset",1),VertexAttribute.ColorPacked()); '
    setter, update = ('setInstanceData', 'updateInstanceData') if instanced else ('setVertices', 'updateVertices')
    count, most = ('getNumInstances', 'getNumMaxInstances') if instanced else ('getNumVertices', 'getNumMaxVertices')
    ready = START+attrs+make
    ctor = f'<init>({"" if name == "VertexArray" else "boolean,"}int,'
    state = f' g.log+=d.{count}()+"/"+d.{most}(); g.show(d.getBuffer(false));'
    fill = f'd.{setter}({DATA},0,8); '
    show = state+END
    yield ctor+LAYOUT+')', ready+show
    spread = FIELDS if not instanced else 'new VertexAttribute(8,4,"a_offset",1)'
    yield ctor+ATTR+'[])', START+make.replace('layout', spread)+'g.log+=d.getAttributes().size();'+show
    if name != 'VertexArray':
        yield ctor+LAYOUT+')', ready.replace('(true', '(false')+fill+'d.bind(p);'+show
    yield 'getAttributes()', ready+'g.log+=d.getAttributes()==layout;'+END
    for method in (count, most):
        for body in ('', fill, f'd.{setter}({DATA},4,4);', f'd.{setter}({DATA},0,6);'):
            yield method+'()', ready+body+f'g.log+=d.{method}();'+END
    bind, unbind = f'bind({PROGRAM})', f'unbind({PROGRAM})'
    bodies = [(f'{setter}(float[],int,int)', fill), (f'{setter}(float[],int,int)', f'd.bind(p); d.{setter}({DATA},4,8);'),
              (f'{setter}(float[],int,int)', f'd.{setter}({DATA},0,12); d.bind(p); d.{setter}({DATA},8,4);'),
              (f'{update}(int,float[],int,int)', fill+f'd.{update}(4,{DATA},8,3);'), (f'{update}(int,float[],int,int)', fill+f'd.bind(p); d.{update}(2,{DATA},1,4);'),
              (f'{update}(int,float[],int,int)', f'd.{update}(1,{DATA},1,2);'),
              (bind, 'd.bind(p);'), (bind, fill+'d.bind(p);'), (bind, fill+'d.bind(p); d.unbind(p); d.bind(p);'),
              (f'bind({PROGRAM},int[])', fill+'d.bind(p,new int[]{4,-1});'), (f'bind({PROGRAM},int[])', fill+'d.bind(p,new int[]{4,7}); d.bind(p,new int[]{4,7}); d.bind(p,new int[]{4,8});'),
              (f'bind({PROGRAM},int[])', fill+'d.bind(p,null);'),
              (unbind, fill+'d.bind(p); d.unbind(p);'), (f'unbind({PROGRAM},int[])', fill+'d.bind(p); d.unbind(p,new int[]{4,-1});'), (f'unbind({PROGRAM},int[])', fill+'d.bind(p); d.unbind(p,null);'),
              ('getBuffer()', fill+'d.bind(p); g.log=""; var b=d.getBuffer(); b.put(1,9.5f); d.bind(p);'), ('getBuffer(boolean)', fill+'d.bind(p); g.log=""; g.show(d.getBuffer(false)); d.bind(p); d.getBuffer(true).put(0,3); d.bind(p);'),
              ('invalidate()', fill+'d.bind(p); d.unbind(p); g.log=""; d.invalidate(); d.bind(p);'), ('dispose()', fill+'g.log=""; d.dispose();')]
    if instanced:
        source = f'var s=BufferUtils.newFloatBuffer(12); s.put({DATA}); s.position(0); '
        bodies += [(f'{setter}({NIO}FloatBuffer,int)', source+f'd.{setter}(s,8); g.show(s);'), (f'{setter}({NIO}FloatBuffer,int)', source+f'd.bind(p); d.{setter}(s,4);'),
                   (f'{update}(int,{NIO}FloatBuffer,int,int)', fill+source+f'd.{update}(4,s,1,4); g.show(s);'), (f'{update}(int,{NIO}FloatBuffer,int,int)', fill+source+f'd.bind(p); d.{update}(0,s,2,3);')]
    if name.endswith('SubData'):
        bodies += [('getBufferHandle()', 'g.log+=d.getBufferHandle(); d.dispose(); g.log+="/"+d.getBufferHandle();')]
    for method, body in bodies:
        yield method, ready+safe(body)+(END if method == 'dispose()' or 'dispose' in body else show)


def orders(name):
    ready = START+f'var d=new {name}(4); '
    state = ' g.log+=d.getNumIndices()+"/"+d.getNumMaxIndices(); g.show(d.getBuffer(false));'
    data = 'new short[]{3,-1,2,32767,5}'
    fill = f'd.setIndices({data},0,4); '
    source = f'var s=BufferUtils.newShortBuffer(5); s.put({data}); s.position(2); '
    bodies = [('<init>(int)', ''), ('getNumIndices()', ''), ('getNumMaxIndices()', ''), ('getNumIndices()', fill), ('getNumMaxIndices()', fill),
              ('setIndices(short[],int,int)', f'd.setIndices({data},1,3);'), ('setIndices(short[],int,int)', f'd.bind(); d.setIndices({data},1,3);'), ('setIndices(short[],int,int)', f'd.setIndices({data},0,5);'),
              (f'setIndices({NIO}ShortBuffer)', source+'d.setIndices(s); g.show(s);'), (f'setIndices({NIO}ShortBuffer)', source+'d.bind(); d.setIndices(s);'),
              ('updateIndices(int,short[],int,int)', fill+f'd.updateIndices(1,{data},3,2);'), ('updateIndices(int,short[],int,int)', fill+f'd.bind(); d.updateIndices(2,{data},0,1);'),
              ('bind()', 'd.bind();'), ('bind()', fill+'d.bind(); d.unbind(); d.bind();'), ('bind()', fill+'d.dispose(); d.bind();'), ('unbind()', fill+'d.bind(); d.unbind();'),
              ('getBuffer()', fill+'d.bind(); g.log=""; d.getBuffer().put(0,g.shortOf(7)); d.bind();'), ('getBuffer(boolean)', fill+'d.bind(); g.log=""; g.show(d.getBuffer(false)); d.bind(); d.getBuffer(true).put(1,g.shortOf(8)); d.bind();'),
              ('invalidate()', fill+'d.bind(); g.log=""; d.invalidate(); d.bind();'), ('dispose()', fill+'g.log=""; d.dispose();')]
    for method, body in bodies:
        yield method, ready+safe(body)+(END if 'dispose' in body or ',0,5)' in body else state+END)
    yield '<init>(int)', ready.replace('(4)', '(0)')+safe('d.bind();')+state+END
    if name != 'IndexArray':
        for flag in ('true', 'false'):
            yield '<init>(boolean,int)', ready.replace('(4)', f'({flag},4)')+safe(fill+'d.bind();')+state+END
    if name == 'IndexBufferObject':
        for limit in (0, 6):
            yield f'<init>(boolean,{NIO}ByteBuffer)', START+f'var s=BufferUtils.newByteBuffer(8); s.putShort(0,g.shortOf(9)); s.limit({limit}); var d=new IndexBufferObject(true,s); '+safe('d.bind();')+state+' d.dispose();'+END


def meshes():
    def make(args='true,4,6,layout', level='g.begin();'):
        return START.replace('g.begin();', level)+f'var layout={LAYER}; var m=new Mesh({args}); '
    full = f'm.setVertices({DATA}); m.setIndices(new short[]{{0,1,2,2,1}}); '
    plain = f'm.setVertices({DATA}); '
    levels = ('g.begin();', 'g.begin20();')
    for level in levels:
        for ctor, args in ((LAYOUT, 'layout'), (ATTR+'[]', FIELDS)):
            for flag in ('true', 'false'):
                yield f'<init>(boolean,int,int,{ctor})', make(f'{flag},4,6,{args}', level)+full+'m.bind(p); g.log+=m.getMaxVertices()+"/"+m.getMaxIndices();'+END
        yield f'<init>(boolean,boolean,int,int,{LAYOUT})', make('true,false,4,6,layout', level)+full+'m.bind(p);'+END
        for call, method in (('m.render(p,4);', f'render({PROGRAM},int)'), ('m.render(p,4,1,3);', f'render({PROGRAM},int,int,int)'), ('m.render(p,1,1,2,false);', f'render({PROGRAM},int,int,int,boolean)'),
                             ('m.render(p,4,0,3,true);', f'render({PROGRAM},int,int,int,boolean)'), ('m.render(p,4,0,0);', f'render({PROGRAM},int,int,int)'), ('m.setAutoBind(false); m.render(p,4);', 'setAutoBind(boolean)')):
            for data in (full, plain, ''):
                yield method, make(level=level)+safe(data+call)+END
        yield f'render({PROGRAM},int,int,int)', make(level=level)+full+'try { m.render(p,4,4,3); } catch(Exception e) { g.log+=e.getMessage(); }'+END
        yield f'render({PROGRAM},int)', make('true,4,0,layout', level)+plain+'m.render(p,4);'+END
        for data in (full, plain):
            yield f'bind({PROGRAM})', make(level=level)+data+'m.bind(p);'+END
            yield f'unbind({PROGRAM})', make(level=level)+data+'m.bind(p); g.log=""; m.unbind(p);'+END
            for places in ('new int[]{3,5}', 'null'):
                yield f'bind({PROGRAM},int[],int[])', make(level=level)+data+f'm.bind(p,{places},null);'+END
                yield f'unbind({PROGRAM},int[],int[])', make(level=level)+data+f'm.bind(p); g.log=""; m.unbind(p,{places},null);'+END
        yield 'dispose()', make(level=level)+full+'g.log=""; m.dispose();'+END
        yield 'invalidateAllMeshes(com.badlogic.gdx.Application)', 'Mesh.clearAllMeshes(Gdx.app); '+make(level=level)+full+'m.bind(p); g.log=""; Mesh.invalidateAllMeshes(Gdx.app); m.bind(p); Mesh.clearAllMeshes(Gdx.app);'+END
    for kind in VERTEX:
        for data in (full, plain):
            yield f'<init>({KIND},boolean,int,int,{LAYOUT})', make(f'VertexDataType.{kind},true,4,6,layout')+data+'m.render(p,4); m.render(p,4,1,2);'+END
            yield f'render({PROGRAM},int,int,int)', make(f'VertexDataType.{kind},false,4,6,layout')+data+'m.setAutoBind(false); m.bind(p); m.render(p,4,0,2); m.unbind(p);'+END
        for method, call in (('setVertices(float[])', plain), ('updateVertices(int,float[])', plain+'m.updateVertices(3,new float[]{8,9});'), ('scale(float,float,float)', plain+'m.scale(2,3,4);'),
                             ('transform(com.badlogic.gdx.math.Matrix4)', plain+'m.transform(new Matrix4().setToTranslation(1,2,3));'), ('setIndices(short[])', full)):
            yield method, make(f'VertexDataType.{kind},true,4,6,layout')+safe('m.bind(p);')+'g.log=""; '+call+'m.bind(p);'+END
    for access, forms in (('getVerticesBuffer', 'java.nio.FloatBuffer'), ('getIndicesBuffer', 'java.nio.ShortBuffer')):
        yield access+'()', make()+full+f'm.bind(p); g.log=""; g.show(m.{access}()); m.bind(p);'+END
        for flag in ('true', 'false'):
            yield access+'(boolean)', make()+full+f'm.bind(p); g.log=""; g.show(m.{access}({flag})); m.bind(p);'+END
    yield 'getIndexData()', make()+full+'g.log+=m.getIndexData().getNumIndices()+"/"+(m.getIndexData()==m.getIndexData());'+END
    offsets = 'new VertexAttribute(8,3,"a_offset")'
    grid = 'new float[]{1,2,3,4,5,6,7,8,9}'
    enable = f'm.enableInstancedRendering(true,3,{offsets}); '
    direct = f'var s=BufferUtils.newFloatBuffer(9); s.put({grid}); s.flip(); '
    enabled = f'enableInstancedRendering(boolean,int,{ATTR}[])'
    for data in (full, plain):
        ready = make()+data
        yield enabled, ready+'g.log+=m.isInstanced(); '+f'g.log+=m.enableInstancedRendering(true,3,{offsets})==m; g.log+=m.isInstanced(); m.render(p,4);'+END
        yield enabled, ready+enable+'try { '+enable+'} catch(Exception e) { g.log+=e.getMessage(); }'+END
        yield 'disableInstancedRendering()', ready+enable+f'm.setInstanceData({grid}); g.log=""; g.log+=(m.disableInstancedRendering()==m)+"/"+m.isInstanced(); m.disableInstancedRendering(); m.render(p,4);'+END
        for method, call in (('setInstanceData(float[])', f'm.setInstanceData({grid});'), ('setInstanceData(float[],int,int)', f'm.setInstanceData({grid},3,6);'),
                             ('setInstanceData(java.nio.FloatBuffer)', direct+'m.setInstanceData(s);'), ('setInstanceData(java.nio.FloatBuffer,int)', direct+'m.setInstanceData(s,6);'),
                             ('updateInstanceData(int,float[])', f'm.setInstanceData({grid}); m.updateInstanceData(2,new float[]{{20,21}});'), ('updateInstanceData(int,float[],int,int)', f'm.setInstanceData({grid}); m.updateInstanceData(1,{grid},4,3);'),
                             ('updateInstanceData(int,java.nio.FloatBuffer)', f'm.setInstanceData({grid}); '+direct+'m.updateInstanceData(0,s);'), ('updateInstanceData(int,java.nio.FloatBuffer,int,int)', f'm.setInstanceData({grid}); '+direct+'m.updateInstanceData(3,s,1,3);')):
            yield method, ready+enable+call+'m.render(p,4); m.render(p,4,0,2);'+END
            yield method, ready+safe(call)+END
        yield 'getInstancedAttributes()', ready+'g.log+=(m.getInstancedAttributes()==null)+"/"; '+enable+'var a=m.getInstancedAttributes(); if (a!=null) g.log+=a.size()+"/"+a.get(0).alias;'+END
        yield f'bind({PROGRAM},int[],int[])', ready+enable+f'm.setInstanceData({grid}); m.bind(p,null,new int[]{{6}}); m.unbind(p,null,new int[]{{6}});'+END
        yield 'dispose()', ready+enable+'g.log=""; m.dispose();'+END
    twins = 'm.setVertices(new float[]{1,2,3,0.5f,1,2,3,0.5f,4,5,6,1,1,2,3,0.5f}); m.setIndices(new short[]{2,0,1,3,2,0}); '
    show = ' g.log=""; g.log+=c.getNumVertices()+"/"+c.getNumIndices()+"/"+c.getVertexSize()+"/"+c.getMaxVertices(); g.show(c.getVerticesBuffer(false)); g.show(c.getIndicesBuffer(false));'
    for data in (full, plain, twins):
        yield 'copy(boolean)', make()+data+'var c=m.copy(true);'+show+END
        for unique in ('true', 'false'):
            for usage in ('null', 'new int[]{1}', 'new int[]{4}', 'new int[]{16}', 'new int[]{4,1}'):
                yield 'copy(boolean,boolean,int[])', make()+data+f'try {{ var c=m.copy(false,{unique},{usage});{show} }} {FAIL}'+END
    builder = f'var b=new MeshBuilder(); b.begin({LAYER},4); '
    for body in ('b.triangle(b.vertex(new float[]{1,2,3,0}),b.vertex(new float[]{4,5,6,0}),b.vertex(new float[]{7,8,9,0}));', 'b.rect(0,0,0,1,0,0,1,1,0,0,1,0,0,0,1);', ''):
        yield 'end()', START+builder+body+' var c=b.end();'+show+END


def fixtures():
    yield from utilities()
    for pos in (0, 1, 5):
        start = ('var g=new GlTrace(); var b=BufferUtils.newCharBuffer(6); b.put(g.chars()); '
                 f'b.limit(5); b.position({pos}); var a=new CharArray("x"); ')
        for method, call in [('append(java.nio.CharBuffer)', 'a.append(b)'),
                             ('append(java.nio.CharBuffer,int,int)', 'a.append(b,0,b.remaining())'),
                             ('append(java.nio.CharBuffer,int,int)', 'a.append(b,1,3)'),
                             ('readFrom(java.nio.CharBuffer)', 'a.readFrom(b)')]:
            body = start + f'try {{ g.log+={call}; }} catch(Exception e) {{ g.log+="!"; }} return g.log+"/"+a.toString()+"/"+b.position()+"/"+b.limit();'
            yield 'com.badlogic.gdx.utils.CharArray', method, body
    for name in VERTEX+INSTANCE:
        face = 'InstanceData' if name in INSTANCE else 'VertexData'
        for method, body in writes(name, name in INSTANCE):
            yield GL+name, method, body
            if not method.startswith(('<init>', 'getBufferHandle')):
                yield GL+face, method, body.replace(f'var d=new {name}(', f'{face} d=new {name}(')
    size = 'VertexBufferObjectWithVAO'
    yield GL+size, f'<init>(boolean,{NIO}ByteBuffer,{LAYOUT})', START+f'var s=BufferUtils.newByteBuffer(48); var d=new {size}(true,s,{LAYER}); d.setVertices({DATA},0,8); d.bind(p); g.show(s); d.dispose();'+END
    for name in INDEX:
        for method, body in orders(name):
            yield GL+name, method, body
            if not method.startswith('<init>'):
                yield GL+'IndexData', method, body.replace(f'var d=new {name}(', f'IndexData d=new {name}(')
    for method, body in meshes():
        yield BUILDER if method == 'end()' else MESH, method, body


def type_checks():
    yield UTILS, '@type', 'utilsType()'
    for name in NAMES:
        yield GL+name, '@type', f'glData{name}Type()'


def cases():
    yield from type_checks()
    for i, (owner, method, _) in enumerate(fixtures()):
        yield owner, method, f'bufferCase{i}()'


def ts(body):
    text = convert(body)
    text = re.sub(r'new (?:float|int|short)\[\]\{([^}]*)\}', r'[\1]', text)
    text = re.sub(r'\bint (before|i)=', r'let \1=', text).replace('(int)', '')
    text = re.sub(r'\b(VertexData|IndexData|InstanceData) d=', r'const d:\1=', text)
    return text


def helpers(language):
    java = language == 'java'
    if java:
        yield 'static Object utilsType() { return ClassReflection.getSimpleName(BufferUtils.class); }\n'
    else:
        yield 'function utilsType() { return ClassReflection.getSimpleName(BufferUtils); }\n'
    values = {name: f'new {name}({LAYER})'.replace('(new', '(2,new' if name == 'VertexArray' else '(true,2,new') for name in VERTEX+INSTANCE}
    values.update({name: f'new {name}(2)' for name in INDEX})
    for name in NAMES:
        same = FACES.get(name, (name,))[0]
        other = values['IndexArray' if name not in ('IndexArray', 'IndexData') else 'VertexArray']
        if java:
            yield f'static Object glData{name}Type() {{ {START} Object wide={values[same]}; Object other={other}; g.end(); return wide instanceof {name} && !(other instanceof {name}); }}\n'
        else:
            yield f'function glData{name}Type() {{ {START} const wide:unknown={values[same]}; const other:unknown={other}; g.end(); return ClassReflection.isInstance({name},wide) && !ClassReflection.isInstance({name},other); }}\n'
    for i, (_, _, body) in enumerate(fixtures()):
        yield f'static Object bufferCase{i}() {{ {body} }}\n' if java else f'function bufferCase{i}():any {{ {ts(body)} }}\n'


VERTEX_SHADER = 'attribute vec4 a_position;\nattribute vec4 a_color;\nattribute vec4 a_offset1;\nattribute vec3 a_offset;\n'

JAVA = r'''package probes;
import com.badlogic.gdx.Gdx;
import com.badlogic.gdx.graphics.*;
import com.badlogic.gdx.graphics.glutils.ShaderProgram;
import com.badlogic.gdx.utils.BufferUtils;
import java.lang.reflect.Array;
import java.lang.reflect.Proxy;
import java.nio.*;
import java.util.ArrayList;
/** Records the calls and the bytes at the GL30 boundary. Nothing is drawn. */
public class GlTrace {
    public String log = "";
    private int next = 5;
    private GL20 gl, gl20; private GL30 gl30;
    protected final ArrayList<String> attributes = new ArrayList<>(), uniforms = new ArrayList<>();
    public byte byteOf(int v) { return (byte)v; } public short shortOf(int v) { return (short)v; } public int intOf(int v) { return v; }
    public long longOf(int v) { return v; } public float floatOf(int v) { return v; } public double doubleOf(int v) { return v; }
    public byte[] bytes() { return new byte[] {1, -2, 3, 127, -128, 6}; }
    public short[] shorts() { return new short[] {1, -2, 3, 32767, -32768, 6}; }
    public char[] chars() { return new char[] {'a', 'b', 0xffff, 'd', 'e', 'f'}; }
    public int[] ints() { return new int[] {1, -2, 3, 2147483647, -2147483648, 6}; }
    public long[] longs() { return new long[] {1, -2, 4294967299L, -4294967297L, 5, 6}; }
    public float[] floats() { return new float[] {1.5f, -2, 3, 4, 5, 6}; }
    public double[] doubles() { return new double[] {1.5, -2, 3, 4, 5, 6}; }
    public FloatBuffer direct(float[] v) { FloatBuffer b = BufferUtils.newFloatBuffer(v.length); b.put(v); b.position(0); return b; }
    public String n(double v) { return v == Math.rint(v) && Math.abs(v) < 1e9 ? "" + (long)v : Math.abs(v) > 1e14 ? "huge" : "~" + Math.round(v * 10000); }
    public void show(Buffer value) { log += text(value); }
    protected String text(Object value) {
        if (value == null) return "null";
        if (value instanceof IntBuffer) return "I";
        if (value instanceof Buffer) {
            Buffer b = (Buffer)value;
            String out = (b instanceof ByteBuffer ? "B" : b instanceof ShortBuffer ? "S" : "F") + b.position() + "," + b.limit() + "[";
            for (int i = 0; i < b.limit(); i++) out += (b instanceof ByteBuffer ? "" + ((ByteBuffer)b).get(i) : b instanceof ShortBuffer ? "" + ((ShortBuffer)b).get(i) : n(((FloatBuffer)b).get(i))) + " ";
            return out + "]";
        }
        if (value.getClass().isArray()) { String out = "["; for (int i = 0; i < Array.getLength(value); i++) out += text(Array.get(value, i)) + ","; return out + "]"; }
        if (value instanceof Number) return n(((Number)value).doubleValue());
        return value.toString().replace('\n', '|');
    }
    protected void names(String text, String word, ArrayList<String> list) {
        for (String part : text.split(";")) { String line = part.trim(); if (line.startsWith(word)) list.add(line.substring(line.lastIndexOf(' ') + 1)); }
    }
    protected Object call(String name, Object[] a) {
        log += name;
        for (int i = 0; a != null && i < a.length; i++) log += "/" + text(a[i]);
        log += ";";
        switch (name) {
        case "glCreateShader": case "glCreateProgram": case "glGenBuffer": return next++;
        case "glGenVertexArrays": ((IntBuffer)a[1]).put(0, next++); return null;
        case "glShaderSource": names((String)a[1], "attribute", attributes); names((String)a[1], "uniform", uniforms); return null;
        case "glGetShaderiv": ((IntBuffer)a[2]).put(0, 1); return null;
        case "glGetProgramiv": ((IntBuffer)a[2]).put(0, (Integer)a[1] == 35718 ? uniforms.size() : (Integer)a[1] == 35721 ? attributes.size() : 1); return null;
        case "glGetShaderInfoLog": case "glGetProgramInfoLog": return "no log";
        case "glGetActiveAttrib": case "glGetActiveUniform": ((IntBuffer)a[2]).put(0, 1); ((IntBuffer)a[3]).put(0, 5126); return (name.endsWith("Attrib") ? attributes : uniforms).get((Integer)a[1]);
        case "glGetAttribLocation": return attributes.indexOf(a[1]);
        case "glGetUniformLocation": return uniforms.indexOf(a[1]);
        default: return null;
        }
    }
    public void begin() {
        gl = Gdx.gl; gl20 = Gdx.gl20; gl30 = Gdx.gl30;
        ShaderProgram.pedantic = true; ShaderProgram.prependVertexCode = ""; ShaderProgram.prependFragmentCode = "";
        GL30 driver = (GL30)Proxy.newProxyInstance(GL30.class.getClassLoader(), new Class<?>[] {GL30.class}, (p, m, a) -> call(m.getName(), a));
        Gdx.gl = Gdx.gl20 = Gdx.gl30 = driver;
    }
    public void begin20() { begin(); Gdx.gl30 = null; }
    public ShaderProgram shader() { return new ShaderProgram("VERTEX", "uniform mat4 u_view;"); }
    public void end() { Mesh.clearAllMeshes(Gdx.app); ShaderProgram.clearAllShaderPrograms(Gdx.app); Gdx.gl = gl; Gdx.gl20 = gl20; Gdx.gl30 = gl30; }
}
'''.replace('VERTEX"', VERTEX_SHADER.replace('\n', '\\n')+'"')

TS = r'''
export class GlTrace {
    log=""; next=5;
    gl:any=null; gl20:any=null; gl30:any=null;
    attributes:string[]=[]; uniforms:string[]=[];
    byteOf(v:number):number { return v; } shortOf(v:number):number { return v; } intOf(v:number):number { return v; }
    longOf(v:number):number { return v; } floatOf(v:number):number { return v; } doubleOf(v:number):number { return v; }
    bytes():number[] { return [1,-2,3,127,-128,6]; }
    shorts():number[] { return [1,-2,3,32767,-32768,6]; }
    chars():number[] { return [97,98,65535,100,101,102]; }
    ints():number[] { return [1,-2,3,2147483647,-2147483648,6]; }
    longs():number[] { return [1,-2,4294967299,-4294967297,5,6]; }
    floats():number[] { return [1.5,-2,3,4,5,6]; }
    doubles():number[] { return [1.5,-2,3,4,5,6]; }
    direct(v:number[]):FloatBuffer { const b=BufferUtils.newFloatBuffer(v.length); b.put(v); b.position(0); return b; }
    n(v:number):string { return v===Math.round(v) && Math.abs(v)<1e9 ? ""+v : Math.abs(v)>1e14 ? "huge" : "~"+Math.round(v*10000); }
    show(value:any):void { this.log+=this.text(value); }
    text(value:any):string {
        if(value===null) return "null";
        if(typeof value==="number") return this.n(value);
        if(typeof value==="string") return value.split("\n").join("|");
        if(typeof value==="boolean") return ""+value;
        if(Array.isArray(value)) { let out="["; for(const item of value) out+=this.text(item)+","; return out+"]"; }
        const name:string=typeof value.limit==="function" ? value.toString() : "Int";
        if(name.includes("Int")) return "I";
        const kind=name.includes("Float") ? "F" : name.includes("Short") ? "S" : "B";
        let out=kind+value.position()+","+value.limit()+"[";
        for(let i=0;i<value.limit();i++) out+=(kind==="F" ? this.n(value.get(i)) : ""+value.get(i))+" ";
        return out+"]";
    }
    names(text:string,word:string,list:string[]):void {
        for(const part of text.split(";")) { const line=part.trim(); if(line.startsWith(word)) list.push(line.substring(line.lastIndexOf(" ")+1)); }
    }
    call(name:string,a:any[]):any {
        this.log+=name;
        for(const value of a) this.log+="/"+this.text(value);
        this.log+=";";
        switch(name) {
        case "glCreateShader": case "glCreateProgram": case "glGenBuffer": return this.next++;
        case "glGenVertexArrays": a[1].put(0,this.next++); return;
        case "glShaderSource": this.names(a[1],"attribute",this.attributes); this.names(a[1],"uniform",this.uniforms); return;
        case "glGetShaderiv": a[2].put(0,1); return;
        case "glGetProgramiv": a[2].put(0,a[1]===35718 ? this.uniforms.length : a[1]===35721 ? this.attributes.length : 1); return;
        case "glGetShaderInfoLog": case "glGetProgramInfoLog": return "no log";
        case "glGetActiveAttrib": case "glGetActiveUniform": a[2].put(0,1); a[3].put(0,5126); return (name==="glGetActiveAttrib" ? this.attributes : this.uniforms)[a[1]];
        case "glGetAttribLocation": return this.attributes.indexOf(a[1]);
        case "glGetUniformLocation": return this.uniforms.indexOf(a[1]);
        }
    }
    begin():void {
        this.gl=Gdx.gl; this.gl20=Gdx.gl20; this.gl30=Gdx.gl30;
        if(Gdx.app===null) Gdx.app={error(tag:string,message:string){throw new Error(message);}} as any;
        ShaderProgram.pedantic=true; ShaderProgram.prependVertexCode=""; ShaderProgram.prependFragmentCode="";
        const driver:any={};
        for(const name of NAMES) driver[name]=(...a:any[])=>this.call(name,a);
        Gdx.gl=driver; Gdx.gl20=driver; Gdx.gl30=driver;
    }
    begin20():void { this.begin(); Gdx.gl30=null as any; }
    shader():ShaderProgram { return new ShaderProgram("VERTEX","uniform mat4 u_view;"); }
    end():void { Mesh.clearAllMeshes(Gdx.app); ShaderProgram.clearAllShaderPrograms(Gdx.app); Gdx.gl=this.gl; Gdx.gl20=this.gl20; Gdx.gl30=this.gl30; }
}
'''.replace('VERTEX"', VERTEX_SHADER.replace('\n', '\\n')+'"')


def imports(directory):
    directory = Path(directory)
    (directory/'fixture').mkdir(exist_ok=True)
    (directory/'fixture/GlTrace.java').write_text(JAVA)
    rows = json.loads(Path(__file__).with_name('gl_calls.json').read_text())
    names = sorted({row.split()[1].split('(')[0] for row in rows if row.split()[0] in ('20', '30')})
    M = f'"{ROOT}/modules/gdx/'
    head = f'import {{Gdx}} from {M}game.c";\nimport {{ShaderProgram}} from {M}contracts.c";\nimport {{BufferUtils, type FloatBuffer}} from {M}buffers.c";\nconst NAMES:string[]={json.dumps(names)};\n'
    (directory/'gl-trace.ts').write_text(head + TS)
    with (directory/'java.bindings').open('a') as bindings:
        bindings.write('probes.GlTrace gl-trace.ts\n')
    java = 'import probes.GlTrace;\n' + ''.join(f'import {name};\n' for name, _ in IMPORTS)
    records = ', '.join(NAMES)
    return java, f'import {{GlTrace}} from "./gl-trace.ts";\nimport {{BufferUtils}} from {M}buffers.c";\nimport {{{records}}} from {M}records.c";\n'
