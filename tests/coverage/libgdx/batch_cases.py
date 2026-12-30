"""SpriteBatch, CpuSpriteBatch, PolygonSpriteBatch and SpriteCache at the GL20 boundary."""
from pathlib import Path
import re
from label_cases import ts as convert

ROOT = Path(__file__).resolve().parents[3]
G = 'com.badlogic.gdx.graphics.'
G2 = G+'g2d.'
BATCH, POLY_BATCH, SPRITE, CPU, POLY, CACHE = (G2+name for name in ('Batch', 'PolygonBatch', 'SpriteBatch', 'CpuSpriteBatch', 'PolygonSpriteBatch', 'SpriteCache'))
TEX, REGION, SHAPE, COLOR = G+'Texture', G2+'TextureRegion', G2+'PolygonRegion', G+'Color'
M4, A2, PROGRAM = 'com.badlogic.gdx.math.Matrix4', 'com.badlogic.gdx.math.Affine2', G+'glutils.ShaderProgram'
S = 'com.badlogic.gdx.scenes.scene2d.'
IMPORTS = [BATCH, POLY_BATCH, SPRITE, CPU, POLY, CACHE]
TRACE = 'var g=new ShapeTrace(); g.begin(); '
IMAGES = ('var t=new Texture(new GLOnlyTextureData(24,13,0,6408,6408,5121)); var t2=new Texture(new GLOnlyTextureData(8,16,0,6408,6408,5121)); '
          'var region=new TextureRegion(t,2,3,10,5); var region2=new TextureRegion(t2,1,2,4,4); ')
END = 'var out=g.log; g.end(); return out;'
PLAIN = 'new ShaderProgram("attribute vec4 a_position; attribute vec4 a_color; attribute vec2 a_texCoord0;","uniform mat4 u_projTrans; uniform sampler2D u_texture;")'
CUSTOM = 'new ShaderProgram("attribute vec4 a_position;","uniform mat4 u_proj; uniform mat4 u_trans; uniform mat4 u_projTrans; uniform sampler2D u_texture;")'
OWNERS = ((SPRITE, 'SpriteBatch', 'SpriteBatch'), (CPU, 'CpuSpriteBatch', 'CpuSpriteBatch'), (POLY, 'PolygonSpriteBatch', 'PolygonSpriteBatch'), (BATCH, 'Batch', 'SpriteBatch'), (BATCH, 'Batch', 'PolygonSpriteBatch'))


def floats(count, *more):
    return ','.join(['float']*count+list(more))


