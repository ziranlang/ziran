"""Probe real MeshBuilder storage and MeshPartBuilder dispatch before GPU upload."""
import re
import mesh_cases as mesh
import vertex_cases as layout

BUILDER = mesh.G+'utils.MeshBuilder'
INTERFACE = mesh.G+'utils.MeshPartBuilder'
MATRIX = mesh.GDX+'math.Matrix4'
REGION = mesh.GDX+'graphics.g2d.TextureRegion'
IMPORTS = [(n,'records.c') for n in (BUILDER,INTERFACE,mesh.INFO.replace('$','.'),mesh.PART,layout.OWNER,layout.ATTRIBUTE)]
IMPORTS += [(mesh.V3,'vector3.c'),(mesh.V2,'gdx.c'),(mesh.COLOR,'color.c'),(MATRIX,'math.c'),
            (REGION,'contracts.c'),('com.badlogic.gdx.utils.reflect.ClassReflection','contracts.c')]
NEW = 'var b=new MeshBuilder(); '
PART = 'var part=b.part("nose",4); '
DATA = 'new float[]{1,2,3,4,5,6,7,8,9}'
VERTICES = 'b.vertex('+DATA+'); '
ORDER = 'new short[]{2,0,2,1,0}'
POINTS = ['new Vector3('+v+')' for v in ('1,2,3','4,5,6','-1,7,8','3,2,-5')]
COLORS = ['new Color(0.5f,1,0.25f,1)','new Color(1,0.25f,0,0.5f)','new Color(0,1,0,1)']
INFO = [f'new VertexInfo().setPos({v})' for v in POINTS]


def caught(body):
    return 'try { '+body+' return "accepted"; } catch(Exception e) {return e.getMessage();}'


def short_args(values):
    return ','.join('(short)'+str(i) for i in values)


def readout(index,indices=False,capacity=64):
    method,kind=('getIndices','short') if indices else ('getVertices','float')
    return f'var out=new {kind}[{capacity}]; b.{method}(out,1); return out[{index+1}];'


def lifecycle():
    for expr in ('b.getAttributes()==null','b.getMeshPart()==null','b.lastIndex()','b.getPrimitiveType()'):
        yield '<init>()',NEW+'return '+expr+';'
    for mask in (1,3,5,9,17,31,255):
        for expr in ('vertexSize','size()','getMask()'):
            yield 'createAttributes(long)',f'return MeshBuilder.createAttributes({mask}).{expr};'
        for index in range((mask & 31).bit_count()):
            for member in ('alias','offset'):
                yield 'createAttributes(long)',f'return MeshBuilder.createAttributes({mask}).get({index}).{member};'
    yield 'createAttributes(long)',caught('MeshBuilder.createAttributes(0);')
    manual='new VertexAttributes(VertexAttribute.TexCoords(0),new VertexAttribute(1,2,"p"))'
    for arg,kind in [('19','long'),(manual,layout.OWNER)]:
        for extra in ('',',1'):
            sig='begin('+kind+(',int' if extra else '')+')'
            setup=NEW+f'var layout={arg}; b.begin(layout{extra}); '
            for query in ('getPrimitiveType()','getFloatsPerVertex()','getNumVertices()','getNumIndices()','lastIndex()'):
                yield sig,setup+'return b.'+query+';'
            yield sig,setup+caught(f'b.begin(layout{extra});')
            if kind==layout.OWNER:
                yield sig,setup+'return b.getAttributes()==layout;'
    yield 'begin(long)',NEW+caught('b.begin(8);')
    setup=NEW+'b.begin(1,4); '+PART+VERTICES+'b.index((short)0,(short)1,(short)2); '
    for query in ('getFloatsPerVertex()','getNumVertices()','getNumIndices()'):
        yield query,setup+'return b.'+query+';'
    for expr in ('getNumVertices()','getNumIndices()','lastIndex()','getPrimitiveType()','getMeshPart()==null'):
        yield 'clear()',setup+'b.clear(); return b.'+expr+';'
    for extra in ('',',reuse'):
        sig='part(java.lang.String,int'+(','+mesh.PART if extra else '')+')'
        call=f'b.part("tail",1{extra})'
        init='var reuse=new MeshPart(); '
        yield sig,NEW+init+caught(call+';')
        for expr in ('next==reuse','next==b.getMeshPart()','next.id','next.primitiveType','part.offset','part.size',
                     'part.center.x','part.center.z','part.halfExtents.y','part.radius','b.isVertexTransformationEnabled()'):
            yield sig,setup+init+f'b.setVertexTransform(new Matrix4()); var next={call}; return '+expr+';'
    for indices in (False,True):
        method,kind=('getIndices','short') if indices else ('getVertices','float')
        sig=f'{method}({kind}[],int)'
        for i in (-1,0,2,3 if indices else 8):
            yield sig,setup+readout(i,indices)
        for before,offset in ((NEW,0),(setup,-1),(setup,2)):
            yield sig,before+caught(f'b.{method}(new {kind}[3],{offset});')


