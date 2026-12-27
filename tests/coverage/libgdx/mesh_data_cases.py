"""Explicit client-side vertex arrays, indexed geometry and strided transforms."""
import re
G='com.badlogic.gdx.graphics.'
M='com.badlogic.gdx.math.'
MESH=G+'Mesh'
BOX=M+'collision.BoundingBox'
V3=M+'Vector3'
M4=M+'Matrix4'
M3=M+'Matrix3'
LAYOUT=G+'VertexAttributes'
ATTR=G+'VertexAttribute'
KIND=MESH+'$VertexDataType'
IMPORTS=[(name,'records.c') for name in (MESH,LAYOUT,ATTR)] + [(KIND.replace('$','.'),'contracts.c'),('com.badlogic.gdx.utils.reflect.ClassReflection','contracts.c'),(V3,'vector3.c'),(BOX,'vector3.c'),(M4,'math.c'),(M3,'math.c')]
IMPORTS.append(('com.badlogic.gdx.Gdx','game.c'))
FIELDS='VertexAttribute.Position(),VertexAttribute.TexCoords(0)'
NEW='var layout=new VertexAttributes('+FIELDS+'); var m=new Mesh(VertexDataType.VertexArray,true,7,9,layout); '
DATA='new float[]{1,2,3,0,1,-4,3,0,1,1,2,1,-2,1,0,9,-7,3,0,0}'
ORDER='new short[]{2,0,1,1,0,2}'
READY=NEW+'m.setVertices('+DATA+'); m.setIndices('+ORDER+'); '
MAT='new Matrix4().setToTranslation(2,5,-1)'
UV='new Matrix3().setToScaling(3,2)'


def fixtures():
    ctor=f'<init>({KIND},boolean,int,int,'
    yield ctor+LAYOUT+')', NEW+'return m.getVertexAttributes()==layout;'
    yield ctor+ATTR+'[])', 'var m=new Mesh(VertexDataType.VertexArray,false,4,0,'+FIELDS+'); return m.getVertexSize();'
    for setup in (NEW,READY):
        for method in ('getNumVertices','getMaxVertices','getNumIndices','getMaxIndices','getVertexSize','isInstanced'):
            yield method+'()',setup+'return m.'+method+'();'
        yield 'getVertexAttributes()',setup+'return m.getVertexAttributes()==layout;'
        for mode in (1,16,8):
            yield 'getVertexAttribute(int)',setup+f'return m.getVertexAttribute({mode})==layout.findByUsage({mode});'
    for key,call,read in [('setVertices(float[])','m.setVertices('+DATA+')','m.getNumVertices()'),('setVertices(float[],int,int)','m.setVertices('+DATA+',5,10)','m.getNumVertices()'),('setIndices(short[])','m.setIndices('+ORDER+')','m.getNumIndices()'),('setIndices(short[],int,int)','m.setIndices('+ORDER+',1,4)','m.getNumIndices()')]:
        yield key,NEW+'return '+call+'==m;'
        yield key,NEW+call+'; return '+read+';'
    for sig,args in [('float[]','out'),('int,float[]','3,out'),('int,int,float[]','2,6,out'),('int,int,float[],int','4,5,out,2')]:
        prefix=READY+'var out=new float[8]; var v=m.getVertices('+args+'); '
        for expr in ['v==out']+['out['+str(i)+']' for i in range(8)]:
            yield 'getVertices('+sig+')',prefix+'return '+expr+';'
    for sig,args in [('short[]','out'),('short[],int','out,1'),('int,short[],int','2,out,1'),('int,int,short[],int','1,3,out,3')]:
        prefix=READY+'var out=new short[8]; m.getIndices('+args+'); '
        for i in range(8):
            yield 'getIndices('+sig+')',prefix+f'return out[{i}];'
    for key,call in [('updateVertices(int,float[])','m.updateVertices(2,new float[]{4,5,6})'),
                     ('updateVertices(int,float[],int,int)','m.updateVertices(3,'+DATA+',6,3)'),
                     ('scale(float,float,float)','m.scale(-1,2,3)'),
                     (f'transform({M4})',f'm.transform({MAT})'),
                     (f'transform({M4},int,int)',f'm.transform({MAT},1,2)'),
                     (f'transformUV({M3})',f'm.transformUV({UV})')]:
        for i in range(20):
            yield key,READY+call+f'; var out=new float[20]; m.getVertices(out); return out[{i}];'
    for sig,call in [(f'transform({M4},float[],int,int,int,int,int)',f'Mesh.transform({MAT},out,5,0,3,1,2)'),
                     (f'transformUV({M3},float[],int,int,int,int)',f'Mesh.transformUV({UV},out,5,3,1,2)')]:
        for i in range(20):yield sig,'var out='+DATA+'; '+call+f'; return out[{i}];'
    for name in ('calculateBoundingBox','extendBoundingBox'):
        options=[(f'{BOX},int,int','out,1,2'),(f'{BOX},int,int,{M4}','out,0,3,'+MAT)]
        if name=='calculateBoundingBox':options += [('', ''),(BOX,'out')]
        for sig,args in options:
            start='var out=m.calculateBoundingBox(); ' if not args else f'var out=new BoundingBox(); m.{name}({args}); '
            for field in ('min.x','min.y','min.z','max.x','max.y','max.z'):
                yield f'{name}({sig})',READY+start+'return out.'+field+';'
    for params,xyz in [(V3,'new Vector3(1,2,3)'),('float,float,float','1,2,3')]:
        for sig,args in [('', ''),(',int,int',',2,3'),(',int,int,'+M4,',0,3,'+MAT)]:
            yield 'calculateRadius('+params+sig+')',READY+'return m.calculateRadius('+xyz+args+');'
    yield f'calculateRadiusSquared(float,float,float,int,int,{M4})',READY+'return m.calculateRadiusSquared(1,2,3,0,3,'+MAT+');'
    for dimensions in (1, 2, 3):
        # A nonzero offset and no indices select the other bounds path.
        setup = ('var layout=new VertexAttributes(VertexAttribute.TexCoords(0),'
                 f'new VertexAttribute(1,{dimensions},"a_position")); '
                 'var m=new Mesh(VertexDataType.VertexArray,true,7,0,layout); '
                 f'm.setVertices({DATA},0,{4*(dimensions+2)}); ')
        for field in ('min.x','min.y','min.z','max.x','max.y','max.z'):
            yield 'calculateBoundingBox()', setup+'return m.calculateBoundingBox().'+field+';'
            yield f'calculateBoundingBox({BOX},int,int,{M4})', setup+f'return m.calculateBoundingBox(new BoundingBox(),1,2,{MAT}).'+field+';'
        for i in range(2, 2+dimensions):
            yield f'transform({M4})', setup+f'm.transform({MAT}); var out=new float[20]; m.getVertices(out); return out[{i}];'
    for signature,call in [('calculateBoundingBox()', 'm.calculateBoundingBox()'),
                           ('getVertices(float[])', 'm.getVertices(new float[6])'),
                           ('getIndices(short[])', 'm.getIndices(new short[3])')]:
        yield signature, NEW+'try { '+call+'; return 0; } catch(Exception e) {return 1;}'
    yield 'setIndices(short[])', NEW+'m.setIndices(new short[]{-1,32767,-32768}); var out=new short[3]; m.getIndices(out); return out[0]+out[1]+out[2];'
    yield 'updateVertices(int,float[])', READY+'return m.updateVertices(0,new float[]{1,2})==m;'
    yield 'updateVertices(int,float[],int,int)', READY+'return m.updateVertices(0,'+DATA+',2,3)==m;'
    reset='Mesh.clearAllMeshes(Gdx.app); '
    yield 'getManagedStatus()',reset+NEW+'return Mesh.getManagedStatus();'
    yield 'dispose()',reset+NEW+'m.dispose(); return Mesh.getManagedStatus();'
    yield 'clearAllMeshes(com.badlogic.gdx.Application)',reset+NEW+reset+'return Mesh.getManagedStatus();'
    for key,call in [('getVertices(int,int,float[],int)','m.getVertices(-1,2,new float[4],0)'),('getIndices(int,int,short[],int)','m.getIndices(1,9,new short[10],0)'),(f'calculateBoundingBox({BOX},int,int)','m.calculateBoundingBox(new BoundingBox(),3,10)'),('calculateRadius(float,float,float,int,int)','m.calculateRadius(0,1,0,1,8)')]:
        yield key,READY+'try { '+call+'; return 0; } catch(Exception e) {return 1;}'