INTS = 'int,int,int,int'
QUAD = '1,2,0xc,0.25f,0.75f, 1,8,0xc,0.25f,0.5f, 7,8,0xc,0.5f,0.5f, 7,2,0xc,0.5f,0.75f'.replace('0xc', '0.5f')
DRAWS = {
    f'draw({TEX},{floats(2)})': ['b.draw(t,3,4);'],
    f'draw({TEX},{floats(4)})': ['b.draw(t,3,4,20,10);', 'b.draw(t,3,4,-20,10);'],
    f'draw({TEX},{floats(8)})': ['b.draw(t,3,4,20,10,0.1f,0.2f,0.75f,1);'],
    f'draw({TEX},{floats(2, INTS)})': ['b.draw(t,3,4,1,2,12,6);'],
    f'draw({TEX},{floats(4, INTS, "boolean,boolean")})': ['b.draw(t,3,4,20,10,1,2,12,6,false,false);', 'b.draw(t,3,4,20,10,1,2,12,6,true,false);', 'b.draw(t,3,4,20,10,1,2,12,6,false,true);'],
    f'draw({TEX},{floats(9, INTS, "boolean,boolean")})': ['b.draw(t,3,4,5,6,20,10,1,1,0,1,2,12,6,false,false);', 'b.draw(t,3,4,5,6,20,10,2,0.5f,30,1,2,12,6,true,true);', 'b.draw(t,3,4,5,6,20,10,1,1,90,1,2,12,6,true,false);'],
    f'draw({TEX},float[],int,int)': [f'b.draw(t,new float[]{{{QUAD}}},0,20);', f'b.draw(t,new float[]{{9,9,9,9,9,{QUAD},{QUAD}}},5,40);', f'b.draw(t,new float[]{{{QUAD}}},0,15);'],
    f'draw({REGION},{floats(2)})': ['b.draw(region,3,4);'],
    f'draw({REGION},{floats(4)})': ['b.draw(region,3,4,20,10);', 'region.flip(true,false); b.draw(region,3,4,20,10);'],
    f'draw({REGION},{floats(9)})': ['b.draw(region,3,4,5,6,20,10,1,1,0);', 'b.draw(region,3,4,5,6,20,10,2,0.5f,-45);'],
    f'draw({REGION},{floats(9, "boolean")})': ['b.draw(region,3,4,5,6,20,10,1,1,0,true);', 'b.draw(region,3,4,5,6,20,10,2,0.5f,30,false);'],
    f'draw({REGION},{floats(2, A2)})': ['b.draw(region,20,10,new Affine2().setToTrnRotScl(3,4,30,2,0.5f));'],
}
SHAPES = {
    f'draw({SHAPE},{floats(2)})': ['b.draw(shape,3,4);'],
    f'draw({SHAPE},{floats(4)})': ['b.draw(shape,3,4,20,10);'],
    f'draw({SHAPE},{floats(9)})': ['b.draw(shape,3,4,5,6,20,10,1,1,0);', 'b.draw(shape,3,4,5,6,20,10,2,0.5f,30);'],
    f'draw({TEX},float[],int,int,short[],int,int)': [f'b.draw(t,new float[]{{9,9,9,9,9,{QUAD}}},5,20,new short[]{{7,0,1,2,2,3,0,7}},1,6);', f'b.draw(t,new float[]{{{QUAD}}},0,15,new short[]{{0,2,1}},0,3);'],
}
POLYGON = 'var shape=new PolygonRegion(region,new float[]{0,0,8,1,6,5,1,4},new short[]{0,1,2,0,2,3}); '


def make(kind, name, size=8):
    return f'{kind} b=new {name}({size}); '


def drawing():
    for owner, kind, name in OWNERS:
        start = TRACE + IMAGES + make(kind, name) + 'b.setColor(0.5f,1,0.25f,1); g.log=""; g.only=true; '
        caught = 'try {{ {} }} catch(Exception e) {{ g.log+=e.getMessage(); }} '
        for method, bodies in DRAWS.items():
            if name == 'CpuSpriteBatch':  # only whole sprites
                bodies = [body for body in bodies if ',0,15)' not in body]
            for body in bodies:
                yield owner, method, start + 'b.begin(); ' + body + ' ' + body + ' b.end(); ' + END if 'flip' not in body else start + 'b.begin(); ' + body + ' b.end(); ' + END
            yield owner, method, start + 'b.begin(); b.draw(t2,0,0); ' + bodies[0] + ' b.draw(t2,1,1); b.end(); ' + END
            yield owner, method, start + caught.format(bodies[0]) + END
            tight = TRACE + IMAGES + make(kind, name, 1 if 'Polygon' not in name else 4) + 'g.log=""; g.only=true; b.begin(); '
            yield owner, method, tight + bodies[0] + ' ' + bodies[0] + ' b.end(); ' + END
            if name == 'CpuSpriteBatch':
                for move in ('new Matrix4().setToTranslation(100,50,0)', 'new Matrix4().setToRotation(0,0,1,30).scale(2,3,1)', 'new Affine2().setToTrnRotScl(3,4,30,2,0.5f)'):
                    yield owner, method, start + f'b.begin(); b.setTransformMatrix({move}); ' + bodies[-1] + ' b.end(); ' + caught.format(bodies[0]) + END
                    yield owner, method, tight.replace('b.begin(); ', '') + f'b.setTransformMatrix(new Matrix4().setToTranslation(7,8,0)); b.begin(); b.setTransformMatrix({move}); ' + bodies[0] + ' ' + bodies[0] + ' b.end(); ' + END
    for owner, kind in ((POLY, 'PolygonSpriteBatch'), (POLY_BATCH, 'PolygonBatch')):
        for method, bodies in SHAPES.items():
            start = TRACE + IMAGES + POLYGON + make(kind, 'PolygonSpriteBatch') + 'b.setColor(0.5f,1,0.25f,1); g.log=""; g.only=true; '
            for body in bodies:
                yield owner, method, start + 'b.begin(); ' + body + ' b.draw(region2,0,0); ' + body + ' b.end(); ' + END
                yield owner, method, start + 'b.begin(); ' + body + ' ' + body + ' ' + body + ' b.end(); ' + END
            yield owner, method, start + f'try {{ {bodies[0]} }} catch(Exception e) {{ g.log+=e.getMessage(); }} ' + END
    for count in (2, 5, 9):
        quads = ','.join([QUAD]*count)
        for size, name in ((3, 'SpriteBatch'), (3, 'CpuSpriteBatch'), (9, 'PolygonSpriteBatch'), (12, 'PolygonSpriteBatch')):
            yield G2+name, f'draw({TEX},float[],int,int)', TRACE + IMAGES + make(name, name, size) + f'g.log=""; g.only=true; b.begin(); b.draw(t,1,1,2,2); b.draw(t,new float[]{{{quads}}},0,{count*20}); b.end(); g.log+=b.renderCalls; ' + END
    yield CPU, f'draw({TEX},float[],int,int)', TRACE + IMAGES + make('CpuSpriteBatch', 'CpuSpriteBatch') + f'b.begin(); g.log=""; try {{ b.draw(t,new float[]{{{QUAD}}},0,15); }} catch(Exception e) {{ g.log+=e.getMessage(); }} ' + END