def attributes():
    for expr in ('getAttributes()==layout','getMeshPart()==part','getPrimitiveType()','lastIndex()'):
        yield expr.split('==')[0],'var layout=MeshBuilder.createAttributes(1); b.begin(layout); '+PART+VERTICES+'return a.'+expr+';'
    color='var c=new Color(0.5f,1,0.25f,0.75f); '
    for args,types in (('c',mesh.COLOR),('0.5f,1,0.25f,0.75f','float,float,float,float')):
        for i in range(3,7):
            yield f'setColor({types})','b.begin(3); '+color+f'a.setColor({args}); c.set(0,0,0,0); a.vertex(new Vector3(),null,null,null); '+readout(i)
        yield f'setColor({types})','b.begin(5); '+color+f'a.setColor({args}); a.vertex(new Vector3(),null,null,null); var out=new float[4]; b.getVertices(out,0); return out[3]==c.toFloatBits();'
    for args,types in [('0.25f,0.75f,1,0.25f','float,float,float,float'),('new TextureRegion()',REGION),('null',REGION)]:
        for i in (3,4):
            start='b.begin(17); a.setUVRange(1,1,0,0); '
            yield f'setUVRange({types})',start+f'a.setUVRange({args}); a.vertex(new Vector3(),null,null,new Vector2(0.5f,0.25f)); '+readout(i)
    transform='b.begin(9); var m=new Matrix4().setToTranslationAndScaling(4,5,6,2,-3,4); a.setVertexTransform(m); m.idt(); '
    submit='a.vertex(new Vector3(1,2,3),new Vector3(1,2,3),null,null); '
    for expr in ('a.getVertexTransform(m)==m','a.getVertexTransform(m).val[5]','a.getVertexTransform(m).val[12]'):
        yield f'getVertexTransform({MATRIX})',transform+'return '+expr+';'
    for change in ('','a.setVertexTransform(null); ','a.setVertexTransformationEnabled(false); ','a.setVertexTransformationEnabled(false); a.setVertexTransformationEnabled(true); '):
        yield 'isVertexTransformationEnabled()',transform+change+'return a.isVertexTransformationEnabled();'
        sig='setVertexTransformationEnabled(boolean)' if 'Enabled' in change else f'setVertexTransform({MATRIX})'
        for i in range(6):
            yield sig,transform+change+submit+readout(i)


