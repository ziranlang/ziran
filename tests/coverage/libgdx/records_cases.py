"""Headless model/style state and exact copy/alias ownership from upstream Java."""
import json
from pathlib import Path
import re


def inventory():return json.loads(Path(__file__).with_name('records_inventory.json').read_text())
def short(name):return name.rsplit('.',1)[-1].rsplit('$',1)[-1]

def assigned(typ):
    if typ=='float':return '1.123456789f','a.FIELD'
    if typ=='int':return '-1234567','a.FIELD'
    if typ=='boolean':return 'true','a.FIELD ? 1 : 0'
    if typ=='java.lang.String':return '"á😀model"','a.FIELD'
    if typ=='com.badlogic.gdx.graphics.Color':return 'new Color(0.2f,0.4f,0.6f,0.8f)','a.FIELD.toString()'
    if typ=='com.badlogic.gdx.scenes.scene2d.utils.Drawable':return 'new BaseDrawable()','a.FIELD.getMinWidth()'
    if typ in ['com.badlogic.gdx.math.Vector2','com.badlogic.gdx.math.Vector3']:
        return 'new '+short(typ)+'('+('2,3' if typ.endswith('2') else '2,3,4')+')','a.FIELD.y'
    if typ=='com.badlogic.gdx.utils.Array':return 'new Array()','a.FIELD.size'
    if typ.endswith('Style'):return 'new '+short(typ)+'()','a.FIELD==null ? -1:7'
    if typ.endswith('$MaterialType'):return 'MaterialType.values()[0]','a.FIELD.ordinal()'
    if typ=='java.lang.Object':return '"value"','a.FIELD'
    if typ.endswith('[]') and not typ.endswith('[][]'):
        base=short(typ[:-2]);return 'new '+base+'[2]','a.FIELD.length'
    return None


def glyph_cases(base):
    read = 'getKerning(char)'
    write = 'setKerning(int,int)'
    yield 'kerning', base+'return a.kerning==null ? 1 : 0;'
    yield read, base+'return a.getKerning((char)65);'
    yield read, base+'a.setKerning(511,-1); return a.getKerning((char)512);'
    yield read, base+'a.setKerning(512,3); return a.getKerning((char)513);'
    for ch, value in [(0,-129),(65,0),(511,-128),(512,128),(513,127),(65535,511)]:
        setup = base+f'a.setKerning({ch},{value}); '
        yield write, setup+f'var pages=a.kerning; if(pages==null) return -999; var page=pages[{ch // 512}]; if(page==null) return -998; return page[{ch % 512}];'
        yield read, setup+f'return a.getKerning((char){ch});'
    pair = base+'a.setKerning(511,12); a.setKerning(512,-24); '
    pages = pair+'var pages=a.kerning; if(pages==null) return -999; '
    first = pages+'var page=pages[0]; if(page==null) return -998; '
    yield 'kerning', pages+'return pages.length;'
    yield 'kerning', first+'return page.length;'
    yield 'kerning', pages+'return pages[2]==null ? 1 : 0;'
    yield 'kerning', first+'page[511]=42; return a.getKerning((char)511);'
    yield 'kerning', pages+'a.kerning=null; return a.getKerning((char)512);'
    yield 'kerning', pages+'var b=new Glyph(); b.kerning=pages; b.setKerning(512,17); return a.getKerning((char)512);'
    yield write, first+'a.setKerning(511,2); return page==pages[0] ? page[511] : -999;'
    yield write, pair+'a.setKerning(511,0); return a.getKerning((char)512);'
    yield read, pair+'var b=new Glyph(); return b.getKerning((char)512);'
    for ch in [-1,65536]:
        yield write, base+f'try {{ a.setKerning({ch},7); return -1; }} catch(Exception e) {{ return a.kerning==null ? -2 : 1; }}'
    short_page = base+'a.kerning=new byte[][]{{7,-15}}; '
    yield 'kerning', short_page+'return a.getKerning((char)1);'
    for sig, call in [(read,'a.getKerning((char)2)'),(read,'a.getKerning((char)512)'),
                      (write,'a.setKerning(2,7)'),(write,'a.setKerning(512,7)')]:
        yield sig, short_page+'try { '+call+'; return -1; } catch(Exception e) { return a.getKerning((char)1); }'
    for code in [65,233,20013,65601,-65471]:
        yield 'toString()', base+f'a.id={code}; return a.toString();'