def construction():
    for name in ('SpriteBatch', 'CpuSpriteBatch', 'PolygonSpriteBatch'):
        owner, few = G2+name, 8 if name[0] == 'P' else 2
        forms = [('<init>()', f'new {name}()'), ('<init>(int)', f'new {name}({few})'), (f'<init>(int,{PROGRAM})', f'new {name}({few},{PLAIN})')]
        if name[0] == 'P':
            forms.append((f'<init>(int,int,{PROGRAM})', f'new {name}(8,3,{PLAIN})'))
        for method, value in forms:
            start = TRACE + IMAGES + 'g.log=""; ' + f'var b={value}; '
            yield owner, method, start + END
            yield owner, method, start + 'g.log=""; b.begin(); b.draw(region,1,2); b.draw(t,3,4); b.end(); g.log+=b.getColor()+g.matrix(b.getProjectionMatrix())+g.matrix(b.getTransformMatrix()); ' + END
            yield owner, method, start + 'g.log=""; b.dispose(); g.log+="|"+b.getShader().isCompiled(); ' + END
        yield owner, '<init>(int)', TRACE + f'g.log=""; try {{ new {name}({40000 if name[0] == "P" else 9000}); }} catch(Exception e) {{ g.log+=e.getMessage(); }} ' + END
    yield SPRITE, 'createDefaultShader()', TRACE + 'var p=SpriteBatch.createDefaultShader(); g.log=g.line(p.getVertexShaderSource()+p.getFragmentShaderSource()); ' + END
    yield SPRITE, 'createDefaultShader()', TRACE + 'g.fail=true; try { SpriteBatch.createDefaultShader(); } catch(Exception e) { g.log=g.line(e.getMessage()); } ' + END
    for field in ('defaultVertexDataType', 'overrideVertexType'):
        yield SPRITE, field, f'return SpriteBatch.{field}==' + ('VertexDataType.VertexBufferObject;' if field[0] == 'd' else 'null;')
        for data in ('VertexArray', 'VertexBufferObject'):
            for name in ('SpriteBatch', 'CpuSpriteBatch'):
                yield SPRITE, field, TRACE + IMAGES + f'g.log=""; var saved=SpriteBatch.{field}; SpriteBatch.{field}=VertexDataType.{data}; var b=new {name}(4); SpriteBatch.{field}=saved; b.begin(); b.draw(region,1,2); b.draw(t,3,4); b.flush(); b.draw(t2,3,4); b.end(); b.dispose(); ' + END