def storage():
    for name,params in [('ensureVertices','7'),('ensureIndices','6'),('ensureCapacity','5,7'),('ensureTriangleIndices','3'),('ensureRectangleIndices','4')]:
        sig=name+'('+','.join(['int']*(1+params.count(',')))+')'
        for mode in (0,1,4):
            yield sig,f'b.begin(1,{mode}); a.{name}({params}); '+VERTICES+'a.index((short)2); '+readout(0,True)
        if name=='ensureTriangleIndices':
            yield sig,'b.begin(1,5); '+caught('a.ensureTriangleIndices(1);')
        yield sig,'b.begin(1,4); '+caught(f'a.{name}(-{params});')
    for n in (1,2,3,4,6,8):
        args=short_args([8,-3,17,12,4,5,1,-32768][:n])
        sig='index('+','.join(['short']*n)+')'
        setup=f'b.begin(1,4); a.index({args}); '
        yield sig,setup+'return b.getNumIndices();'
        for i in range(n):
            yield sig,setup+readout(i,True)
    for extra in ('',',0,3',',1,3'):
        sig='addMesh(float[],short[]'+(',int,int' if extra else '')+')'
        setup='b.begin(1,4); b.vertex(5,4,3); '+f'a.addMesh({DATA},{ORDER}{extra}); '
        for expr in ('b.getNumVertices()','b.getNumIndices()','a.lastIndex()'):
            yield sig,setup+'return '+expr+';'
        for i in range(3):
            yield sig,setup+readout(i,True)
        for i in (0,3,6,8):
            yield sig,setup+readout(i)
    for args in (DATA,'1,2,3,4,5,6,7','1,2'):
        yield 'vertex(float[])','b.begin(1); return a.vertex('+args+');'
        yield 'vertex(float[])','b.begin(1); a.vertex('+args+'); '+readout(2)
    for args,types in [(INFO[0]+'.setCol(1,0,0,1).setUV(0.25f,0.5f)',mesh.INFO),
                       (POINTS[0]+',null,'+COLORS[0]+',new Vector2(0.25f,0.5f)',','.join([mesh.V3,mesh.V3,mesh.COLOR,mesh.V2]))]:
        for i in range(12):
            yield f'vertex({types})',f'b.begin(27); a.vertex({args}); '+readout(i)


def primitives():
    for name,n in [('line',2),('triangle',3),('rect',4)]:
        methods=[([mesh.INFO]*n,INFO[:n]),([mesh.V3]*n,POINTS[:n]),(['short']*n,[short_args([4,-3,2,1][:n])])]
        if n==4:
            methods[1][0].append(mesh.V3)
            methods[1][1].append('new Vector3(0,0,1)')
        else:
            methods.append(([mesh.V3,mesh.COLOR]*n,[value for pair in zip(POINTS[:n],COLORS) for value in pair]))
        if n!=3:
            count=6 if n==2 else 15
            methods.append((['float']*count,[str(i) for i in range(count)]))
        for types,values in methods:
            sig=name+'('+','.join(types)+')'
            call='a.'+name+'('+','.join(values)+'); '
            for mode in ((1,) if n==2 else (1,0,4)):
                setup=f'b.begin(19,{mode}); '+call
                for expr in ('b.getNumVertices()','b.getNumIndices()'):
                    yield sig,setup+'return '+expr+';'
                size=n*2 if n>2 and mode==1 else 6 if n==4 and mode==4 else n
                for i in range(size):
                    yield sig,setup+readout(i,True)
                if types[0]!='short':
                    for i in (0,9*(n-1),12,17):
                        yield sig,setup+readout(i)
            if types[0]=='short':
                yield sig,'b.begin(1,5); '+caught(call)


SHAPES = ('PatchShapeBuilder','BoxShapeBuilder','SphereShapeBuilder',
          'EllipseShapeBuilder','CylinderShapeBuilder','ConeShapeBuilder','CapsuleShapeBuilder','ArrowShapeBuilder')
SHAPE_PACKAGE = mesh.G+'utils.shapebuilders.'
BOUNDS = mesh.GDX+'math.collision.BoundingBox'
IMPORTS += [(SHAPE_PACKAGE+name,'records.c') for name in SHAPES]+[(BOUNDS,'vector3.c')]


def shape_arguments():
    normal='new Vector3(0,0,1)'
    corners=['new Vector3('+v+')' for v in ('-1,-2,-3','-1,2,-3','1,-2,-3','1,2,-3','-1,-2,3','-1,2,3','1,-2,3','1,2,3')]
    transform='new Matrix4().setToTranslationAndScaling(5,2,3,4,1,2)'
    yield 'patch',[mesh.INFO]*4+['int']*2,INFO+['2','2']
    yield 'patch',[mesh.V3]*5+['int']*2,POINTS+[normal,'3','2']
    yield 'patch',['float']*15+['int']*2,[str(i) for i in range(15)]+['1','2']
    yield 'box',[mesh.V3]*8,corners
    yield 'box',[mesh.INFO]*8,['new VertexInfo().setPos('+v+')' for v in corners]
    yield 'box',[MATRIX],[transform]
    yield 'box',['float']*3,['4','6','8']
    yield 'box',['float']*6,['1','3','5','4','6','8']
    yield 'box',[BOUNDS],['new BoundingBox('+corners[0]+','+corners[7]+')']
    for matrix in (False,True):
        for ranged in (False,True):
            yield ('sphere',([MATRIX] if matrix else [])+['float']*3+['int']*2+(['float']*4 if ranged else []),
                   ([transform] if matrix else [])+['4','6','8','4','3']+(['30','270','10','160'] if ranged else []))