def mesh_cases(base):
    first = base+'var m=new ModelMesh(); m.id="body"; a.addMesh(m); '
    yield first+'return a.meshes.get(0)==m ? 1 : 0;'
    second = first+'var n=new ModelMesh(); '
    yield second+'n.id="Body"; a.addMesh(n); return a.meshes.get(1)==n ? a.meshes.size : -1;'
    yield second+'m.id="old"; n.id="body"; a.addMesh(n); return a.meshes.size;'
    yield second+'a.addMesh(n); return a.meshes.size;'
    yield base+'a.addMesh(null); return a.meshes.size;'
    for setup, arg in [(first,'m'), (first,'null'), (second+'n.id="body"; ','n'),
                       (second+'n.id="wing"; a.addMesh(n); m.id="wing"; ','n'),
                       (second+'m.id=null; ','n'), (base+'a.addMesh(null); ','new ModelMesh()')]:
        yield setup+'var meshes=a.meshes; if(meshes==null) return -999; try { a.addMesh('+arg+'); return -1; } catch(Exception e) { return meshes.size; }'


def fixtures():
    data=inventory()
    for owner,fields in data['fields'].items():
        name=short(owner);base=f'var a=new {name}(); '
        if name=='Glyph':
            for sig, body in glyph_cases(base):
                yield owner,sig,body
        if name=='ModelData':
            for body in mesh_cases(base):
                yield owner,'addMesh(com.badlogic.gdx.graphics.g3d.model.data.ModelMesh)',body
        for field,typ in fields:
            if field not in data['declared'][owner]:continue
            if name=='ModelNode' and field=='rotation':
                rotation=base+'var q=new Quaternion(1,2,3,4); a.rotation=q; '
                yield owner,field,rotation+'q.z=-7; return a.rotation.z;'
                yield owner,field,rotation+'a.rotation.idt(); return q.w;'
                yield owner,field,rotation+'a.rotation=null; return a.rotation==null && q.x==1;'
                continue
            if name=='ModelNodePart' and field=='uvMapping':
                mapping=base+'var uv=new int[][]{{2,4},{7,9,11}}; a.uvMapping=uv; '
                yield owner,field,mapping+'uv[1][2]=-3; return a.uvMapping[1][2];'
                yield owner,field,mapping+'a.uvMapping[0]=uv[1]; return uv[0].length;'
                yield owner,field,mapping+'a.uvMapping[0][1]=25; return uv[0][1];'
                continue
            value=assigned(typ)
            if value is None:continue  # opaque renderer/font/bones references remain unsupported
            expr,observe=value;observe=observe.replace('FIELD',field)
            if name=='ModelData' and field=='version':
                yield owner,field,base+'a.version[0]=(short)7; var b=new ModelData(); return a.version[0]*10+b.version[0]+b.version.length;'
                continue
            if name=='ModelData' and field in ['meshes','materials','nodes','animations']:
                yield owner,field,base+f'a.{field}.add(null); var b=new ModelData(); return a.{field}.size*10+b.{field}.size;'
                continue
            modify=f'a.{field}={expr}; '
            if typ=='com.badlogic.gdx.scenes.scene2d.utils.Drawable':modify+=f'a.{field}.setMinWidth(42); '
            if typ=='com.badlogic.gdx.utils.Array':
                element='ModelNodeAnimation' if name=='ModelAnimation' else 'ModelTexture' if name=='ModelMaterial' else 'ModelNodeKeyframe'
                modify+=f'a.{field}.add(new {element}()); '
            yield owner,field,base+modify+'return '+observe+';'
            if typ=='boolean':yield owner,field,base+f'a.{field}=false; return a.{field}?1:0;'
        for sig in data['constructors'][owner]:
            signature='<init>('+sig+')'
            if not sig:
                # Observe actual initial primitive/default object state before mutation.
                numeric=[(f,t) for f,t in fields if t in ['int','float','boolean']]
                if numeric:
                    expr='+'.join('(a.'+f+'?1:0)' if t=='boolean' else 'a.'+f for f,t in numeric)
                    yield owner,signature,base+'return '+expr+';'
                elif name=='ModelData':yield owner,signature,base+'a.nodes.add(new ModelNode()); return a.nodes.size*10+a.meshes.size+a.version.length;'
                elif name=='ModelAnimation':yield owner,signature,base+'a.nodeAnimations.add(new ModelNodeAnimation()); return a.nodeAnimations.size;'
                elif any(t=='com.badlogic.gdx.graphics.Color' for _,t in fields):
                    f=next(f for f,t in fields if t=='com.badlogic.gdx.graphics.Color')
                    yield owner,signature,base+f'return a.{f}==null ? "null" : a.{f}.toString();'
                else:
                    f,t=fields[0];val=assigned(t)
                    if val:yield owner,signature,base+f'a.{f}={val[0]}; return '+val[1].replace('FIELD',f)+';'
                continue
            params=sig.split(',')
            if len(params)==1 and params[0].endswith('Style'):
                src=short(params[0]);source=f'var original=new {src}(); '
                srcfields=data['fields'][params[0]]
                for f,t in srcfields:
                    if t=='com.badlogic.gdx.graphics.Color':source+=f'original.{f}=new Color(0.2f,0.4f,0.6f,0.8f); '
                    elif t=='com.badlogic.gdx.scenes.scene2d.utils.Drawable':source+=f'original.{f}=new BaseDrawable(); original.{f}.setMinWidth(42); '
                    elif t=='float':source+=f'original.{f}=2.5f; '
                    elif t.endswith('Style'):source+=f'original.{f}=new {short(t)}(); '
                if src=='SelectBoxStyle':source+='original.listStyle=new ListStyle(); original.scrollStyle=new ScrollPaneStyle(); '
                if src=='TextTooltipStyle':source+='original.label=new LabelStyle(); original.label.fontColor=new Color(0.2f,0.4f,0.6f,0.8f); '
                for f,t in srcfields:
                    if t=='com.badlogic.gdx.graphics.Color':
                        yield owner,signature,source+f'var a=new {name}(original); original.{f}.r=0; return (a.{f}==original.{f}?10:0)+a.{f}.r;'
                    elif t=='com.badlogic.gdx.scenes.scene2d.utils.Drawable':yield owner,signature,source+f'var a=new {name}(original); original.{f}.setMinWidth(7); return a.{f}==original.{f}?a.{f}.getMinWidth():-1;'
                    elif t=='float':yield owner,signature,source+f'var a=new {name}(original); original.{f}=9; return a.{f};'
                    elif t.endswith('Style'):yield owner,signature,source+f'var a=new {name}(original); return a.{f}==original.{f}?1:2;'
                # Null copy source must fail, rather than return a default style.
                if name!='SplitPaneStyle':yield owner,signature,f'try {{ new {name}(({src})null); return -1; }} catch(Exception e) {{ return 7; }}'
            else:
                arguments=[]
                for t in params:
                    if t=='com.badlogic.gdx.scenes.scene2d.utils.Drawable':arguments.append('new BaseDrawable()')
                    elif t=='com.badlogic.gdx.graphics.Color':arguments.append('new Color(0.2f,0.4f,0.6f,0.8f)')
                    elif t.endswith('Style'):arguments.append('new '+short(t)+'()')
                    else:arguments.append('null')
                positional=data['positional'][name].split()
                for field,typ in fields:
                    if field not in positional or typ.endswith('BitmapFont'):continue
                    if typ=='com.badlogic.gdx.graphics.Color':observe=f'a.{field}.toString()'
                    elif typ=='com.badlogic.gdx.scenes.scene2d.utils.Drawable':observe=f'a.{field}.getMinWidth()'
                    else:observe=f'a.{field}==null ? -1:7'
                    yield owner,signature,f'var a=new {name}('+','.join(arguments)+'); return '+observe+';'
    owner='com.badlogic.gdx.scenes.scene2d.utils.BaseDrawable'
    yield owner,'<init>()','var a=new BaseDrawable(); return a.getMinWidth()+a.getMinHeight();'
    yield owner,'<init>(com.badlogic.gdx.scenes.scene2d.utils.Drawable)','var a=new BaseDrawable(); a.setMinWidth(42); a.setName("named"); var b=new BaseDrawable(a); a.setMinWidth(7); return b.getMinWidth();'
    for axis in ['LeftWidth','RightWidth','TopHeight','BottomHeight','MinWidth','MinHeight']:
        for method in ['get','set']:
            yield owner,method+axis+('()' if method=='get' else '(float)'),f'var a=new BaseDrawable(); a.set{axis}(1.123456789f); return new BaseDrawable(a).get{axis}();'
    for method in ['getName','setName','toString']:
        yield owner,method+('(java.lang.String)' if method=='setName' else '()'),'var a=new BaseDrawable(); a.setName("á😀"); return new BaseDrawable(a).toString();'
    yield owner,'toString()','return new BaseDrawable().toString();'

    yield from vertex_fixtures()