def type_checks():
    yield MESH,'@type','clientMeshIdentity()'


def cases():
    yield from type_checks()
    for i,(sig,_) in enumerate(fixtures()):yield MESH,sig,f'clientMeshCase{i}()'


def helpers(language):
    java=language=='java'
    if java:
        yield ('static Object clientMeshIdentity() { '+NEW+'Object a=m; Object other=layout; if(!(a instanceof Mesh)||other instanceof Mesh)return -1; Mesh alias=(Mesh)a; alias.setVertices('+DATA+'); int n=m.getNumVertices(); m.dispose(); return n;}\n')
    else:
        yield ('function clientMeshIdentity() { '+NEW.replace('var ','const ')+'const a:unknown=m; if(!ClassReflection.isInstance(Mesh,a)||ClassReflection.isInstance(Mesh,layout))return -1; const alias=a as Mesh; alias.setVertices('+DATA.replace('new float[]{','[').replace('}',']')+'); const n=m.getNumVertices(); m.dispose(); return n;}\n')
    for i,(_,body) in enumerate(fixtures()):
        if 'var m=new Mesh(' in body and 'm.dispose()' not in body:
            end=body.index('; ',body.index('var m=new Mesh('))+2
            body=body[:end]+'try { '+body[end:]+' } finally {m.dispose();}'
        if java:yield f'static Object clientMeshCase{i}() {{ {body} }}\n'
        else:
            body=re.sub(r'new (?:float|short)\[\]\{([^}]+)\}',r'[\1]',body).replace('var ','const ')
            body=re.sub(r'new (?:float|short)\[(\d+)\]',r'new Array<number>(\1).fill(0)',body).replace('catch(Exception e)','catch(e)')
            yield f'function clientMeshCase{i}() {{ {body} }}\n'