def shapes():
    for name,types,values in shape_arguments():
        args=','.join(values)
        cls=name.title()+'ShapeBuilder'
        for owner in (BUILDER,INTERFACE,SHAPE_PACKAGE+cls):
            static=owner.startswith(SHAPE_PACKAGE)
            if not static and types==[BOUNDS]:
                continue
            sig='build('+','.join([INTERFACE]+types)+')' if static else name+'('+','.join(types)+')'
            call=f'{cls}.build(a,{args}); ' if static else f'a.{name}({args}); '
            begin=NEW+('MeshBuilder' if owner==BUILDER else 'MeshPartBuilder')+' a=b; '
            setup=begin+'b.begin(25,4); '+call
            for expr in ('getNumVertices()','getNumIndices()'):
                yield owner,sig,setup+f'return b.{expr};'
            for i in (0,5,6,8,17,23,38,47):
                yield owner,sig,setup+readout(i,capacity=200)
            for i in (0,1,2,4,5):
                yield owner,sig,setup+readout(i,True,capacity=80)
            if name=='box':
                for primitive in (0,1,4):
                    staged=begin+f'b.begin(1,{primitive}); '+call
                    yield owner,sig,staged+'return b.getNumIndices();'
                    yield owner,sig,staged+readout(7,True)
            if name=='patch':
                yield owner,sig,begin+'b.begin(1,4); '+caught(call.replace(args,','.join(values[:-1]+['0'])))


def round_arguments():
    axes=['1,2,3','0,0,1','1,0,0','0,1,0']
    for name,dimensions in [('circle',['3']),('ellipse',['4','6']),('ellipse',['4','6','1','2'])]:
        prefix=['float']*len(dimensions)+['int']
        for vectors in (True,False):
            for explicit in (False,True):
                plane=axes if explicit else axes[:2]
                coords=['new Vector3('+v+')' for v in plane] if vectors else ','.join(plane).split(',')
                for angles in ([],['30','180']):
                    if len(dimensions)==4 and (explicit or angles) and (vectors or not angles):
                        continue
                    types=prefix+([mesh.V3] if vectors else ['float'])*len(coords)+['float']*len(angles)
                    values = dimensions + ['3'] + coords + angles
                    if len(types) == 11:
                        # Make the non-division argument visibly fractional on ZX.
                        values[2 if len(dimensions) == 4 else 4] = '1.5f'
                    yield name, types, values
    for name in ('cone','cylinder'):
        for tail in ([],['30','270'],['30','270','false']):
            yield name,['float']*3+['int']+['float','float','boolean'][:len(tail)],['4','6','8','3']+tail
    for point in [('1','2','13'), ('6','-1','7')]:
        yield 'arrow',['float']*8+['int'],['1','2','3',*point,'0.25f','0.5f','3']
    yield 'capsule',['float','float','int'],['2','8','3']