def vertex_fixtures():
    owner='com.badlogic.gdx.graphics.VertexAttribute'
    constructors=[('4,4,"packed"','int,int,java.lang.String'),('16,2,"coords",-3','int,int,java.lang.String,int'),('32,3,5122,true,"short"','int,int,int,boolean,java.lang.String'),('128,4,5120,false,"custom",513','int,int,int,boolean,java.lang.String,int')]
    for args,sig in constructors:
        for field in ['usage','numComponents','type','normalized','offset','alias','unit']:
            yield owner,'<init>('+sig+')',f'var a=new VertexAttribute({args}); return a.{field};'
    base='var a=new VertexAttribute(16,2,"á😀",3); '
    for field in ['usage','numComponents','type','normalized']:
        yield owner,field,base+f'return a.copy().{field};'
    for field,value in [('offset','32'),('alias','"other"'),('unit','-257')]:
        yield owner,field,base+f'a.{field}={value}; return a.{field};'
    yield owner,'copy()',base+'a.offset=32; var b=a.copy(); a.unit=7; return b.unit*100+b.offset;'
    for usage in [0,1,2,4,16,24,256,-2147483648]:
        for unit in [-257,-1,0,256,513]:
            yield owner,'getKey()',f'return new VertexAttribute({usage},3,"name",{unit}).getKey();'
    for type in [5120,5121,5122,5123,5124,5125,5126,5132,9999]:
        yield owner,'getSizeInBytes()',f'return new VertexAttribute(32,3,{type},false,"name").getSizeInBytes();'
    yield owner,'hashCode()',base+'return a.hashCode();'
    for sig in [owner,'java.lang.Object']:
        for arg in ['a.copy()','null','new VertexAttribute(16,3,"á😀",3)']:
            cast='(Object)' if sig=='java.lang.Object' else ''
            yield owner,'equals('+sig+')',base+f'return a.equals({cast}{arg})?1:0;'
    for name,args,sig in [('Position','',''),('TexCoords','-3','int'),('Normal','',''),('ColorPacked','',''),('ColorUnpacked','',''),('Tangent','',''),('Binormal','',''),('BoneWeight','7','int')]:
        for field in ['usage','numComponents','type','normalized','alias','unit']:
            yield owner,name+'('+sig+')',f'return VertexAttribute.{name}({args}).{field};'