def state():
    late = 'b.draw(t,1,2); '
    for owner, kind, name in OWNERS:
        start = TRACE + IMAGES + make(kind, name, 20) + 'g.log=""; '
        only = start + 'g.only=true; '
        caught = 'try {{ {} }} catch(Exception e) {{ g.log+=e.getMessage(); }} '
        tail = 'g.log+=b.isDrawing(); ' + END
        for step in ('b.begin();', 'b.begin(); b.begin();', 'b.begin(); b.end(); b.begin(); '):
            yield owner, 'begin()', start + caught.format(step) + tail
            yield owner, 'isDrawing()', start + caught.format(step) + tail
        for step in ('b.end();', 'b.begin(); b.end();', 'b.begin(); b.draw(t,1,2); b.end(); b.begin(); b.draw(t,1,2); b.end();', 'b.disableBlending(); b.begin(); b.end();'):
            yield owner, 'end()', start + caught.format(step) + tail
        for step in ('b.flush();', 'b.begin(); b.flush(); b.end();', 'b.begin(); b.draw(t,1,2); b.flush(); b.draw(t,1,2); b.flush(); b.flush(); b.end();'):
            yield owner, 'flush()', start + step + ' ' + tail
        for edit in ('b.setColor(new Color(1,0.5f,0,1)); ', 'b.setColor(0.25f,0.5f,0,1); ', 'b.setPackedColor(new Color(0,0.5f,1,0.5f).toFloatBits()); ', 'b.getColor().set(0,1,0,1); ', 'var c=new Color(0,0,1,1); b.setColor(c); c.set(1,1,1,1); '):
            method = 'setPackedColor(float)' if 'Packed' in edit else 'getColor()' if 'get' in edit else f'setColor({COLOR})' if 'Color(new' in edit or 'Color(c)' in edit else f'setColor({floats(4)})'
            for member in {method, 'getColor()', 'getPackedColor()'}:
                yield owner, member, only + edit + 'b.begin(); b.draw(region,1,2); b.end(); g.log+=b.getColor()+"/"+(b.getPackedColor()==b.getColor().toFloatBits()); ' + END
        blend = 'g.log+=b.getBlendSrcFunc()+"/"+b.getBlendDstFunc()+"/"+b.getBlendSrcFuncAlpha()+"/"+b.getBlendDstFuncAlpha()+b.isBlendingEnabled(); ' + END
        run = start + 'b.begin(); ' + late + '{}' + late + 'b.end(); ' + blend
        yield owner, 'disableBlending()', run.replace('{}', 'b.disableBlending(); b.disableBlending(); ')
        yield owner, 'enableBlending()', run.replace('{}', 'b.disableBlending(); b.enableBlending(); b.enableBlending(); ')
        yield owner, 'isBlendingEnabled()', start + 'var one=b.isBlendingEnabled(); b.disableBlending(); g.log+=one+"/"+b.isBlendingEnabled(); b.enableBlending(); g.log+=b.isBlendingEnabled(); ' + END
        for functions in ('1,771', '770,771', '-1,-1'):
            yield owner, 'setBlendFunction(int,int)', run.replace('{}', f'b.setBlendFunction({functions}); ')
            for getter in ('getBlendSrcFunc()', 'getBlendDstFunc()'):
                yield owner, getter, start + f'b.setBlendFunction({functions}); g.log+=b.{getter}; ' + END
        for functions in ('1,771,770,1', '770,771,770,771', '774,768,1,0'):
            yield owner, f'setBlendFunctionSeparate({INTS})', run.replace('{}', f'b.setBlendFunctionSeparate({functions}); ')
            for getter in ('getBlendSrcFunc()', 'getBlendDstFunc()', 'getBlendSrcFuncAlpha()', 'getBlendDstFuncAlpha()'):
                yield owner, getter, start + f'b.setBlendFunctionSeparate({functions}); g.log+=b.{getter}; ' + END
        both = 'g.log+=g.matrix(b.getProjectionMatrix())+g.matrix(b.getTransformMatrix()); ' + END
        for word in ('Projection', 'Transform'):
            for value in ('new Matrix4().setToTranslation(7,8,0)', 'new Matrix4().setToScaling(2,3,1)', 'new Matrix4()'):
                step = f'b.set{word}Matrix({value}); '
                for member in (f'set{word}Matrix({M4})', f'get{word}Matrix()'):
                    yield owner, member, start + step + 'b.begin(); ' + late + 'b.end(); ' + both
                    yield owner, member, start + 'b.begin(); ' + late + step + late + 'b.end(); ' + both
        shader = f'var p={PLAIN}; g.log=""; '
        for step in ('b.setShader(p); b.begin(); ' + late + 'b.end(); ', 'b.begin(); ' + late + 'b.setShader(p); ' + late + 'b.end(); ', 'b.setShader(p); b.begin(); ' + late + 'b.setShader(p); ' + late + 'b.setShader(null); b.end(); '):
            yield owner, f'setShader({PROGRAM})', start + shader + step + 'g.log+=b.getShader()==p; ' + END
            yield owner, 'getShader()', start + shader + 'var one=b.getShader(); ' + step + 'g.log+=(b.getShader()==p)+"/"+(b.getShader()==one)+one.isCompiled(); ' + END
        if owner not in (BATCH, CPU):
            yield owner, 'dispose()', start + 'b.dispose(); ' + END
            most = 'maxTrianglesInBatch' if name[0] == 'P' else 'maxSpritesInBatch'
            for field in ('renderCalls', 'totalRenderCalls', most):
                for step in ('', 'b.begin(); b.draw(t,1,2); b.draw(t,1,2); b.draw(t2,1,2); b.end(); ', 'b.begin(); b.draw(t,1,2); b.end(); b.begin(); b.draw(t,1,2); b.draw(t,1,2); b.draw(t,1,2); b.end(); b.begin(); b.end(); ', f'b.{field}=7; b.begin(); b.draw(t,1,2); b.end(); '):
                    yield owner, field, only + step + f'g.log=""+b.{field}; ' + END
    for real in ('', 'b.setTransformMatrix(new Matrix4().setToTranslation(7,8,0)); ', 'b.setTransformMatrix(new Affine2().setToScaling(2,4)); '):
        for next in ('new Matrix4().setToTranslation(7,8,0)', 'new Affine2().setToTrnRotScl(3,4,30,2,0.5f)', 'new Matrix4()', 'new Affine2().setToScaling(2,4)'):
            start = TRACE + IMAGES + make('CpuSpriteBatch', 'CpuSpriteBatch') + real + 'g.log=""; '
            for member in (f'setTransformMatrix({A2 if "Affine" in next else M4})', 'getTransformMatrix()', 'flushAndSyncTransformMatrix()'):
                sync = 'b.flushAndSyncTransformMatrix(); ' if 'Sync' in member else ''
                yield CPU, member, start + f'b.begin(); b.draw(t,1,2); b.setTransformMatrix({next}); ' + sync + 'b.draw(region,1,2); g.log+=g.matrix(b.getTransformMatrix()); b.end(); ' + END
                yield CPU, member, start + f'b.setTransformMatrix({next}); b.begin(); b.draw(region,1,2); b.end(); g.log+=g.matrix(b.getTransformMatrix()); ' + END
    yield CPU, 'flushAndSyncTransformMatrix()', TRACE + make('CpuSpriteBatch', 'CpuSpriteBatch') + 'b.begin(); b.setTransformMatrix(new Matrix4().setToScaling(0,1,1)); g.log=""; try { b.flushAndSyncTransformMatrix(); } catch(Exception e) { g.log+=e.getMessage(); } ' + END