def round_shapes():
    for name,types,values in round_arguments():
        cls=('Ellipse' if name=='circle' else name.title())+'ShapeBuilder'
        args=','.join(values)
        for owner in (BUILDER,INTERFACE,SHAPE_PACKAGE+cls):
            static=owner.startswith(SHAPE_PACKAGE)
            if not static and name=='cone' and types[-1]=='boolean':
                continue
            sig='build('+','.join([INTERFACE]+types)+')' if static else name+'('+','.join(types)+')'
            call=f'{cls}.build(a,{args}); ' if static else f'a.{name}({args}); '
            begin=NEW+('MeshBuilder' if owner==BUILDER else 'MeshPartBuilder')+' a=b; '
            setup=begin+'b.begin(25,4); '+call
            for expr in ('getNumVertices()','getNumIndices()'):
                yield owner,sig,setup+f'return b.{expr};'
            for i in (8,9,18,19,22):
                yield owner,sig,setup+readout(i,capacity=400)
            yield owner,sig,setup+readout(0,True,capacity=160)
            yield owner,sig,setup+'var out=new short[160]; b.getIndices(out,1); return out[b.getNumIndices()];'
            if name=='ellipse' and types[4]=='int':
                outline=call.replace('4,6,1,2','4,6,4,6').replace('4,6,1.5f,2','4.5f,6,4.5f,6')
                yield owner,sig,begin+'b.begin(25,1); '+outline+'return b.getNumIndices();'
                yield owner,sig,begin+'b.begin(25,4); '+caught(outline)
            if name=='arrow':
                moved=begin+'b.begin(25,4); a.setVertexTransform(new Matrix4().setToTranslation(2,3,4)); '+call
                yield owner,sig,moved+'return a.getVertexTransform(new Matrix4()).val[13];'
                yield owner,sig,moved+'return a.isVertexTransformationEnabled();'
                for i in (0,1,2,144,145,146):
                    yield owner,sig,moved+readout(i,capacity=400)
            if name=='capsule':
                yield owner,sig,begin+'b.begin(25,4); '+caught(call.replace('2,8,3','2,3,3'))


def fixtures():
    for method,body in lifecycle():
        yield BUILDER,method,body
    for name in ('ensureTriangles','ensureRectangles'):
        for args in ('3','5,3'):
            sig=name+'('+('int,int' if ',' in args else 'int')+')'
            yield BUILDER,sig,NEW+f'b.begin(1,4); b.{name}({args}); '+VERTICES+readout(4)
            yield BUILDER,sig,NEW+f'b.begin(1,4); '+caught(f'b.{name}(-{args});')
    for group in (attributes,storage,primitives):
        for method,body in group():
            for owner in (BUILDER,INTERFACE):
                yield owner,method,NEW+owner.split('.')[-1]+' a=b; '+body
    yield from shapes()
    yield from round_shapes()


def type_checks():
    for owner in (BUILDER,INTERFACE):
        yield owner,'@type','identity'+owner.split('.')[-1]+'()'


def cases():
    yield from type_checks()
    for i,(owner,method,_) in enumerate(fixtures()):
        yield owner,method,f'builderCase{i}()'


def helpers(language):
    for owner,_,expr in type_checks():
        name=owner.split('.')[-1]
        if language=='java':
            yield (f'static Object {expr} {{var b=new MeshBuilder(); Object wide=b; Object other=new MeshPart(); '
                   f'if(!(wide instanceof {name}) || other instanceof {name}) return -1; '
                   f'{name} alias=({name})wide; b.begin(1); alias.index((short)5); return b.getNumIndices();}}\n')
        else:
            yield (f'function {expr} {{const b=new MeshBuilder(); const wide:unknown=b; const other=new MeshPart(); '
                   f'if(!ClassReflection.isInstance({name},wide) || ClassReflection.isInstance({name},other)) return -1; '
                   f'const alias=wide as {name}; b.begin(1); alias.index(5); return b.getNumIndices();}}\n')
    for i,(_,_,body) in enumerate(fixtures()):
        if language=='java':
            yield f'static Object builderCase{i}() {{ {body} }}\n'
        else:
            body=re.sub(r'(?<=\d)f\b','',body).replace('var ','const ').replace('(short)','')
            body=re.sub(r'\b(MeshBuilder|MeshPartBuilder) a=b;',r'const a:\1=b;',body)
            body=re.sub(r'new (?:float|short)\[\]\{([^}]+)\}',r'[\1]',body)
            body=re.sub(r'new (?:float|short)\[(\d+)\]',r'new Array<number>(\1).fill(0)',body)
            body=body.replace('catch(Exception e)','catch(e)').replace('e.getMessage()','(e as Error).message')
            yield f'function builderCase{i}() {{ {body} }}\n'