def cases():
    for index,(owner,sig,_) in enumerate(fixtures()):yield owner,sig,f'recordCase{index}()'


def helpers(language):
    out=[];names='|'.join(map(re.escape,[short(o) for o in inventory()['fields']]+['BaseDrawable']))
    for i,(_,_,body) in enumerate(fixtures()):
        if language=='java':
            # Java permits nullable public references. Keep those declarations
            # and fail observably if a fixture's concrete state is unexpectedly null.
            fields={f for rows in inventory()['fields'].values() for f,t in rows if t=='com.badlogic.gdx.graphics.Color' or t=='com.badlogic.gdx.utils.Array' or t.endswith('Style')}
            pattern=r'\b\w+(?:\.\w+)*\.(?:'+'|'.join(map(re.escape,fields))+r')(?=\.)'
            statements=[]
            for statement in body.split(';'):
                guards=[]
                for match in re.finditer(pattern,statement):
                    ref=match.group()
                    if ref+'==null ?' not in statement and ref not in guards:guards.append(ref)
                statements.append(''.join('if ('+ref+'==null) return -999; ' for ref in guards)+statement)
            body=';'.join(statements)
            out.append(f'static Object recordCase{i}() {{ {body} }}')
        else:
            body=body.replace('var ','let ').replace('catch(Exception e)','catch(e)').replace('(BaseDrawable)','').replace('(Object)','')
            body=re.sub(r'(?<=\d)f\b','',body)
            body=re.sub(r'\((?:short|char|'+names+r')\)(?=null|[0-9])','',body)
            body=re.sub(r'new (?:int|byte)\[\]\[\]({[{},0-9-]+})',lambda m:m[1].replace('{','[').replace('}',']'),body)
            body=re.sub(r'new [\w.$]+\[(\d+)\]',r'new Array(\1).fill(null)',body)
            body=body.replace('new Array()', 'new GdxArray()')
            body=re.sub(r'\blet (\w+)=',r'let \1: any=',body)
            out.append(f'function recordCase{i}(): any {{ {body} }}')
    return '\n'.join(out)+'\n'


def java_imports():return ''.join('import '+o.replace('$','.')+'; ' for o in inventory()['fields'])+'import com.badlogic.gdx.scenes.scene2d.utils.BaseDrawable; import com.badlogic.gdx.graphics.VertexAttribute; '
def exports():return ', '.join(short(o) for o in inventory()['fields'])+', BaseDrawable, VertexAttribute'