def cached():
    adds = {
        f'add({TEX},{floats(2)})': ['s.add(t,3,4);'],
        f'add({TEX},{floats(2, INTS)})': ['s.add(t,3,4,1,2,12,6);'],
        f'add({TEX},{floats(2, "int,int", floats(5))})': ['s.add(t,3,4,12,6,0.1f,0.2f,0.75f,1,0.5f);'],
        f'add({TEX},{floats(4, INTS, "boolean,boolean")})': ['s.add(t,3,4,20,10,1,2,12,6,false,false);', 's.add(t,3,4,20,10,1,2,12,6,true,true);'],
        f'add({TEX},{floats(9, INTS, "boolean,boolean")})': ['s.add(t,3,4,5,6,20,10,1,1,0,1,2,12,6,false,false);', 's.add(t,3,4,5,6,20,10,2,0.5f,30,1,2,12,6,true,false);'],
        f'add({TEX},float[],int,int)': [f's.add(t,new float[]{{9,9,9,9,9,{QUAD},{QUAD}}},5,20);', f's.add(t,new float[]{{{QUAD},{QUAD}}},0,30);'],
        f'add({REGION},{floats(2)})': ['s.add(region,3,4);'],
        f'add({REGION},{floats(4)})': ['s.add(region,3,4,20,10);'],
        f'add({REGION},{floats(9)})': ['s.add(region,3,4,5,6,20,10,1,1,0);', 's.add(region,3,4,5,6,20,10,2,0.5f,-45);'],
        f'add({G2}Sprite)': ['var one=new Sprite(region); one.setPosition(5,6); one.setRotation(30); one.setColor(1,0,0,1); s.add(one);'],
    }
    caught = 'try {{ {} }} catch(Exception e) {{ g.log+=e.getMessage(); }} '
    for indexed in ('true', 'false'):
        make_one = TRACE + IMAGES + f'var s=new SpriteCache(6,{indexed}); s.setColor(0.5f,1,0.25f,1); g.log=""; g.only=true; '
        for method, bodies in adds.items():
            for body in bodies:
                yield CACHE, method, make_one + 's.beginCache(); s.add(t2,0,0); ' + body + ' var id=s.endCache(); s.begin(); s.draw(id); s.end(); ' + END
            yield CACHE, method, make_one + caught.format(bodies[0]) + END
        steps = {
            'beginCache()': ['s.beginCache(); s.beginCache();', 's.beginCache(); s.add(t,1,2); s.endCache(); s.beginCache(); s.add(t2,3,4); g.log+=s.endCache(); s.begin(); s.draw(0); s.draw(1);', 's.begin(); s.beginCache();'],
            'beginCache(int)': ['s.beginCache(); s.add(t,1,2); s.add(t,3,4); s.endCache(); s.beginCache(); s.add(t2,3,4); s.endCache(); s.beginCache(0); s.add(t2,5,6); g.log+=s.endCache(); s.begin(); s.draw(0); s.draw(1);',
                                's.beginCache(); s.add(t,1,2); s.endCache(); s.beginCache(0); s.add(t2,5,6); s.add(t2,7,8); g.log+=s.endCache(); s.begin(); s.draw(0);',
                                's.beginCache(); s.beginCache(0);', 's.begin(); s.beginCache(0);', 's.beginCache(3);'],
            'endCache()': ['s.endCache();', 's.beginCache(); s.endCache(); s.begin(); s.draw(0);',
                           's.beginCache(); s.add(t,1,2); s.endCache(); s.beginCache(); s.add(t2,3,4); s.endCache(); s.beginCache(0); s.add(t2,5,6); s.add(t,5,6); s.endCache();'],
            'clear()': ['s.beginCache(); s.add(t,1,2); s.endCache(); s.clear(); s.beginCache(); s.add(t2,3,4); g.log+=s.endCache(); s.begin(); s.draw(0); s.end(); s.clear(); s.begin(); s.draw(0);'],
            'draw(int)': ['s.draw(0);', 's.beginCache(); s.add(t,1,2); s.add(t2,1,2); s.add(t2,3,4); s.endCache(); s.begin(); s.draw(0); g.log+=s.renderCalls;'],
            'draw(int,int,int)': ['s.draw(0,1,2);'] + [f's.beginCache(); s.add(t,1,2); s.endCache(); s.beginCache(); s.add(t,1,2); s.add(t,5,6); s.add(t2,1,2); s.add(t2,3,4); s.endCache(); s.begin(); s.draw(1,{part}); g.log+=s.renderCalls;' for part in ('0,1', '0,3', '1,2', '0,9')],
            'begin()': ['s.begin(); s.begin();', 's.beginCache(); s.begin();', 's.begin(); s.end(); s.begin();'],
            'end()': ['s.end();', 's.begin(); s.end();', 's.begin(); s.end(); s.end();'],
            'isDrawing()': ['g.log+=s.isDrawing(); s.begin(); g.log+=s.isDrawing(); s.end();'],
        }
        for method, bodies in steps.items():
            for body in bodies:
                yield CACHE, method, make_one + caught.format(body) + 'g.log+=s.isDrawing(); ' + END
                yield CACHE, method, make_one.replace('g.only=true; ', '') + caught.format(body) + END
        fill = 's.beginCache(); s.add(region,1,2); s.endCache(); '
        show = 's.begin(); s.draw(0); s.end(); '
        matrix = 'g.log+=g.matrix(s.getProjectionMatrix())+g.matrix(s.getTransformMatrix()); ' + END
        for word in ('Projection', 'Transform'):
            for member in (f'set{word}Matrix({M4})', f'get{word}Matrix()'):
                yield CACHE, member, make_one.replace('g.only=true; ', '') + fill + f's.set{word}Matrix(new Matrix4().setToTranslation(7,8,0)); ' + show + matrix
                yield CACHE, member, make_one + 's.begin(); ' + caught.format(f's.set{word}Matrix(new Matrix4());') + matrix
        for edit in ('s.setColor(new Color(1,0.5f,0,1)); ', 's.setColor(0.25f,0.5f,0,1); ', 's.setPackedColor(new Color(0,0.5f,1,0.5f).toFloatBits()); ', 's.getColor().set(0,1,0,1); '):
            method = 'setPackedColor(float)' if 'Packed' in edit else 'getColor()' if 'get' in edit else f'setColor({COLOR})' if 'new' in edit else f'setColor({floats(4)})'
            for member in {method, 'getColor()', 'getPackedColor()'}:
                yield CACHE, member, make_one + edit + fill + show + 'g.log+=s.getColor()+"/"+(s.getPackedColor()==s.getColor().toFloatBits()); ' + END
        for member in (f'setShader({PROGRAM})', 'getCustomShader()'):
            yield CACHE, member, make_one.replace('g.only=true; ', '') + f'var p={CUSTOM}; g.log=""; {fill} s.setShader(p); g.log+=s.getCustomShader()==p; {show} s.setShader(null); {show} g.log+=s.getCustomShader()==null; ' + END
        for field in ('renderCalls', 'totalRenderCalls'):
            yield CACHE, field, make_one + fill + show + show + f'var one=s.{field}; s.{field}=9; s.begin(); s.draw(0); s.draw(0); g.log=one+"/"+s.{field}; ' + END
        for form, value in ((f'<init>(int,boolean)', f'new SpriteCache(2,{indexed})'), (f'<init>(int,{PROGRAM},boolean)', f'new SpriteCache(2,SpriteBatch.createDefaultShader(),{indexed})')) + ((('<init>()', 'new SpriteCache()'),) if indexed == 'true' else ()):
            start = TRACE + IMAGES + 'g.log=""; ' + f'var s={value}; '
            yield CACHE, form, start + 'g.log+=g.matrix(s.getProjectionMatrix())+s.getColor()+s.renderCalls; ' + END
            yield CACHE, form, start + 'g.only=true; ' + fill + 's.beginCache(); s.add(t,1,2); ' + ('' if 'e()' in value else caught.format('s.add(t,3,4);')) + END
            yield CACHE, 'dispose()', start + 'g.log=""; s.dispose(); ' + END
    yield CACHE, '<init>(int,boolean)', TRACE + 'g.log=""; try { new SpriteCache(9000,true); } catch(Exception e) { g.log+=e.getMessage(); } ' + END


def stages():
    # Any setDebug(true) enables Stage's static debug pass for good, so both sides start with it on.
    view = TRACE + 'var view=new ViewTrace(); view.prepare(); g.install(); ' + IMAGES + 'g.log=""; '
    for method, value in (('<init>()', 'new Stage()'), ('<init>(com.badlogic.gdx.utils.viewport.Viewport)', 'new Stage(new FitViewport(320,180))')):
        yield S+'Stage', method, view + f'var s={value}; ' + END
        yield S+'Stage', method, view + f'var s={value}; g.log=""; var a=new Image(new TextureRegionDrawable(region)); a.setPosition(20,30); s.addActor(a); a.setDebug(true); a.setDebug(false); s.getViewport().update(640,360,true); s.draw(); g.log+=Math.round(s.getWidth())+"/"+Math.round(s.getHeight()); ' + END
        yield S+'Stage', method, view + f'var s={value}; g.log=""; s.dispose(); ' + END
        yield S+'Stage', 'getBatch()', view + f'var s={value}; var b=s.getBatch(); g.log=""+(b!=null)+(s.getBatch()==b); ' + END


def fixtures():
    yield from construction()
    yield from drawing()
    yield from state()
    yield from cached()
    yield from stages()


TYPES = {'Batch': ('new PolygonSpriteBatch(4)', 'new SpriteCache(1,true)'), 'PolygonBatch': ('new PolygonSpriteBatch(4)', 'new SpriteBatch(1)'), 'SpriteBatch': ('new CpuSpriteBatch(1)', 'new PolygonSpriteBatch(4)'),
         'CpuSpriteBatch': ('new CpuSpriteBatch(1)', 'new SpriteBatch(1)'), 'PolygonSpriteBatch': ('new PolygonSpriteBatch(4)', 'new SpriteBatch(1)'), 'SpriteCache': ('new SpriteCache(1,true)', 'new SpriteBatch(1)')}


def type_checks():
    for name in TYPES:
        yield G2+name, '@type', f'batch{name}Type()'


def cases():
    yield from type_checks()
    for i, (owner, method, _) in enumerate(fixtures()):
        if owner == CPU and not method.startswith(('draw', '<init>', 'flushAnd', 'getTransform', 'setTransform')):
            owner = SPRITE  # inherited
        yield owner, method, f'batchCase{i}()'


def ts(body):
    text = re.sub(r'\b(PolygonBatch|Batch|SpriteBatch|CpuSpriteBatch|PolygonSpriteBatch) b=', r'const b:\1=', convert(body))
    return re.sub(r'new (?:float|short)\[\]\{([^}]*)\}', r'[\1]', text)


def helpers(language):
    java = language == 'java'
    for name, (value, other) in TYPES.items():
        if java:
            yield f'static Object batch{name}Type() {{ {TRACE} Object wide={value}; Object other={other}; g.end(); return wide instanceof {name} && !(other instanceof {name}); }}\n'
        else:
            yield f'function batch{name}Type() {{ {TRACE} const wide:unknown={value}; const other:unknown={other}; g.end(); return ClassReflection.isInstance({name},wide) && !ClassReflection.isInstance({name},other); }}\n'
    for i, (_, _, body) in enumerate(fixtures()):
        yield f'static Object batchCase{i}() {{ {body} }}\n' if java else f'function batchCase{i}():any {{ {ts(body)} }}\n'


def imports(directory):
    M = f'"{ROOT}/modules/gdx/'
    names = [owner.split('.')[-1] for owner in IMPORTS[2:]]
    return ''.join(f'import {owner};\n' for owner in IMPORTS[1:]), f'import {{{", ".join(names)}}} from {M}batches.c";\nimport {{PolygonBatch}} from {M}contracts.c";\n'
